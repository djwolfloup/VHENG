#include "VHENG_Spatial.hpp"
#include "detail/spatial/QuarterMotion.hpp"
#include "detail/spatial/CoarseScore.hpp"
#include "detail/spatial/TilePrice.hpp"
#include "detail/spatial/Values.hpp"
#include "detail/spatial/Source.hpp"
#include "detail/spatial/ProcessorCapacity.hpp"
#include <winioctl.h>
#include <deque>
#include <fstream>
#include <future>
#include <semaphore>
#include <bit>
#include <optional>
#include <atomic>
#include <chrono>
#include <sstream>
#include "detail/spatial/GpuScore.hpp"

namespace vheng50 {
namespace {
using namespace spatial50;
static_assert(std::endian::native == std::endian::little);
#include "detail/spatial/Operation.inc"

// Archive framing. A group owns its packets until publication in source order.

// Field widths are fixed by the grammar or derived from two-bit selectors.
void number(std::ostream& o, uint64_t value, unsigned bytes = 4) {
    o.write(reinterpret_cast<const char*>(&value), bytes);
}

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
        else if (regular) return;
        append(&frame.pts, sizeof frame.pts);
        append(&frame.duration, sizeof frame.duration);
        append(frame.metadata.data(), frame.metadata.size() * sizeof(uint32_t));
    }
    void length(size_t n) {
        require(n <= UINT32_MAX, "Packet too large");
        data.reserve(data.size() + sizeof(uint32_t) + n);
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
        append_map(data, tiles, shape, plan);
#if VHENG_SENSORS
        require(data.size() - start == plan.bytes, "Tile map size mismatch");
#endif
    }
};

struct EncodedGroup {
    const Layout& layout;
    std::vector<FrameHeader> headers;
    std::vector<ValuePacket> values;
    std::vector<Bytes> padding;
    std::optional<unsigned> storage_mode;

    EncodedGroup(size_t count, const Layout& layout)
        : layout(layout), headers(count), values(count * layout.task_count()) {}
    ValuePacket* frame_values(size_t frame) { return values.data() + frame * layout.task_count(); }
    void store_padding(size_t frame, size_t plane, Bytes& high) {
        if (high.empty()) return;
        const size_t channels = layout.planes.size();
        if (padding.empty()) padding.resize(headers.size() * channels);
        padding[frame * channels + plane] = std::move(high);
    }
    void publish(std::ostream& out) const {
        const size_t roles = layout.value_roles(!padding.empty());
        const auto prefix = selector_bytes(roles);
        std::array<size_t, PacketWidths{}.size()> largest{};
        uint64_t length = prefix + storage_mode.has_value();
        auto visit_frame = [&](size_t frame, auto visit) {
            const auto* packets = values.data() + frame * layout.task_count();
            layout.visit_tasks(!padding.empty(), [&](size_t task, size_t plane, size_t role, bool high) {
                visit(role, packets[task].zeros);
                visit(role + 1, packets[task].errors);
                if (high) visit(role + 2, padding[frame * layout.planes.size() + plane]);
            });
        };
        for (size_t i = 0; i < headers.size(); ++i) {
            length += headers[i].data.size();
            visit_frame(i, [&](size_t r, const Bytes& payload) {
                largest[r] = std::max(largest[r], payload.size());
                length += payload.size();
            });
        }
        PacketWidths widths{};
        uint64_t selectors = 0;
        for (size_t r = 0; r < roles; ++r) {
            require(largest[r] <= UINT32_MAX, "Packet too large");
            widths[r] = std::max(1u, (std::bit_width(uint32_t(largest[r])) + 7u) / 8u);
            selectors |= uint64_t(widths[r] - 1) << (2 * r);
            length += widths[r] * (headers.size() - (r + 1 == roles));
        }
        number(out, length, 8);
        if (storage_mode) number(out, *storage_mode, 1);
        number(out, selectors, prefix);
        for (size_t i = 0; i < headers.size(); ++i) {
            const auto& header = headers[i].data;
            if (!header.empty()) out.write(reinterpret_cast<const char*>(header.data()), header.size());
            visit_frame(i, [&](size_t r, const Bytes& payload) {
                if (i + 1 != headers.size() || r + 1 != roles) number(out, payload.size(), widths[r]);
                if (!payload.empty()) out.write(reinterpret_cast<const char*>(payload.data()), payload.size());
            });
        }
    }
};

// Frame preparation and reference selection.

// Ingest has already separated and aligned the channels. A plane is
// transferred to the worker that will own its reference for the next frame.
template <unsigned depth> Plane<depth> take_samples(Frame& frame, size_t c, Bytes& high) {
    if constexpr (depth == 8) {
        if (frame.words.empty()) return std::move(frame.bytes[c]);
        // The group was proved to consist entirely of shifted bytes.
        auto words = std::move(frame.words[c]);
        Plane<8> plane(words.size());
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

struct Motion {
    unsigned mode = spatial_mode;
    Bytes field;
    MapPlan wire_tiles{};
    Bytes tiles;
};

template <unsigned depth>
std::vector<ValueModels<depth>> primary_models(const Layout& layout, bool price_next) {
    const auto use = layout.primary_model();
    std::vector<ValueModels<depth>> models;
    models.reserve(layout.primary_count);
    for (size_t r = 0; r < layout.primary_count; ++r) models.emplace_back(use, price_next);
    return models;
}

template <unsigned depth> struct Session {
    using Samples = Plane<depth>;
    using Models = ValueModels<depth>;
    std::vector<Models> luma;
    std::vector<Models> secondary;
    std::array<Samples, Layout::max_planes> previous;

    // Only the coordinator starts a new search, after all regions finish using this reference.
    const Shape shape;
    const Region top_left;
    Grid grid;
    size_t stationary_field_bytes = 0;
    Samples warped;
    std::vector<int> costs;
    std::unique_ptr<gpu::Lane> scorer;

    ScoredTiles stationary_scores(const Samples& current, const Samples& prior) {
        if (!scorer) {
            spatial_costs<depth>(current, shape, costs);
            return score_tiles<depth>(current, prior, shape, costs);
        }
        ScoredTiles tiles{Bytes(shape.map_bytes())};
        costs.resize(shape.tile_count());
#if VHENG_SENSORS
        std::vector<int> control;
        spatial_costs<depth>(current, shape, control);
        const auto expected = score_tiles<depth>(current, prior, shape, control);
#endif
        unsigned id = 0;
        for (int y = 0; y < shape.h; y += 16)
            for (int x = 0; x < shape.w; x += 16, ++id) {
                const auto [spatial, temporal] = scorer->values[id];
                const int cols = std::min(16, shape.w-x), rows = std::min(16, shape.h-y);
                costs[id] = spatial;
#if VHENG_SENSORS
                const int limit = control[id] - 16 * cols * rows, pos = y * shape.w + x;
                const coarse::Tile<depth> tile{current.data()+pos, prior.data()+pos,
                    coarse::prices<depth>().data(), shape.w, rows};
                const int actual = limit < 0 ? -1 : x && y && cols == 16 ?
                    coarse::selected<depth>().temporal(tile,limit) :
                    tile.template scalar<true,false>(limit,x,y,cols);
                require(control[id] == spatial && actual == temporal, "D3D11 score mismatch");
#endif
                if (temporal >= 0) tiles.consider<true>(id, cols * rows, spatial - temporal);
            }
#if VHENG_SENSORS
        require(tiles.gain == expected.gain && tiles.map == expected.map && tiles.close == expected.close,
                "D3D11 tile decision mismatch");
        std::fprintf(stderr, "[VHENG] D3D11 verified %u tiles\n", id);
#endif
        return tiles;
    }

    const Samples& reference(unsigned mode) const {
        return mode == warped_mode && !warped.empty() ? warped : previous[0];
    }

    Session(const Layout& layout, bool price_next)
        : luma(primary_models<depth>(layout, price_next)), shape(layout.planes.front()), top_left(layout.regions[0]),
          grid(shape.w, shape.h) {
        if (price_next) scorer = gpu::Lane::create(shape.w, shape.h, depth, coarse::prices<depth>().data());
        const size_t count = layout.planes.size() - 1;
        secondary.reserve(count);
        for (size_t i = 0; i < count; ++i) secondary.emplace_back(ModelUse::secondary);
    }

    const Models& pricing(const PriceTile& tile) const {
        // For an undivided plane both comparisons are always false.
        const size_t region = 2 * (tile.y0 >= top_left.end_row) + (tile.x0 >= top_left.width);
        return luma[region];
    }
    struct Finalist {
        Motion motion;
        std::vector<unsigned> close;
        int64_t gain = 0, signaling = 0;
    };
    static bool predictions_differ(const Samples& n, const PriceTile& area, const Samples& a, bool at,
                                   const Samples& b, bool bt) {
        for (int y = area.y0; y < area.y0 + area.dy; ++y) {
            for (int x = area.x0; x < area.x0 + area.dx; ++x) {
                const int w = area.w;
                const int i = y * w + x;
                const auto native = TileNeighbours::load(n, i, w, x, y);
                auto value = [&](const Samples& ref, bool temporal) {
                    if (!temporal) return native.spatial();
                    const auto taps = native.relative_to(TileNeighbours::load(ref, i, w, x, y));
                    return taps.temporal(ref[i], (1 << depth) - 1);
                };
                if (value(a, at) != value(b, bt)) return true;
            }
        }
        return false;
    }
    bool prefer_second(const Samples& n, const Finalist& best, const Finalist& second) const {
        const auto& a = best.motion;
        const auto& b = second.motion;
        const auto& ar = reference(a.mode);
        const auto& br = reference(b.mode);
        int64_t delta = (second.signaling - best.signaling) * 32768;
        for (int id = 0; id < shape.tile_count(); ++id) {
            const bool at = a.mode && tile_bit(a.tiles, id);
            const bool bt = b.mode && tile_bit(b.tiles, id);
            if (!at && !bt) continue;
            const PriceTile area(shape, id);
            if (!predictions_differ(n, area, ar, at, br, bt)) continue;
            const auto& model = pricing(area);
            delta += tile_cost(model, n, br, b.tiles, area, bt) -
                     tile_cost(model, n, ar, a.tiles, area, at);
        }
        return delta < 0;
    }
    void refine(const Samples& n, Finalist& winner) const {
        if (winner.close.empty()) return;
        auto& m = winner.motion;
        const auto& ref = reference(m.mode);
        // Price predictions against the original map. Only the run costs
        // depend on flips already accepted in this pass.
        Bytes selected = m.tiles;
        for (unsigned id : winner.close) {
            const bool temporal = tile_bit(m.tiles, id);
            const PriceTile area(shape, id);
            const auto& model = pricing(area);
            const int gain = tile_cost(model, n, ref, m.tiles, area, false) -
                             tile_cost(model, n, ref, m.tiles, area, true);
            const auto delta = flip_bits(selected, id, shape.cols, m.wire_tiles.tag);
            if ((temporal ? -gain : gain) > 4096LL * delta) selected[id / 8] ^= 1u << (id % 8);
        }
        if (selected != m.tiles) {
            m.wire_tiles = measure_map(selected, shape);
            m.tiles = std::move(selected);
        }
    }
    Motion choose(const Samples& current, MotionRows& pool) {
        const int w = shape.w, h = shape.h;
        const auto& prior = previous[0];
        // Post one plane per frame. Grid search overlaps the GPU and runs exactly once.
        if (scorer) {
            try { scorer->post(current.data()); }
            catch (gpu::Unavailable&) { scorer.reset(); }
        }
        if (prior.empty()) return {};
        grid.search(prior, current, w, h, pool);
        if (scorer) {
            try { scorer->collect(); }
            catch (gpu::Unavailable&) { scorer.reset(); }
        }
        constexpr int64_t cost_per_byte = 2048;
        auto score = [&](unsigned mode, size_t field_bytes) {
            Finalist f;
            auto& m = f.motion;
            m.mode = mode;
            auto tiles = mode == previous_mode ? stationary_scores(current, prior)
                                                : score_tiles<depth>(current, reference(mode), shape, costs);
            m.wire_tiles = measure_map(tiles.map, shape);
            f.signaling = int64_t(m.wire_tiles.bytes + 4 + field_bytes);
            f.gain = tiles.gain - cost_per_byte * f.signaling;
            m.tiles = std::move(tiles.map);
            f.close = std::move(tiles.close);
            return f;
        };
        Finalist spatial;
        auto stationary = score(previous_mode, 0);

        // Strict comparisons retain spatial, stationary, then search on ties.
        Finalist *best = &spatial, *second = &stationary;
        if (second->gain > best->gain) std::swap(best, second);
        Finalist searched;
        const bool moved = std::any_of(grid.v.begin(), grid.v.end(), [](Vec v) { return v.x || v.y; });
        if (moved) {
            grid.warp(pool, prior, w, h, warped);
            searched = score(warped_mode, grid_estimate(w, h, grid.v) + 4);
            if (searched.gain > second->gain) {
                second = &searched;
                if (second->gain > best->gain) std::swap(best, second);
            }
        }
        if (best->gain - second->gain <= int64_t(w) * h) {
            // An identical search loses to stationary on signaling. It still
            // displaces spatial from second place if its net gain is positive.
            if (!moved && stationary.gain > 0 && !stationary_field_bytes)
                stationary_field_bytes = grid_estimate(w, h) + 4;
            const bool displaced = !moved && stationary.gain > cost_per_byte * int64_t(stationary_field_bytes);
            if (!displaced && prefer_second(current, *best, *second)) best = second;
        }
        refine(current, *best);
        auto& m = best->motion;
        if (m.mode == warped_mode)
            m.field =
                quarter::Packet<quarter::Video>::encode({grid}, pool, m.tiles, shape, prior, current, warped);
        return std::move(m);
    }
};

// A secondary job owns its result until the coordinator collects it in plane order.
// Each secondary worker writes its own packet slot. The coordinator retains
// ownership of the header and appends the selected maps in component order.
struct SecondaryMap {
    Bytes tiles;
    MapPlan plan{};
};

template <unsigned depth>
SecondaryMap select_secondary_map(const Plane<depth>& plane, const Plane<depth>& prior, Shape shape) {
    if (prior.empty()) return {};
    auto score = score_tiles<depth, false>(plane, prior, shape);
    if (score.gain <= 0) return {};
    const auto plan = measure_map(score.map, shape);
    if (score.gain <= 2048 * int64_t(plan.bytes + 4)) return {};
    return {std::move(score.map), plan};
}

// Compare complete opening planes. Only a strict win replaces both packets and histories.
void resolve_opening_scale(const Layout& layout, Session<10>& session, bool price_next,
                           ValuePacket* packets, const auto& code_primary) {
    auto alternative = primary_models<10>(layout, price_next);
    for (auto& model : alternative) model.relative_steps = true;
    std::array<ValuePacket, quadrants> trial;
    code_primary(alternative, trial.data());

    const auto bytes = [&](const ValuePacket* data) {
        size_t size = 0;
        for (size_t r = 0; r < layout.primary_count; ++r) size += data[r].size();
        return size;
    };
    if (bytes(trial.data()) >= bytes(packets)) return;
    session.luma = std::move(alternative);
    std::move(trial.begin(), trial.begin() + layout.primary_count, packets);
}

// Group encoders and stream-level dispatch.

template <unsigned depth>
EncodedGroup encode_group(std::vector<Frame> batch, const Layout& layout, MotionRows& pool, Operation& op) {
    const auto& shapes = layout.planes;
    const auto& primary = shapes.front();
    Session<depth> session(layout, batch.size() > 1);
    ErrorHelper<depth> helper(pool.budget);
    EncodedGroup output(batch.size(), layout);
    const bool regular = has_regular_metadata(batch);
    for (size_t i = 0; i < batch.size(); ++i) {
        op.check_encoding();
        auto& frame = batch[i];
        auto& header = output.headers[i];
        auto* packets = output.frame_values(i);
        const bool first = i == 0;
        const bool price_next = i + 1 < batch.size();

        // Jobs finish before their borrowed planes and padding buffers leave scope, even on failure.
        std::array<Bytes, Layout::max_planes> high;
        std::array<std::future<SecondaryMap>, Layout::max_planes - 1> jobs;
        for (size_t c = 1; c < shapes.size(); ++c) {
            auto permit = pool.budget.try_take();
            const auto policy = permit ? std::launch::async : std::launch::deferred;
            jobs[c - 1] = std::async(policy, [&, c, permit = std::move(permit)]() mutable {
                auto active = std::move(permit);
                auto plane = take_samples<depth>(frame, c, high[c]);
                auto& prior = session.previous[c];
                auto map = select_secondary_map<depth>(plane, prior, shapes[c]);
                const auto task = layout.task_for_plane(c);
                packets[task] = encode_secondary(plane, shapes[c], session.secondary[c - 1], prior, map.tiles);
                prior = std::move(plane);
                return map;
            });
        }

        auto current = take_samples<depth>(frame, 0, high[0]);
        const auto motion = session.choose(current, pool);
        std::array<MotionRows::Retry<SecondaryMap>, Layout::max_planes - 1> retries;
        // Retry only after the first luma batch is queued. Ten-bit opening
        // scale trials can drain and restart the helper in the same frame.
        bool offered = false;
        const auto offer_secondary = [&] {
            if (offered) return;
            offered = true;
            for (size_t c = 1; c < shapes.size(); ++c) retries[c-1].offer(pool, jobs[c-1]);
        };
        header.data.push_back(uint8_t(motion.mode | (first ? 128 : 0)));
        header.metadata(frame, first, regular);
        if (motion.mode == warped_mode) header.blob(motion.field);
        if (motion.mode) header.map(motion.tiles, primary, motion.wire_tiles);

        const auto& ref = session.reference(motion.mode);
        const auto code_primary = [&](auto& models, ValuePacket* dest) {
            encode_primary<false, depth>(current, primary, layout.primary_regions(), models, ref, motion.tiles,
                                         helper, dest, price_next, (1 << depth) - 1, offer_secondary);
        };
        code_primary(session.luma, packets);
        if constexpr (depth == 10) {
            if (first) resolve_opening_scale(layout, session, price_next, packets, code_primary);
        }
        session.previous[0] = std::move(current);

        for (size_t c = 1; c < shapes.size(); ++c) {
            retries[c-1].join();
            auto secondary = jobs[c - 1].get();
            if (secondary.tiles.empty()) continue;
            header.data.front() |= chroma_flag(c);
            header.map(secondary.tiles, shapes[c], secondary.plan);
        }
        if constexpr (depth == 10) {
            for (size_t c = 0; c < shapes.size(); ++c) output.store_padding(i, c, high[c]);
        }
        op.frame_done();
    }
    if constexpr (depth == 10)
        output.storage_mode = unsigned(!output.padding.empty()) | (session.luma[0].relative_steps ? 4u : 0u);
    return output;
}

// A single off-lattice word (including any upper bit) requires native ten-bit prediction.
EncodedGroup encode_ten(std::vector<Frame> group, const Layout& layout, MotionRows& pool, Operation& op) {
    for (const auto& frame : group) {
        op.check_encoding();
        for (const auto& plane : frame.words) {
            if (std::any_of(plane.begin(), plane.end(), [](uint16_t word) { return (word & 0xfc03) != 0; }))
                return encode_group<10>(std::move(group), layout, pool, op);
        }
    }
    auto encoded = encode_group<8>(std::move(group), layout, pool, op);
    encoded.storage_mode = 2;
    return encoded;
}

#include "detail/spatial/NativeGroup.inc"

auto group_encoder(std::string_view revision) {
    if (revision == depth_revision) return &encode_depth_group;
    if (revision == ten_revision) return &encode_ten;
    if (revision == word_revision) return &encode_group<16>;
    return &encode_group<8>;
}
} // namespace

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
    // Let container decoding use one group share of the available CPUs.
    VideoSource source(input, raw, capacity.threads / capacity.cores);
    Frame frame;
    require(source.next(frame), "Input contains no video frames");
    const auto& layout = *source.layout;
    Publication publication(output);
    auto& out = publication.out;
    const auto encode = group_encoder(layout.revision);
    out.write(layout.wire_revision.data(), layout.wire_revision.size());
    number(out, 50, 1);
    number(out, layout.width);
    number(out, layout.height);
    number(out, layout.name.size(), 1);
    out.write(layout.name.data(), layout.name.size());
    number(out, source.timebase.num);
    number(out, source.timebase.den);
    const auto count_pos = out.tellp();
    number(out, 0, 8);
    uint64_t frames = 0;
    MotionRows pool(capacity.threads);
    // Completion frees a core immediately. Only publication requires input order.
    std::counting_semaphore<> completed{0};
    size_t waiting = 0;
    std::deque<std::future<EncodedGroup>> pending;
    std::vector<Frame> group;
    auto publish = [&] {
        auto ready = op.join(pending.front());
        pending.pop_front();
        ready.publish(out);
        op.poll();
    };
    auto submit = [&] {
        pending.push_back(std::async(std::launch::async, [&, batch = std::move(group)]() mutable {
            struct Notify {
                std::counting_semaphore<>& done;
                ~Notify() { done.release(); }
            } notify{completed};
            auto coordinator = pool.budget.enter();
            return encode(std::move(batch), layout, pool, op);
        }));
        group.clear();
        // Keep the same physical-core limit on active groups. Backpressure
        // the reader if a full wave of results is waiting behind a slow group.
        if (pending.size() - waiting == capacity.cores) {
            while (!completed.try_acquire_for(std::chrono::milliseconds(50))) op.poll();
            ++waiting;
        }
        while (completed.try_acquire()) ++waiting;
        while (waiting && (waiting >= capacity.cores ||
               pending.front().wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
            publish();
            --waiting;
        }
        op.poll();
    };
    try {
        do {
            if (group.empty()) group.reserve(frames_per_group);
            group.push_back(std::move(frame));
            ++frames;
            if (group.size() == frames_per_group) submit();
            else op.poll();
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
} // namespace vheng50
