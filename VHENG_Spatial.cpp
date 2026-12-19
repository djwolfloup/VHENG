#include "VHENG_Spatial.hpp"
#include "detail/spatial/QuarterMotion.hpp"
#include "detail/spatial/CoarseScore.hpp"
#include "detail/spatial/TilePrice.hpp"
#include "detail/spatial/Source.hpp"
#include "detail/spatial/ProcessorCapacity.hpp"
#include <winioctl.h>
#include <deque>
#include <fstream>
#include <future>
#include <bit>
#include <optional>
#include <atomic>
#include <chrono>
#include <sstream>

namespace vheng50 {
namespace {
using namespace spatial50;
static_assert(std::endian::native == std::endian::little);
constexpr unsigned frames_per_group = 48;
// Each plane has two value packets and at most one padding packet.
using PacketWidths = std::array<unsigned, 3 * Layout::max_planes>;
static_assert(2 * PacketWidths{}.size() <= sizeof(unsigned) * 8);
constexpr unsigned spatial_mode = 0, previous_mode = 5, warped_mode = 6;
constexpr unsigned chroma_flag(size_t plane) {
    return 4u << plane;
}

// Workers own the per-frame work. Only the coordinator polls the console.
class Operation {
    const std::atomic<bool>& cancel;
    FrameDisplay* const display;

  public:
    std::atomic<bool> stop{false};
    Operation(const std::atomic<bool>& requested, FrameDisplay* live) : cancel(requested), display(live) { poll(); }
    void frame_done() {
        if (display) display->finished.fetch_add(1, std::memory_order_relaxed);
    }
    void poll() {
        require(!cancel.load(std::memory_order_relaxed), "Operation cancelled.");
        if (display) display->refresh();
    }
    template <class T> T join(std::future<T>& job) {
        while (job.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready) poll();
        return job.get();
    }
    template <class Jobs> void drain(Jobs& jobs) {
        stop.store(true, std::memory_order_relaxed);
        for (auto& job : jobs)
            if (job.valid()) job.wait();
    }
};

class Publication {
    fs::path target, dir;
    bool sparse = false;

    static bool set_sparse(const fs::path& path, bool enabled) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        FILE_SET_SPARSE_BUFFER mode{};
        mode.SetSparse = enabled;
        DWORD returned = 0;
        const bool ok = DeviceIoControl(file, FSCTL_SET_SPARSE, &mode, sizeof(mode), nullptr, 0, &returned, nullptr);
        CloseHandle(file);
        return ok;
    }

  public:
    std::ofstream out;
    explicit Publication(const fs::path& dest) : target(dest) {
        require(!fs::exists(target), "Output already exists");
        const auto parent = fs::absolute(dest).parent_path();
        fs::create_directories(parent);
        for (unsigned i = 0;; ++i) {
            dir = parent / (L".vheng-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(i));
            if (fs::create_directory(dir)) break;
        }
        try {
            out.exceptions(std::ios::failbit | std::ios::badbit);
            out.open(dir / L"output", std::ios::binary);
        } catch (...) {
            std::error_code ec;
            fs::remove(dir, ec);
            throw;
        }
    }
    ~Publication() {
        out.exceptions(std::ios::goodbit);
        out.close();
        std::error_code ec;
        fs::remove(dir / L"output", ec);
        fs::remove(dir, ec);
    }
    fs::path staging_path() const { return dir / L"output"; }
    // Later groups may write first. Leave the gaps unallocated until their lanes
    // fill them. Volumes without sparse support retain ordinary file writes.
    void prepare_parallel_decode() { sparse = set_sparse(staging_path(), true); }
    uint64_t finish(std::optional<uint64_t> expected = std::nullopt) {
        out.close();
        const auto file = staging_path();
        const auto bytes = fs::file_size(file);
        if (expected) require(bytes == *expected, "Decoded file length mismatch");
        if (sparse) {
            // All lane streams are closed. Never publish a sparse staging file.
            require(set_sparse(file, false), "Cannot clear sparse allocation on decoded output");
            const auto attrs = GetFileAttributesW(file.c_str());
            require(attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_SPARSE_FILE),
                    "Cannot confirm decoded output is no longer sparse");
        }
        require(MoveFileExW(file.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH), "Cannot publish output");
        return bytes;
    }
};
// Field widths are fixed by the grammar or derived from two-bit selectors.
void number(std::ostream& o, uint64_t value, unsigned bytes = 4) {
    o.write(reinterpret_cast<const char*>(&value), bytes);
}
bool advance_timestamp(int64_t& pts, int64_t duration) {
    if ((duration > 0 && pts > INT64_MAX - duration) || (duration < 0 && pts < INT64_MIN - duration)) return false;
    pts += duration;
    return true;
}
struct Reader {
    bool regular_metadata = false;
    bool has_padding = false;
    bool shifted_bytes = false;
    bool relative_luma = false;
    int64_t metadata_pts = 0, metadata_duration = 0;
    std::ifstream in;
    uint64_t left;
    explicit Reader(const fs::path& path, uint64_t size = 0) : in(path, std::ios::binary), left(size) {
        in.exceptions(std::ios::badbit | std::ios::failbit);
    }

  private:
    // The caller checks the group boundary before allocating or copying.
    void consume(void* dest, size_t n) {
        in.read(static_cast<char*>(dest), n);
        left -= n;
    }

  public:
    void read(void* dest, size_t n) {
        require(n <= left, "Truncated file");
        consume(dest, n);
    }
    Bytes payload(uint64_t size, uint64_t limit, const char* error) {
        require(size <= limit && size <= left, error);
        Bytes bytes(size);
        if (size) consume(bytes.data(), size);
        return bytes;
    }
    uint64_t number(unsigned n = 4) {
        uint64_t value = 0;
        read(&value, n);
        return value;
    }
    void skip(uint64_t size, const char* error = "Truncated packet") {
        require(size <= left, error);
        in.seekg(std::streamoff(size), std::ios::cur);
        left -= size;
    }
    void skip_frame_metadata(bool first) {
        if (first) {
            const auto mode = number(1);
            require(mode <= 1, "Invalid group metadata mode");
            regular_metadata = mode == 1;
        }
        if (!regular_metadata) {
            skip(48);
            return;
        }
        if (first) {
            metadata_pts = std::bit_cast<int64_t>(number(8));
            metadata_duration = std::bit_cast<int64_t>(number(8));
            skip(32);
        } else
            require(advance_timestamp(metadata_pts, metadata_duration), "Group timestamp overflow");
    }
    PacketWidths widths{};
    void open_group(std::streamoff offset, uint64_t bytes, const Layout& layout) {
        in.seekg(offset);
        left = bytes;
        if (layout.revision == ten_revision) {
            const auto flags = number(1);
            require(flags <= 2 || flags == 4 || flags == 5, "Invalid 10-bit group flags");
            relative_luma = bool(flags & 4u);
            shifted_bytes = (flags & 3u) == 2;
            has_padding = (flags & 3u) == 1;
        }
        const size_t roles = layout.planes.size() * (has_padding ? 3 : 2);
        unsigned codes = unsigned(number(unsigned((roles + 3) / 4)));
        for (size_t r = 0; r < roles; ++r) {
            widths[r] = 1 + (codes & 3);
            codes >>= 2;
        }
        require(!codes, "Invalid group widths");
    }
    Bytes value_blob(uint64_t limit, size_t role, bool last) {
        // Roles are supplied by the decode loop, never read from the stream.
#if VHENG_SENSORS
        require(role < widths.size(), "Internal value packet role out of range");
#endif
        return payload(last ? left : number(widths[role]), limit, "Invalid compact packet length");
    }
    template <unsigned depth> ValuePacket values(uint64_t area, size_t role, bool last) {
        return {value_blob(6 + 2 * area, role, false),
                value_blob(16 + (depth == 8 ? 32 : 64) * area, role + 1, last)};
    }
    Bytes blob(uint64_t limit) { return payload(number(), limit, "Invalid packet length"); }
};
Bytes read_map(Reader& in, int w, int h) {
    const size_t size = in.number();
    require(size, "Invalid tile map length");
    const unsigned tag = unsigned(in.number(1));
    Bytes coded = in.payload(size - 1, map_size(w, h), "Invalid tile map length");
    return restore_map(std::move(coded), (w + 15) / 16, (h + 15) / 16, tag);
}

template <class Policy, class T>
void read_warp(Reader& in, int w, int h, const std::vector<T>& previous, Bytes& tiles, std::vector<T>& warped) {
    using Packet = quarter::Packet<Policy>;
    const quarter::Tiles shape(w, h);
    const auto field = in.blob(5 + Packet::max_per_tile * shape.count());
    tiles = read_map(in, w, h);
    Packet::decode(shape, tiles, field, previous, warped);
}

// Only the searched alternative owns a warped plane. The stationary choice
// borrows the group's preceding plane until the current frame is complete.
template <unsigned depth> struct Motion {
    unsigned mode = spatial_mode;
    Bytes field;
    MapPlan wire_tiles{};
    Bytes tiles;
    Plane<depth> warped;
    const Plane<depth>& reference(const Plane<depth>& previous) const { return warped.empty() ? previous : warped; }
};
template <unsigned depth> struct Session {
    using Samples = Plane<depth>;
    using Choice = Motion<depth>;
    std::vector<ValueModels<depth>> models;
    std::array<Samples, Layout::max_planes> previous;

    Session(size_t planes, ModelUse first) {
        models.reserve(planes);
        models.emplace_back(first);
        for (size_t c = 1; c < planes; ++c) models.emplace_back(ModelUse::secondary);
    }

    struct Finalist {
        Choice motion;
        std::vector<unsigned> close;
        int64_t gain = 0, signaling = 0;
    };
    static bool predictions_differ(const Samples& n, int w, int h, int id, const Samples& a, bool at,
                                   const Samples& b, bool bt) {
        const int cols = (w + 15) / 16, x0 = id % cols * 16, y0 = id / cols * 16;
        for (int y = y0; y < std::min(y0 + 16, h); ++y) {
            for (int x = x0; x < std::min(x0 + 16, w); ++x) {
                const int i = y * w + x;
                auto value = [&](const Samples& ref, bool temporal) {
                    auto sample = [&](int p) {
                        return int(n[p]) - (temporal ? int(ref[p]) : 0);
                    };
                    const int l = x ? sample(i - 1) : 0, t = y ? sample(i - w) : 0,
                              d = x && y ? sample(i - w - 1) : 0;
                    const int corr = predict(x, y, l, t, d);
                    return temporal ? std::clamp(corr + ref[i], 0, (1 << depth) - 1) : corr;
                };
                if (value(a, at) != value(b, bt)) return true;
            }
        }
        return false;
    }
    bool prefer_second(const Samples& n, int w, int h, const Finalist& best, const Finalist& second) const {
        if (best.gain - second.gain > int64_t(w) * h) return false;
        const auto& a = best.motion;
        const auto& b = second.motion;
        const auto& ar = a.reference(previous[0]);
        const auto& br = b.reference(previous[0]);
        int64_t delta = (second.signaling - best.signaling) * 32768;
        const int count = ((w + 15) / 16) * ((h + 15) / 16);
        for (int id = 0; id < count; ++id) {
            const bool at = a.mode && tile_bit(a.tiles, id);
            const bool bt = b.mode && tile_bit(b.tiles, id);
            if (!at && !bt) continue;
            if (!predictions_differ(n, w, h, id, ar, at, br, bt)) continue;
            delta += tile_cost(models[0], n, br, b.tiles, w, h, id, bt) -
                     tile_cost(models[0], n, ar, a.tiles, w, h, id, at);
        }
        return delta < 0;
    }
    void refine(const Samples& n, int w, int h, Finalist& winner) const {
        if (winner.close.empty()) return;
        auto& m = winner.motion;
        const auto& ref = m.reference(previous[0]);
        // Price predictions against the original map. Only the run costs
        // depend on flips already accepted in this pass.
        Bytes selected = m.tiles;
        for (unsigned id : winner.close) {
            const bool temporal = tile_bit(m.tiles, id);
            const int gain = tile_cost(models[0], n, ref, m.tiles, w, h, id, false) -
                             tile_cost(models[0], n, ref, m.tiles, w, h, id, true);
            const auto delta = flip_bits(selected, id, (w + 15) / 16, m.wire_tiles.tag);
            if ((temporal ? -gain : gain) > 4096LL * delta) selected[id / 8] ^= 1u << (id % 8);
        }
        if (selected != m.tiles) {
            m.wire_tiles = measure_map(selected, w, h);
            m.tiles = std::move(selected);
        }
    }
    Choice choose(const Samples& current, int w, int h, MotionRows& pool) const {
        const auto& prior = previous[0];
        if (prior.empty()) return {};
        const auto costs = spatial_costs<depth>(current, w, h);
        auto score = [&](unsigned mode, Samples warped, size_t field_bytes) {
            Finalist f;
            auto& m = f.motion;
            m.mode = mode;
            m.warped = std::move(warped);
            auto tiles = score_tiles<depth>(current, m.reference(prior), w, h, costs);
            m.wire_tiles = measure_map(tiles.map, w, h);
            f.signaling = int64_t(m.wire_tiles.bytes + 4 + field_bytes);
            f.gain = tiles.gain - 2048 * f.signaling;
            m.tiles = std::move(tiles.map);
            f.close = std::move(tiles.close);
            return f;
        };
        Finalist spatial;
        auto stationary = score(previous_mode, {}, 0);
        Grid grid(w, h);
        grid.search(prior, current, w, h, pool);
        auto searched = score(warped_mode, grid.warp(pool, prior, w, h), grid_estimate(w, h, grid.v) + 4);

        // Strict comparisons retain spatial, stationary, then search on ties.
        Finalist *best = &spatial, *second = &stationary;
        if (second->gain > best->gain) std::swap(best, second);
        if (searched.gain > second->gain) {
            second = &searched;
            if (second->gain > best->gain) std::swap(best, second);
        }
        if (prefer_second(current, w, h, *best, *second)) best = second;
        refine(current, w, h, *best);
        auto& m = best->motion;
        if (m.mode == warped_mode)
            m.field =
                quarter::Packet<quarter::Video>::encode({grid}, pool, m.tiles, w, h, prior, current, m.warped);
        return std::move(m);
    }
    const Samples& read_motion(Reader& in, unsigned mode, Shape shape, Bytes& tiles, Samples& warped) const {
        if (mode == spatial_mode) return previous[0];
#if VHENG_SENSORS
        require(!previous[0].empty(), "Missing preceding luma plane");
#endif
        if (mode == previous_mode) {
            tiles = read_map(in, shape.width, shape.height);
            return previous[0];
        }
        read_warp<quarter::Video>(in, shape.width, shape.height, previous[0], tiles, warped);
        return warped.empty() ? previous[0] : warped;
    }
};
bool has_regular_metadata(const std::vector<Frame>& frames) {
    const auto& first = frames.front();
    auto pts = first.pts;
    for (size_t i = 1; i < frames.size(); ++i) {
        const auto& frame = frames[i];
        if (!advance_timestamp(pts, first.duration) || frame.pts != pts || frame.duration != first.duration ||
            frame.metadata != first.metadata)
            return false;
    }
    return true;
}
// The header owns one copy of the metadata, motion field and tile maps.
// Lengths and selectors refer to the final packets in frame and plane order.
struct FrameHeader {
    Bytes data;
    void append(const void* p, size_t n) {
        const auto* bytes = static_cast<const uint8_t*>(p);
        data.insert(data.end(), bytes, bytes + n);
    }
    void metadata(const Frame& frame, bool first, bool regular) {
        if (first) data.push_back(regular);
        if (regular && !first) return;
        append(&frame.pts, sizeof frame.pts);
        append(&frame.duration, sizeof frame.duration);
        append(frame.metadata.data(), frame.metadata.size() * sizeof(uint32_t));
    }
    void length(size_t n) {
        require(n <= UINT32_MAX, "Packet too large");
        const auto value = uint32_t(n);
        append(&value, sizeof value);
    }
    void blob(const Bytes& packet) {
        length(packet.size());
        append(packet.data(), packet.size());
    }
    void map(const Bytes& tiles, Shape shape, MapPlan plan) {
        length(plan.bytes);
#if VHENG_SENSORS
        const auto start = data.size();
#endif
        append_map(data, tiles, shape.width, shape.height, plan);
#if VHENG_SENSORS
        require(data.size() - start == plan.bytes, "Tile map size mismatch");
#endif
    }
};
struct EncodedGroup {
    const size_t planes;
    std::vector<FrameHeader> headers;
    std::vector<ValuePacket> values;
    // Padding has a role only in a group containing nonzero upper bits.
    std::vector<Bytes> padding;
    std::optional<unsigned> storage_mode;
    EncodedGroup(size_t count, size_t channels) : planes(channels), headers(count), values(count * channels) {}
    void store(size_t i, size_t c, ValuePacket packet, Bytes& high) {
        const size_t at = i * planes + c;
        values[at] = std::move(packet);
        if (high.empty()) return;
        if (padding.empty()) padding.resize(values.size());
        padding[at] = std::move(high);
    }
    void publish(std::ostream& out) const {
        const size_t stride = padding.empty() ? 2 : 3;
        const size_t roles = planes * stride;
        const size_t selector_bytes = (roles + 3) / 4;
        PacketWidths widths{};
        uint64_t length = selector_bytes + storage_mode.has_value();
        auto packet = [&](size_t frame, size_t role) -> const Bytes& {
            const size_t at = frame * planes + role / stride;
            switch (role % stride) {
                case 0:
                    return values[at].zeros;
                case 1:
                    return values[at].errors;
                default:
                    return padding[at];
            }
        };
        for (size_t i = 0; i < headers.size(); ++i) {
            length += headers[i].data.size();
            for (size_t r = 0; r < roles; ++r) {
                const auto n = packet(i, r).size();
                require(n <= UINT32_MAX, "Packet too large");
                widths[r] = std::max(widths[r], std::max(1u, (std::bit_width(uint32_t(n)) + 7u) / 8u));
                length += n;
            }
        }
        unsigned selectors = 0;
        for (size_t r = 0; r < roles; ++r) {
            selectors |= (widths[r] - 1) << (2 * r);
            length += widths[r] * (headers.size() - (r + 1 == roles));
        }
        number(out, length, 8);
        if (storage_mode) number(out, *storage_mode, 1);
        number(out, selectors, unsigned(selector_bytes));
        for (size_t i = 0; i < headers.size(); ++i) {
            const auto& header = headers[i].data;
            if (!header.empty()) out.write(reinterpret_cast<const char*>(header.data()), header.size());
            for (size_t r = 0; r < roles; ++r) {
                const auto& payload = packet(i, r);
                if (i + 1 != headers.size() || r + 1 != roles) number(out, payload.size(), widths[r]);
                if (!payload.empty()) out.write(reinterpret_cast<const char*>(payload.data()), payload.size());
            }
        }
    }
};
#include "detail/spatial/NativeGroup.inc"

// Ingest has already separated and aligned the channels. A plane is
// transferred to the worker that will own its reference for the next frame.
template <unsigned depth> Plane<depth> take_samples(Frame& frame, size_t c, Bytes& high) {
    if constexpr (depth == 8) {
        if (frame.words.empty()) return std::move(frame.bytes[c]);
        // The group was proved to consist entirely of shifted bytes.
        auto words = std::move(frame.words[c]);
        Bytes plane(words.size());
        for (size_t i = 0; i < plane.size(); ++i) plane[i] = uint8_t(words[i] >> 2);
        return plane;
    } else {
        auto plane = std::move(frame.words[c]);
        if constexpr (depth == 10) {
            // Clean blocks need no writes. Preserve all six storage bits, including
            // those in a final short block, when the input contains padding.
            constexpr size_t block = 32;
            for (size_t begin = 0; begin < plane.size(); begin += block) {
                const size_t end = std::min(begin + block, plane.size());
                uint16_t combined = 0;
                for (size_t i = begin; i < end; ++i) combined |= plane[i];
                if (combined <= 1023) continue;
                if (high.empty()) high.resize(plane.size());
                for (size_t i = begin; i < end; ++i) {
                    high[i] = uint8_t(plane[i] >> 10);
                    plane[i] &= 1023;
                }
            }
        }
        return plane;
    }
}
struct Secondary {
    Bytes tiles;
    MapPlan plan{};
};
template <unsigned depth>
ValuePacket encode_secondary(Session<depth>& session, Plane<depth> plane, size_t c, Shape shape,
                             Secondary& motion) {
    auto& prior = session.previous[c];
    const auto [w, h] = shape;
    if (!prior.empty()) {
        auto score = score_tiles<depth, false>(plane, prior, w, h);
        if (score.gain > 0) {
            const auto plan = measure_map(score.map, w, h);
            if (score.gain > 2048 * int64_t(plan.bytes + 4)) motion = {std::move(score.map), plan};
        }
    }
    auto packet = encode_values<false>(plane, w, h, session.models[c], prior, motion.tiles);
    prior = std::move(plane);
    return packet;
}
template <unsigned depth>
EncodedGroup encode_group(std::vector<Frame> batch, const Layout& layout, MotionRows& pool, Operation& op) {
    const auto& shapes = layout.planes;
    const auto [w, h] = shapes.front();
    Session<depth> session(shapes.size(), ModelUse::priced_first);
    ErrorHelper<depth> helper;
    EncodedGroup output(batch.size(), shapes.size());
    ActiveRole coordinator;
    const bool regular = has_regular_metadata(batch);
    for (size_t i = 0; i < batch.size(); ++i) {
        require(!op.stop.load(std::memory_order_relaxed), "Encoding stopped");
        auto& frame = batch[i];
        std::array<Bytes, Layout::max_planes> high;
        std::array<Secondary, Layout::max_planes> secondary;
        std::array<std::future<ValuePacket>, Layout::max_planes - 1> jobs;
        for (size_t c = 1; c < shapes.size(); ++c) {
            jobs[c - 1] = std::async(std::launch::async, [&, c] {
                ActiveRole active;
                return encode_secondary(session, take_samples<depth>(frame, c, high[c]), c, shapes[c],
                                        secondary[c]);
            });
        }
        auto current = take_samples<depth>(frame, 0, high[0]);
        auto m = session.choose(current, w, h, pool);
        auto& header = output.headers[i];
        header.data.push_back(uint8_t(m.mode | (i ? 0 : 128)));
        header.metadata(frame, i == 0, regular);
        if (m.mode == warped_mode) header.blob(m.field);
        if (m.mode) header.map(m.tiles, shapes.front(), m.wire_tiles);

        auto& model = session.models.front();
        auto& prior = session.previous.front();
        const auto& ref = m.reference(prior);
        auto y = encode_luma(current, w, h, model, ref, m.tiles, helper);
        if constexpr (depth == 10) {
            if (i == 0) {
                ValueModels<10> alternative(ModelUse::priced_first);
                alternative.relative_steps = true;
                auto other = encode_luma(current, w, h, alternative, ref, m.tiles, helper);
                if (other.zeros.size() + other.errors.size() < y.zeros.size() + y.errors.size()) {
                    model = std::move(alternative);
                    y = std::move(other);
                }
            }
        }
        prior = std::move(current);
        output.store(i, 0, std::move(y), high[0]);
        for (size_t c = 1; c < shapes.size(); ++c) {
            output.store(i, c, jobs[c - 1].get(), high[c]);
            const auto& motion = secondary[c];
            if (motion.tiles.empty()) continue;
            header.data.front() |= chroma_flag(c);
            header.map(motion.tiles, shapes[c], motion.plan);
        }
        op.frame_done();
    }
    if constexpr (depth == 10)
        output.storage_mode = unsigned(!output.padding.empty()) | (session.models[0].relative_steps ? 4u : 0u);
    return output;
}

// A single off-lattice word (including any upper bit) requires native ten-bit prediction.
EncodedGroup encode_ten(std::vector<Frame> group, const Layout& layout, MotionRows& pool, Operation& op) {
    for (const auto& frame : group) {
        require(!op.stop.load(std::memory_order_relaxed), "Encoding stopped");
        for (const auto& plane : frame.words) {
            if (std::any_of(plane.begin(), plane.end(), [](uint16_t word) { return (word & 0xfc03) != 0; }))
                return encode_group<10>(std::move(group), layout, pool, op);
        }
    }
    auto encoded = encode_group<8>(std::move(group), layout, pool, op);
    encoded.storage_mode = 2;
    return encoded;
}

struct ArchiveHeader {
    Layout layout;
    uint64_t frames, num, den;
};
ArchiveHeader read_header(Reader& in) {
    std::array<char, 5> magic;
    in.read(magic.data(), magic.size());
    const std::string_view revision(magic.data(), magic.size());
    require(in.number(1) == 50, "Expected a VHENG Format 50 archive");
    const auto w = in.number(), h = in.number(), n = in.number(1);
    require(n && n < 128, "Invalid pixel format name");
    std::string name(n, ' ');
    in.read(name.data(), n);
    Layout layout(w, h, av_get_pix_fmt(name.c_str()));
    require(revision == layout.revision && name == layout.name, "Archive signature and pixel format disagree");
    const size_t value_roles = layout.planes.size() * 2;
    auto num = in.number(), den = in.number();
    require(num && den, "Invalid time base");
    auto count = in.number(8);
    require(count && count <= in.left / value_roles, "Invalid frame count");
    const auto frame_bytes = layout.bytes();
    require(count <= uint64_t(INT64_MAX) / frame_bytes, "Decoded video exceeds file size limit");
    return {std::move(layout), count, num, den};
}

struct GroupSpan {
    std::streamoff offset;
    uint64_t bytes;
};
std::vector<GroupSpan> read_index(Reader& in, uint64_t size, const ArchiveHeader& header, Operation& op) {
    const auto& layout = header.layout;
    const size_t prefix = (layout.planes.size() * 2 + 3) / 4 + size_t(layout.revision == ten_revision);
    std::vector<GroupSpan> groups;
    // Grow only as each span is validated. The declared count is untrusted.
    for (uint64_t i = 0; i < header.frames; i += frames_per_group) {
        op.poll();
        const auto length = in.number(8);
        require(length > prefix, "Invalid group length");
        const auto offset = std::streamoff(size - in.left);
#if VHENG_SENSORS
        require(in.in.tellg() == offset, "Group index position mismatch");
#endif
        in.skip(length, "Invalid group length");
        groups.push_back({offset, length});
    }
    require(!in.left, "Trailing data after final frame");
    return groups;
}

template <unsigned depth>
void write_video_plane(std::ostream& dest, const Layout& layout, size_t c, const Plane<depth>& plane,
                       const Bytes& high, bool shifted, Bytes& packed) {
    // Restore storage bits while packing. References stay in prediction space.
    if constexpr (depth == 10) {
        if (!high.empty()) {
            layout.pack<uint16_t>(dest, c, packed, [&](size_t i) {
                require(high[i] < 64, "Invalid sample padding");
                return uint16_t(plane[i] | (unsigned(high[i]) << 10));
            });
            return;
        }
    }
    if constexpr (depth == 8) {
        if (shifted) {
            layout.pack<uint16_t>(dest, c, packed, [&](size_t i) { return uint16_t(plane[i] << 2); });
            return;
        }
    }
    layout.write(dest, c, plane.data(), packed);
}

template <unsigned depth>
void decode_video(Reader& stream, std::ostream& dest, const Layout& layout, uint64_t count, Operation& op,
                  size_t helpers) {
    const auto& shapes = layout.planes;
    const bool padding = depth == 10 && stream.has_padding;
    const size_t stride = padding ? 3 : 2;
    const unsigned allowed = 7u | (chroma_flag(shapes.size()) - 8u);
    Session<depth> session(shapes.size(), ModelUse::first);
    if constexpr (depth == 10) session.models[0].relative_steps = stream.relative_luma;
    std::array<Plane<depth>, Layout::max_planes> planes;
    Plane<depth> warped;
    Bytes packed;
    for (uint64_t frame = 0; frame < count; ++frame) {
        if (op.stop.load(std::memory_order_relaxed)) return;
        const auto command = stream.number(1);
        const unsigned mode = command & 7;
        require(frame == 0 ? command == 128
                           : !(command & ~allowed) &&
                                 (mode == spatial_mode || mode == previous_mode || mode == warped_mode),
                "Invalid compact frame command");
        stream.skip_frame_metadata(frame == 0);
        std::array<Bytes, Layout::max_planes> maps, high;
        const auto& ref = session.read_motion(stream, mode, shapes.front(), maps[0], warped);
        for (size_t c = 1; c < shapes.size(); ++c) {
            if (command & chroma_flag(c)) maps[c] = read_map(stream, shapes[c].width, shapes[c].height);
        }
        std::array<ValuePacket, Layout::max_planes> packets;
        for (size_t c = 0; c < shapes.size(); ++c) {
            const auto [w, h] = shapes[c];
            const uint64_t area = uint64_t(w) * h;
            const bool last = frame + 1 == count && c + 1 == shapes.size();
            packets[c] = stream.values<depth>(area, c * stride, last && !padding);
            if (padding) {
                high[c] = stream.value_blob(area, c * stride + 2, last);
                require(high[c].empty() || high[c].size() == area, "Invalid sample padding length");
            }
        }

        auto decode_secondary = [&](size_t start, size_t step) {
            for (size_t c = start; c < shapes.size(); c += step) {
                const auto [w, h] = shapes[c];
                decode_values<false>(planes[c], packets[c], w, h, session.models[c], session.previous[c], maps[c]);
            }
        };
        std::array<std::future<void>, Layout::max_planes - 1> jobs;
        for (size_t j = 0; j < helpers; ++j)
            jobs[j] = std::async(std::launch::async, decode_secondary, j + 1, helpers);
        decode_values<true>(planes[0], packets[0], shapes[0].width, shapes[0].height, session.models[0], ref,
                            maps[0]);
        if (!helpers) decode_secondary(1, 1);
        for (size_t j = 0; j < helpers; ++j) jobs[j].get();

        for (size_t c = 0; c < shapes.size(); ++c)
            write_video_plane<depth>(dest, layout, c, planes[c], high[c], stream.shifted_bytes, packed);
        session.previous.swap(planes);
        op.frame_done();
    }
}

void decode_ten(Reader& in, std::ostream& out, const Layout& layout, uint64_t count, Operation& op,
                size_t helpers) {
    if (in.shifted_bytes)
        decode_video<8>(in, out, layout, count, op, helpers);
    else
        decode_video<10>(in, out, layout, count, op, helpers);
}
void decode_scan(Reader& in, std::ostream& out, const Layout& layout, uint64_t count, Operation& op, size_t) {
    const auto mode = static_cast<DepthMode>(in.number(1));
    if (mode == DepthMode::native) {
        decode_depth_group<false>(in, out, layout, count, op);
        return;
    }
    require(mode == DepthMode::spatial || mode == DepthMode::stationary, "Invalid depth group command");
    decode_depth_group<true>(in, out, layout, count, op, mode == DepthMode::stationary);
}
} // namespace
std::string archive_info(const fs::path& input) {
    Reader in(input, fs::file_size(input));
    const auto h = read_header(in);
    const auto& l = h.layout;
    std::ostringstream result;
    result << l.revision << " | " << l.width << "x" << l.height << " | " << l.name << " | " << h.frames
           << (h.frames == 1 ? " frame" : " frames") << " | " << l.bytes() << " B/frame | time base " << h.num
           << '/' << h.den << '\n';
    return result.str();
}
std::string pixel_formats() {
    std::ostringstream list;
    const AVPixFmtDescriptor* desc = nullptr;
    while ((desc = av_pix_fmt_desc_next(desc))) {
        if (!desc->nb_components || (desc->flags & AV_PIX_FMT_FLAG_HWACCEL)) continue;
        const Layout layout(32, 32, av_pix_fmt_desc_get_id(desc));
        list << layout.name << ' ' << layout.revision << '\n';
    }
    return list.str();
}
Result compress(const fs::path& input, const fs::path& output, const RawInput& raw, const std::atomic<bool>& cancel,
                FrameDisplay* display) {
    Operation op(cancel, display);
    const auto capacity = processor_capacity();
    VideoSource source(input, raw, capacity.threads);
    Frame frame;
    require(source.next(frame), "Input contains no video frames");
    const auto& layout = *source.layout;
    Publication publication(output);
    auto& out = publication.out;
    const auto revision = layout.revision;
    const auto encode = revision == depth_revision  ? encode_depth_group
                        : revision == ten_revision  ? encode_ten
                        : revision == word_revision ? encode_group<16>
                                                    : encode_group<8>;
    out.write(revision.data(), revision.size());
    number(out, 50, 1);
    number(out, layout.width);
    number(out, layout.height);
    number(out, layout.name.size(), 1);
    out.write(layout.name.data(), layout.name.size());
    number(out, source.timebase.num);
    number(out, source.timebase.den);
    auto count_pos = out.tellp();
    number(out, 0, 8);
    uint64_t frames = 0;
    MotionRows pool(capacity.threads);
    std::deque<std::future<EncodedGroup>> pending;
    std::vector<Frame> group;
    group.reserve(frames_per_group);
    auto publish = [&] {
        auto output = op.join(pending.front());
        pending.pop_front();
        output.publish(out);
        op.poll();
    };
    const unsigned group_limit = capacity.cores;
    auto submit = [&] {
        pending.push_back(std::async(std::launch::async, encode, std::move(group), std::cref(layout),
                                     std::ref(pool), std::ref(op)));
        group.clear();
        if (pending.size() == group_limit) publish();
        group.reserve(frames_per_group);
    };
    try {
        do {
            group.push_back(std::move(frame));
            ++frames;
            if (group.size() == frames_per_group) submit();
            op.poll();
        } while (source.next(frame));
        if (!group.empty()) submit();
        while (!pending.empty()) publish();
    } catch (...) {
        op.drain(pending);
        throw;
    }
    const auto frame_bytes = layout.bytes();
    require(frames <= uint64_t(INT64_MAX) / frame_bytes, "Decoded video exceeds file size limit");
    out.seekp(count_pos);
    number(out, frames, 8);
    return {frames, frames * frame_bytes, publication.finish()};
}
Result decompress(const fs::path& input, const fs::path& output, const std::atomic<bool>& cancel,
                  FrameDisplay* display) {
    Operation op(cancel, display);
    const auto archive_bytes = fs::file_size(input);
    Reader in(input, archive_bytes);
    const auto header = read_header(in);
    const auto& layout = header.layout;
    const auto count = header.frames;
    const auto revision = layout.revision;
    const auto decode = revision == depth_revision  ? decode_scan
                        : revision == ten_revision  ? decode_ten
                        : revision == word_revision ? decode_video<16>
                                                    : decode_video<8>;
    const auto groups = read_index(in, archive_bytes, header, op);
    const auto frame_bytes = layout.bytes();
    const auto capacity = processor_capacity();
    const size_t lanes = std::min<size_t>(groups.size(), capacity.cores);
    const size_t helpers = std::min<size_t>(layout.planes.size() - 1, capacity.threads / lanes - 1);
    Publication publication(output);
    if (lanes > 1) publication.prepare_parallel_decode();
    std::atomic<size_t> next{0};
    auto decode_lane = [&] {
        try {
            Reader stream(input);
            std::fstream dest(publication.staging_path(), std::ios::in | std::ios::out | std::ios::binary);
            dest.exceptions(std::ios::failbit | std::ios::badbit);
            while (!op.stop.load(std::memory_order_relaxed)) {
                const auto g = next.fetch_add(1, std::memory_order_relaxed);
                if (g >= groups.size()) break;
                const uint64_t first = uint64_t(g) * frames_per_group;
                const auto frames = std::min<uint64_t>(frames_per_group, count - first);
                stream.open_group(groups[g].offset, groups[g].bytes, layout);
                dest.seekp(std::streamoff(first * frame_bytes));
                decode(stream, dest, layout, frames, op, helpers);
                if (op.stop.load(std::memory_order_relaxed)) break;
                require(!stream.left, "Group boundary mismatch");
#if VHENG_SENSORS
                require(dest.tellp() == std::streamoff((first + frames) * frame_bytes),
                        "Decoded group length mismatch");
#endif
            }
            dest.close();
        } catch (...) {
            op.stop.store(true, std::memory_order_relaxed);
            throw;
        }
    };
    std::vector<std::future<void>> jobs;
    jobs.reserve(lanes);
    try {
        for (size_t i = 0; i < lanes; ++i) jobs.push_back(std::async(std::launch::async, decode_lane));
        for (auto& job : jobs) op.join(job);
        op.poll();
    } catch (...) {
        op.drain(jobs);
        throw;
    }
    return {count, publication.finish(count * frame_bytes), archive_bytes};
}
} // namespace vheng50
