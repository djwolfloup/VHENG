#pragma once
#include "../../../detail/spatial/Raster.hpp"

namespace reader_spatial50 {
using namespace spatial50;

struct InputPacket {
    InputBytes zeros, errors;
};

// The primary decoder keeps the uncommon tail out of its raster loop.
// The secondary decoder resolves the same exponent and suffix rules inline.
template <unsigned depth, bool packed>
[[gnu::always_inline]] inline unsigned read_suffix(entropy::RangeDecoder<packed>& coder,
        MagnitudeBank<depth>& bank, unsigned e, unsigned limit) {
    unsigned m = 1;
    for (unsigned j = e; j--;) {
        m <<= 1;
        if (m < (limit >> j)) m |= unsigned(coder.code(bank.suffix[j], false));
    }
    return m;
}

template <unsigned depth, bool packed>
[[gnu::always_inline]] inline void extend_exponent(entropy::RangeDecoder<packed>& coder,
        MagnitudeBank<depth>& bank, unsigned order, unsigned limit, unsigned& e) {
    e = 2;
    while (depth < 16 ? e < depth - 1 : (2u << e) <= limit) {
        auto& p = bank.exponent[e][magnitude_band(order, e)];
        if (!coder.code(p, false, 1024)) break;
        ++e;
    }
}

template <unsigned depth>
[[gnu::noinline]] unsigned magnitude_tail(entropy::Decoder& coder, MagnitudeBank<depth>& bank,
        unsigned order, unsigned limit, unsigned& e) {
    extend_exponent(coder, bank, order, limit, e);
    return read_suffix(coder, bank, e, limit);
}

template <unsigned depth>
[[gnu::always_inline]] inline unsigned primary_magnitude(entropy::Decoder& coder, ValueState<depth>& model,
        MagnitudeBank<depth>& bank, unsigned ctx, unsigned order, unsigned limit,
        bool temporal, bool busy, unsigned& e) {
    e = 0;
    if constexpr (depth == 16) {
        if (limit < 2) return 1;
    }
    const unsigned recent = std::min(order, 3u);
    auto& row = model.luma[ctx];
    auto& one = [&]() -> Probability& {
        if constexpr (depth < 16) {
            if (busy) {
                auto& active = model.busy[ctx];
                return (temporal ? active.temporal : active.spatial)[recent];
            }
        }
        return (temporal ? row.temporal : row.spatial)[recent];
    }();
    if (!coder.code(one, false, 256)) return 1;
    e = 1;
    if (depth < 16 || limit >= 4) {
        if (coder.code(row.second[recent], false, 256))
            return magnitude_tail(coder, bank, order, limit, e);
    }
    if constexpr (depth == 16) {
        if (limit == 2) return 2;
    }
    return 2u + unsigned(coder.code(bank.suffix[0], false));
}

template <unsigned depth>
unsigned secondary_magnitude(entropy::RangeDecoder<true>& coder, MagnitudeBank<depth>& bank,
                             unsigned order, unsigned limit, unsigned& e) {
    e = 0;
    if constexpr (depth == 16) {
        if (limit < 2) return 1;
    }
    auto& one = bank.exponent[0][magnitude_band(order, 0)];
    if (!coder.code(one, false, 256)) return 1;
    e = 1;
    if (depth < 16 || limit >= 4) {
        auto& two = bank.exponent[1][magnitude_band(order, 1)];
        if (coder.code(two, false, 256)) extend_exponent(coder, bank, order, limit, e);
    }
    return read_suffix(coder, bank, e, limit);
}

[[gnu::noinline]] bool adjusted_label(auto& errors, Probability& p, unsigned index) {
    auto adjusted = sign_price(p, index);
    const bool bit = errors.code(adjusted, false);
    p.update(bit);
    return bit;
}

// Keep the arithmetic loop separate from packet setup for every sample depth.
template <bool first, bool indexed = false, unsigned depth>
[[gnu::noinline]] void raster_row(Plane<depth>& native, Shape shape, ValueState<depth>& model,
        const Plane<depth>& ref, const InputBytes& tiles, entropy::RangeDecoder<!first>& zero_stream,
        entropy::RangeDecoder<!first>& errors, int row, int ceiling, Region region) {
    auto zero = zero_stream;
    constexpr bool video_luma_reader = first && !indexed && depth < 16;
    RasterRow<first, indexed, depth, video_luma_reader> raster(native, shape, region, row, model);
    for (int x = 0; x < raster.w; ++x) {
        const size_t i = raster.start + x;
        const auto context = raster.predict(x, ref, tiles);
        int pred = 0;
        if constexpr (!video_luma_reader) pred = context.value(ref, i, ceiling);
        auto& top = raster.state[x];
        const auto [zi, slot, axis] = raster.lookup(i, x, context, indexed && pred == 0);
        int error = 0;
        const bool nz = zero.code(model.zero_probability(zi, slot), false, first ? 256 : 1024);
        // Keep the preceding row intact until the entire new column is ready.
        Column next{uint8_t((top.history << 1) | nz), 0, 0};
        if constexpr (depth < 16) raster.earlier = uint8_t((raster.earlier << 1) | nz);
        // Video luma's zero context depends on the neighbours alone.
        if constexpr (video_luma_reader) pred = context.value(ref, i, ceiling);
        if (nz) {
            const auto miss = raster.nonzero(x, pred, ceiling, context.key);
            auto& bank = model.banks[miss.context];
            unsigned e;
            unsigned m;
            if constexpr (first)
                m = primary_magnitude(errors, model, bank, miss.context, miss.order, miss.limit(), context.temporal, axis >= 8, e);
            else
                m = secondary_magnitude(errors, bank, miss.order, miss.limit(), e);
            bool negative = m > miss.up;
            if (miss.needs_sign(m)) {
                auto& p = bank.sign[e][miss.orientation];
                bool bit;
                if (first && context.tie && e < prior_orders) [[unlikely]]
                    bit = adjusted_label(errors, p, (miss.context * prior_orders + e) * 2 + miss.shared());
                else
                    bit = errors.code(p, false);
                negative = bit != miss.invert;
            }
            error = negative ? -int(m) : int(m);
        }
        next.record_error(error);
        top = next;
        raster.previous_sign = next.sign;
#if VHENG_SENSORS
        if (pred + error < 0 || pred + error > ceiling) throw std::logic_error("Residual outside native range");
#endif
        native[i] = static_cast<Pixel<depth>>(pred + error);
    }
    zero_stream = zero;
}

// The caller sizes the destination before any worker borrows it.
template <bool first, bool indexed = false, unsigned depth>
void decode_rows(Plane<depth>& plane, const InputPacket& packet, Shape shape, Region region,
                 ValueState<depth>& model, const Plane<depth>& ref, const InputBytes& tiles,
                 int ceiling = (1 << depth) - 1) {
    entropy::RangeDecoder<!first> zero(packet.zeros), error(packet.errors);
    model.history.assign(region.width, {});
    for (int y = region.y; y < region.end_row; ++y)
        raster_row<first, indexed>(plane, shape, model, ref, tiles, zero, error, y, ceiling, region);
    zero.finish();
    error.finish();
}
} // namespace reader_spatial50
