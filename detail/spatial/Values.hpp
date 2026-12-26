#pragma once
#include "ErrorHelper.hpp"
#include "Raster.hpp"

namespace spatial50 {

struct ValuePacket {
    Bytes zeros, errors;
    size_t size() const { return zeros.size() + errors.size(); }
};

// Each thread writes only its own arithmetic state and vector header.
// Packet payloads remain in their original allocations after the handoff.
struct Streams {
    struct alignas(64) Stream {
        Bytes bytes;
        entropy::Encoder coder{bytes};
    };
    Stream zeros, errors;
    entropy::Encoder& zero() { return zeros.coder; }
    entropy::Encoder& error() { return errors.coder; }
    ValuePacket seal() {
        zero().finish();
        error().finish();
        return {std::move(zeros.bytes), std::move(errors.bytes)};
    }
};

template <bool first, bool indexed = false, bool priced = false, unsigned depth, class Errors>
void raster_row(const Plane<depth>& native, Shape shape, ValueModels<depth>& model, const Plane<depth>& ref, const Bytes& tiles,
                entropy::Encoder& zero, Errors& errors, int row, int ceiling, Region region) {
    RasterRow<first, indexed, depth> raster(native, shape, region, row, model);
    for (int x = 0; x < raster.w; ++x) {
        const size_t i = raster.start + x;
        const auto context = raster.predict(x, ref, tiles);
        const int pred = context.value(ref, i, ceiling);
        auto& top = raster.state[x];
        const auto [zi, slot, axis] = raster.template lookup<priced>(i, x, context, indexed && pred == 0);
        const int error = int(native[i]) - pred;
        // Tile pricing retains its independent activity history.
        unsigned coding_index = zi;
        if constexpr (priced && depth < 16)
            coding_index = video_zero_index(context.zero_key, (zi / 5) % 4, x & 1, zi % 5);
        const bool nz = zero.code(model.zero_probability(coding_index, slot), error != 0, first ? 256 : 1024);
        if constexpr (priced && depth < 16) model.zero[zi].update(nz, 256);
        raster.advance(top, nz);
        if (nz) {
            const auto miss = raster.nonzero(x, pred, ceiling, context.key);
            const unsigned actual = std::abs(error);
            const bool label = (error < 0) != miss.invert;
            if constexpr (first) {
                using Miss = LumaMiss<Pixel<depth>>;
                errors.push_back(
                    {uint16_t(miss.context), Pixel<depth>(actual), Pixel<depth>(miss.limit()),
                     uint8_t(miss.order + Miss::stride * miss.orientation),
                     uint8_t(miss.needs_sign(actual) * Miss::code_sign + miss.shared() * Miss::shared_sign +
                             label * Miss::negative_label + context.tie * Miss::adjusted_odds +
                             context.temporal * Miss::temporal_tile + (axis >= 8) * Miss::busy)});
            } else {
                unsigned e;
                magnitude<first>(errors, model, miss.context, miss.order, miss.limit(), actual,
                                 context.temporal, axis >= 8, e);
                if (miss.needs_sign(actual)) {
                    auto& p = model.banks[miss.context].sign[e][miss.orientation];
                    code_label(errors, p, label, miss.context, e, miss.shared(), context.tie);
                }
            }
        }
        raster.record(top, error);
    }
}

// Each published slot retains its own model and error coder until consumed.
template <bool indexed, bool priced, unsigned depth, class OnStart>
void submit_region(const Plane<depth>& native, Shape shape, Region region, ValueModels<depth>& model,
                 const Plane<depth>& ref, const Bytes& tiles, ErrorHelper<depth>& helper,
                 entropy::Encoder& zeros, entropy::Encoder& errors, int ceiling, const OnStart& on_start) {
    model.history.assign(region.width, {});
    for (int row = region.y; row < region.end_row;) {
        const int last = std::min(region.end_row, row + 8);
        auto& batch = helper.acquire(model, errors, priced);
        batch.reserve(size_t(last - row) * region.width);
        for (int y = row; y < last; ++y)
            raster_row<true, indexed, priced>(native, shape, model, ref, tiles, zeros, batch, y, ceiling, region);
        if (!batch.empty()) helper.publish(on_start);
        row = last;
    }
}

// Keep every arithmetic stream alive until the single ordered helper has drained.
struct NoRetry { void operator()() const {} };
template <bool indexed = false, unsigned depth, class OnStart = NoRetry>
void encode_primary(const Plane<depth>& native, Shape shape, std::span<const Region> regions,
                    std::span<ValueModels<depth>> models, const Plane<depth>& ref, const Bytes& tiles,
                    ErrorHelper<depth>& helper, ValuePacket* dest, bool price_next, int ceiling = (1 << depth) - 1, const OnStart& on_start = {}) {
    std::array<Streams, quadrants> streams;
    const auto submit = price_next ? submit_region<indexed, true, depth, OnStart> : submit_region<indexed, false, depth, OnStart>;
    try {
        for (size_t r = 0; r < regions.size(); ++r)
            submit(native, shape, regions[r], models[r], ref, tiles, helper, streams[r].zero(), streams[r].error(),
                   ceiling, on_start);
    } catch (...) {
        helper.finish();
        throw;
    }
    helper.finish();
    for (size_t r = 0; r < regions.size(); ++r) dest[r] = streams[r].seal();
}

// Keep the growing vectors local to the worker until both packets are sealed.
template <unsigned depth>
ValuePacket encode_secondary(const Plane<depth>& plane, Shape shape, ValueModels<depth>& model,
                             const Plane<depth>& ref, const Bytes& tiles) {
    Streams streams;
    model.history.assign(shape.w, {});
    for (int y = 0; y < shape.h; ++y)
        raster_row<false>(plane, shape, model, ref, tiles, streams.zero(), streams.error(), y,
                          (1 << depth) - 1, shape.full());
    return streams.seal();
}

} // namespace spatial50
