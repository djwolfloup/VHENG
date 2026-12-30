#include "../VHENG_Spatial.hpp"
#include "detail/spatial/Values.hpp"
#include "detail/spatial/DecodeTeam.hpp"
#include "../detail/spatial/QuarterMotion.hpp"
#include "../detail/spatial/Layout.hpp"
#include "../detail/spatial/ProcessorCapacity.hpp"
#include <winioctl.h>
#include <fstream>
#include <future>
#include <mutex>
#include <bit>
#include <optional>
#include <atomic>
#include <chrono>
#include <sstream>

namespace vheng70 {
namespace {
using namespace reader_spatial70;
static_assert(std::endian::native == std::endian::little);
#include "../detail/spatial/Operation.inc"

// Archive framing. Validate the group spans before starting any decoder lanes.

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
    InputBytes payload(uint64_t size, uint64_t limit, const char* error) {
        require(size <= limit && size <= left, error);
        InputBytes bytes(size);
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
        } else if (regular_metadata) {
            require(advance_timestamp(metadata_pts, metadata_duration), "Group timestamp overflow");
            return;
        }
        if (!regular_metadata) return skip(48);
        metadata_pts = std::bit_cast<int64_t>(number(8));
        metadata_duration = std::bit_cast<int64_t>(number(8));
        skip(32);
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
        const size_t roles = layout.value_roles(has_padding);
        uint64_t codes = number(selector_bytes(roles));
        for (size_t r = 0; r < roles; ++r) {
            widths[r] = 1 + (codes & 3);
            codes >>= 2;
        }
        require(!codes, "Invalid group widths");
    }
    uint64_t value_length(size_t role, bool last) {
        // Roles are supplied by the decode loop, never read from the stream.
#if VHENG_SENSORS
        require(role < widths.size(), "Internal value packet role out of range");
#endif
        return last ? left : number(widths[role]);
    }
    InputBytes value_blob(uint64_t limit, size_t role, bool last) {
        return payload(value_length(role, last), limit, "Invalid compact packet length");
    }
    template <unsigned depth> InputPacket values(uint64_t area, size_t role, bool last,bool direct) {
        auto zeros=value_blob((depth<16?128:6) + 2 * area, role, false);
        if constexpr(depth<16)if(direct)zeros.resize(zeros.size()+4,0);
        return {std::move(zeros),
                value_blob(160 + (depth == 8 ? 32 : 64) * area, role + 1, last)};
    }
    InputBytes blob(uint64_t limit) { return payload(number(), limit, "Invalid packet length"); }
};

struct ArchiveHeader {
    Layout layout;
    uint64_t frames, native_bytes, num, den;
};

ArchiveHeader read_header(Reader& in) {
    std::array<char, 5> magic;
    in.read(magic.data(), magic.size());
    const std::string_view revision(magic.data(), magic.size());
    require(in.number(1) == archive_format, "Expected a VHENG Format 80 archive");
    const auto w = in.number(), h = in.number(), n = in.number(1);
    require(n && n < 128, "Invalid pixel format name");
    std::string name(n, ' ');
    in.read(name.data(), n);
    Layout layout(w, h, av_get_pix_fmt(name.c_str()));
    require(revision == layout.wire_revision && name == layout.name, "Archive signature and pixel format disagree");
    auto num = in.number(), den = in.number();
    require(num && den, "Invalid time base");
    auto count = in.number(8);
    require(count && count <= in.left / layout.value_roles(), "Invalid frame count");
    const auto frame_bytes = layout.bytes();
    require(count <= uint64_t(INT64_MAX) / frame_bytes, "Decoded video exceeds file size limit");
    return {std::move(layout), count, count * frame_bytes, num, den};
}

struct GroupSpan {
    std::streamoff offset;
    uint64_t bytes;
};

std::vector<GroupSpan> read_index(Reader& in, uint64_t size, const ArchiveHeader& header, Operation& op) {
    const auto& layout = header.layout;
    const size_t prefix = selector_bytes(layout.value_roles()) + size_t(layout.revision == ten_revision);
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

InputBytes read_map(Reader& in, Shape shape) {
    const size_t size = in.number();
    require(size, "Invalid tile map length");
    const unsigned tag = unsigned(in.number(1));
    auto coded = in.payload(size - 1, shape.map_bytes(), "Invalid tile map length");
    return restore_map(std::move(coded), shape, tag);
}

// One session per group. Models follow packet order, while references stay in plane order.
template <unsigned depth> struct Session {
    using Samples = Plane<depth>;
    const Layout& layout;
    std::vector<ValueState<depth>> models;
    std::array<Samples, Layout::max_planes> planes, previous;
    std::array<InputBytes, Layout::max_planes> maps, high;
    Samples warped;
    quarter::Field motion_rows;
    using Warp = quarter::Interpolate<Pixel<depth>, true>;
    const typename Warp::Kernel interpolate = Warp::template publication_kernel<depth>();
    std::unique_ptr<magnitude_codec::DecodeTables> compiled;
    DecodeTeam workers;

    Session(const Layout& layout, const WorkerShare& share, bool relative = false, unsigned palette_size = 0) : layout(layout), workers(share) {
        models.reserve(layout.task_count());
        for (size_t r = 0; r < layout.primary_count; ++r)
            models.emplace_back(layout.primary_model(), palette_size).relative_steps = relative;
        for (size_t c = 1; c < layout.planes.size(); ++c) {
            const auto& plane = layout.planes[c];
            const auto& primary = layout.planes.front();
            for(size_t r=0;r<layout.secondary_count;++r)
                models.emplace_back(ModelUse::secondary).configure_secondary(plane.h == primary.h && plane.w < primary.w,plane.w==primary.w && plane.h==primary.h);
        }
        if constexpr (depth == 8) {
            if (layout.revision == ten_revision) {
                for (auto& model : models) model.shifted_bytes = true;
            }
        }
    }

    template <class Policy>
    const Samples& read_warp(Reader& in) {
        using Packet = quarter::Packet<Policy>;
        const auto shape = layout.planes.front();
        const auto field = in.blob(5 + Packet::max_per_tile * shape.tile_count());
        maps[0] = read_map(in, shape);
        Packet::decode(shape, maps[0], field, previous[0], warped, motion_rows, interpolate);
        return warped.empty() ? previous[0] : warped;
    }

    const Samples& read_motion(Reader& in, unsigned mode) {
#if VHENG_SENSORS
        require(mode == spatial_mode || !previous[0].empty(), "Missing preceding luma plane");
#endif
        if (mode == warped_mode) return read_warp<quarter::Video>(in);
        if (mode == previous_mode) maps[0] = read_map(in, layout.planes.front());
        else maps[0].clear();
        return previous[0];
    }

    template <DepthMode mode = DepthMode::native>
    void reconstruct(Reader& stream, bool final_frame, const Samples& ref, int ceiling = (1 << depth) - 1) {
        const auto& shapes = layout.planes;
        std::array<InputPacket, Layout::max_tasks> packets;
        const size_t tasks = layout.task_count();
        layout.visit_tasks(stream.has_padding, [&](size_t task, size_t plane, size_t role, bool padded) {
            const bool last = final_frame && task + 1 == tasks;
            packets[task] = stream.values<depth>(layout.regions[task].samples(), role, last && !padded,plane==0 || models[task].secondary_map);
            if (padded) {
                const auto size = shapes[plane].samples();
                high[plane] = stream.value_blob(size, role + 2, last);
                require(high[plane].empty() || high[plane].size() == size, "Invalid sample padding length");
            }
        });
        // Size destinations before any worker borrows them. With two workers, even and
        // odd task numbers keep the left and right columns on their respective workers.
        for (size_t c = 0; c < shapes.size(); ++c) planes[c].resize(shapes[c].samples());
        workers.run(tasks, [&](size_t task) {
            const auto region = layout.regions[task];
            const size_t c = layout.plane_for_task(task);
            if (c == 0) {
                decode_rows<true, mode != DepthMode::native, mode == DepthMode::stationary>(planes[0], packets[task], shapes[0], region, models[task], ref, maps[0],
                                           ceiling,compiled.get());
            } else {
                if constexpr(depth<16){
                    if(models[task].secondary_map){
                        decode_rows<false,false,false,true>(planes[c], packets[task], shapes[c], region, models[task], previous[c], maps[c], (1<<depth)-1,compiled.get(),unsigned(c));
                        return;
                    }
                }
                decode_rows<false>(planes[c], packets[task], shapes[c], region, models[task], previous[c], maps[c], (1<<depth)-1,compiled.get(),unsigned(c));
            }
        });
    }
};

// One writer per group. Only padding payloads can change block eligibility
// between frames. All lanes sharing a physical plane use the same path.
template <unsigned depth> class VideoWriter {
    using T = Pixel<depth>;
    const Layout& layout;
    const bool shifted;
    std::array<PackedSamples::Writer<T>, Layout::max_planes> writers{};
    OverwriteBuffer<uint8_t> packed;

    void write_lane(std::ostream& dest, size_t c, const Plane<depth>& plane, const InputBytes& high) {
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

    bool write_blocks(std::ostream& dest, const Layout::Row& row, const Session<depth>& session) {
        const auto writer = writers[row.first];
        if (!writer) return false;
        const T* src[Layout::max_planes];
        for (size_t k = 0; k < row.count; ++k) {
            const size_t c = row.first + k;
            if constexpr (depth == 10)
                if (!session.high[c].empty()) return false;
            src[k] = session.planes[c].data();
        }
        if (packed.size() < row.size()) packed.resize(row.size());
        (row.samples.*writer)(packed.data(), row.size(), layout.storage_shift(), src);
        dest.write(reinterpret_cast<const char*>(packed.data()), row.size());
        return true;
    }

  public:
    VideoWriter(const Layout& layout, bool shifted) : layout(layout), shifted(shifted) {
        for (const auto& row : layout.rows)
            if (!row.direct)
                writers[row.first] = row.samples.writer<depth, T>(row.size(), row.count, layout.storage_shift(), shifted);
    }

    void write(std::ostream& dest, const Session<depth>& session) {
        for (const auto& row : layout.rows) {
            if (write_blocks(dest, row, session)) continue;
            for (size_t c = row.first; c < row.first + row.count; ++c)
                write_lane(dest, c, session.planes[c], session.high[c]);
        }
    }
};

// All lanes write disjoint ranges of one staging file. Only the lane crossing
// a volume boundary requests a flush. Other lanes keep decoding independently.
class DecodeOutput {
    static constexpr uint64_t interval = 128ull << 20;
    Operation& op;
    const uint64_t frame_bytes;
    std::atomic<uint64_t> written{0};
    std::mutex flushing;
    HANDLE handle = INVALID_HANDLE_VALUE;

  public:
    DecodeOutput(Operation& operation, const fs::path& path, const ArchiveHeader& header)
        : op(operation), frame_bytes(header.layout.bytes()) {
        if (header.native_bytes < interval) return;
        handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        require(handle != INVALID_HANDLE_VALUE, "Cannot open decoded output for flushing");
    }
    ~DecodeOutput() {
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    }

    bool stopped() const { return op.stop.load(std::memory_order_relaxed); }

    void frame_done(std::ostream& dest) {
        if (handle != INVALID_HANDLE_VALUE) {
            const auto before = written.fetch_add(frame_bytes, std::memory_order_relaxed);
            // Even a frame larger than the interval needs only one flush.
            if (before / interval != (before + frame_bytes) / interval) {
                dest.flush();
                std::lock_guard lock(flushing);
                require(FlushFileBuffers(handle), "Cannot flush decoded output");
            }
        }
        op.frame_done();
    }
};

// Group decoders and stream-level dispatch.

template <unsigned depth>
void decode_video(Reader& stream, std::ostream& dest, const Layout& layout, uint64_t count, DecodeOutput& output,
                  const WorkerShare& share) {
    const auto& shapes = layout.planes;
    const unsigned allowed = chroma_flag(shapes.size()) - 1;
    Session<depth> session(layout, share, depth == 10 && stream.relative_luma);
    if constexpr(depth==8){
        std::array<uint8_t,2+magnitude_codec::map_bytes> header;
        stream.read(header.data(),header.size());
        session.compiled=std::make_unique<magnitude_codec::DecodeTables>();
        session.compiled->load(header.data());
    }else{
        session.compiled=std::make_unique<magnitude_codec::DecodeTables>();
        session.compiled->wider(stream,false);
    }
    VideoWriter<depth> writer(layout, stream.shifted_bytes);
    for (uint64_t frame = 0; frame < count; ++frame) {
        if (output.stopped()) return;
        const auto command = stream.number(1);
        const unsigned mode = command & 7;
        require(frame == 0 ? command == 128
                           : !(command & ~allowed) &&
                                 (mode == spatial_mode || mode == previous_mode || mode == warped_mode),
                "Invalid compact frame command");
        stream.skip_frame_metadata(frame == 0);
        const auto& ref = session.read_motion(stream, mode);
        for (size_t c = 1; c < shapes.size(); ++c) {
            if (command & chroma_flag(c)) session.maps[c] = read_map(stream, shapes[c]);
            else session.maps[c].clear();
        }
        session.reconstruct(stream, frame + 1 == count, ref);
        writer.write(dest, session);
        session.previous.swap(session.planes);
        output.frame_done(dest);
    }
}

void decode_ten(Reader& in, std::ostream& out, const Layout& layout, uint64_t count, DecodeOutput& output,
                const WorkerShare& share) {
    if (in.shifted_bytes)
        decode_video<8>(in, out, layout, count, output, share);
    else
        decode_video<10>(in, out, layout, count, output, share);
}

#include "detail/spatial/NativeGroup.inc"

void decode_scan(Reader& in, std::ostream& out, const Layout& layout, uint64_t count, DecodeOutput& output, const WorkerShare& share) {
    const auto mode = static_cast<DepthMode>(in.number(1));
    if (mode == DepthMode::native) {
        decode_depth_group<DepthMode::native>(in, out, layout, count, output, share);
        return;
    }
    require(mode == DepthMode::spatial || mode == DepthMode::stationary, "Invalid depth group command");
    if (mode == DepthMode::stationary)
        decode_depth_group<DepthMode::stationary>(in, out, layout, count, output, share);
    else
        decode_depth_group<DepthMode::spatial>(in, out, layout, count, output, share);
}

auto group_decoder(std::string_view revision) {
    if (revision == depth_revision) return &decode_scan;
    if (revision == ten_revision) return &decode_ten;
    if (revision == word_revision) return &decode_video<16>;
    return &decode_video<8>;
}

void decode_groups(const fs::path& input, const ArchiveHeader& header, std::span<const GroupSpan> groups,
                   Publication& publication, Operation& op) {
    const auto& layout = header.layout;
    const auto count = header.frames;
    const auto decode = group_decoder(layout.revision);
    const auto frame_bytes = layout.bytes();
    const auto capacity = processor_capacity();
    const size_t lanes = std::min<size_t>(groups.size(), capacity.cores);
    DecodeBudget budget(lanes,capacity.threads);
    if (lanes > 1) publication.prepare_parallel_decode();
    DecodeOutput output(op, publication.staging_path(), header);
    std::atomic<size_t> next{0};
    auto decode_lane = [&](size_t lane) {
        try {
            Reader stream(input);
            std::fstream dest(publication.staging_path(), std::ios::in | std::ios::out | std::ios::binary);
            dest.exceptions(std::ios::failbit | std::ios::badbit);
            while (!output.stopped()) {
                const auto g = next.fetch_add(1, std::memory_order_relaxed);
                if (g >= groups.size()) break;
                const uint64_t first = uint64_t(g) * frames_per_group;
                const auto frames = std::min<uint64_t>(frames_per_group, count - first);
                stream.open_group(groups[g].offset, groups[g].bytes, layout);
                dest.seekp(std::streamoff(first * frame_bytes));
                decode(stream, dest, layout, frames, output, budget[lane]);
                if (output.stopped()) break;
                require(!stream.left, "Group boundary mismatch");
#if VHENG_SENSORS
                require(dest.tellp() == std::streamoff((first + frames) * frame_bytes),
                        "Decoded group length mismatch");
#endif
            }
            dest.close();
            budget.retire(lane);
        } catch (...) {
            op.stop.store(true, std::memory_order_relaxed);
            throw;
        }
    };
    std::vector<std::future<void>> jobs;
    jobs.reserve(lanes);
    try {
        for (size_t i = 0; i < lanes; ++i) jobs.push_back(std::async(std::launch::async, decode_lane, i));
        for (auto& job : jobs) op.join(job);
        op.poll();
    } catch (...) {
        op.drain(jobs);
        throw;
    }
}
} // namespace

std::string archive_info(const fs::path& input) {
    Reader in(input, fs::file_size(input));
    const auto h = read_header(in);
    const auto& l = h.layout;
    std::ostringstream result;
    result << l.wire_revision << " | " << l.width << "x" << l.height << " | " << l.name << " | " << h.frames
           << (h.frames == 1 ? " frame" : " frames") << " | " << l.bytes() << " B/frame | time base " << h.num
           << '/' << h.den << '\n';
    return result.str();
}

Result decompress(const fs::path& input, const fs::path& output, const std::atomic<bool>& cancel,
                  FrameDisplay* display) {
    Operation op(cancel, display);
    const auto archive_bytes = fs::file_size(input);
    Reader in(input, archive_bytes);
    const auto header = read_header(in);
    const auto groups = read_index(in, archive_bytes, header, op);
    Publication publication(output);
    decode_groups(input, header, groups, publication, op);
    return {header.frames, publication.finish(header.native_bytes), archive_bytes};
}
} // namespace vheng70
