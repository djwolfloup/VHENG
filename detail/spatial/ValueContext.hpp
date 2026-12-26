#pragma once
#include "VHENG_Entropy.hpp"
#include "OverwriteBuffer.hpp"
#include "Prediction.hpp"
#include "Priors.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <stdexcept>
#include <vector>
#include <cmath>
#include <bit>
#include <type_traits>

namespace spatial50 {
using Bytes = std::vector<uint8_t>;
using entropy::Probability;
#include "TieOdds.hpp"

// Video sample width is bound once at group dispatch. Depth maps have a separate policy.
template <unsigned depth> using Pixel = std::conditional_t<depth == 8, uint8_t, uint16_t>;
template <unsigned depth> using Plane = OverwriteBuffer<Pixel<depth>>;

// These priors are part of the program. Validate the tables once at compilation.
inline constexpr unsigned contexts = 369, prior_orders = 8;
inline constexpr unsigned luma_zeros = 207 * 4 * 4 * 5, chroma_positions = contexts * 4;
// The source priors have four neighbour flags and three diagonal counts per position.
inline constexpr unsigned chroma_zeros = chroma_positions * 4 * 3, chroma_rows = 9;
inline constexpr unsigned prior_bank = 3 * prior_orders * contexts;
static_assert(std::size(luma_counts) == luma_zeros + prior_bank + 6 * contexts);
static_assert(std::size(chroma_counts) == chroma_zeros + prior_bank);
static_assert(std::size(sign_counts) == contexts * prior_orders);
static_assert(std::size(tie_odds) == 2 * contexts * prior_orders);
consteval bool valid_counts(std::span<const uint8_t> counts) {
    for (auto packed : counts)
        if (!(packed >> 4) || !(packed & 15)) return false;
    return true;
}
static_assert(valid_counts(luma_counts) && valid_counts(chroma_counts) && valid_counts(sign_counts));

inline constexpr Probability unpack_prior(unsigned v) {
    return Probability{uint16_t(v >> 4), uint16_t(v & 15)};
}

// The quiet, exact-neighbour contexts pool the two old horizontal activity
// classes. Derive the starting counts once, without a setup pass for each group.
inline constexpr auto luma_zero_priors = [] {
    std::array<Probability, luma_zeros> result{};
    constexpr unsigned stride = 207 * 4 * 5;
    for (unsigned i = 0; i < result.size(); ++i) {
        if (i / 5 % 4) {
            result[i] = unpack_prior(luma_counts[i]);
            continue;
        }
        const unsigned base = i % stride + (i / (2 * stride)) * stride;
        const unsigned a = luma_counts[base], b = luma_counts[base + 2 * stride];
        const unsigned z = (a >> 4) + (b >> 4), n = z + (a & 15) + (b & 15);
        const unsigned value = std::clamp((16 * z + n / 2) / n, 1u, 15u);
        result[i] = Probability(uint16_t(value), uint16_t(16 - value));
    }
    return result;
}();

// Flags are the low bits of the two histories counted by axis. Only flags 0
// can reach band 0. The four flag pairs therefore occupy 3 + 2 + 2 + 2 rows.
inline constexpr unsigned chroma_row(unsigned position, unsigned flags, unsigned axis) {
    const unsigned band = (axis >= 1) + (axis >= 4);
    return position * chroma_rows + 2 * flags + band;
}
inline constexpr auto history_population = [] {
    std::array<uint8_t, 256> table{};
    for (unsigned i = 0; i < 256; ++i) table[i] = uint8_t(std::popcount(i));
    return table;
}();

using ZeroRow = std::array<Probability, 3>;
inline constexpr auto video_zero_priors = [] {
    std::array<ZeroRow, luma_zeros> rows{};
    for (unsigned i = 0; i < rows.size(); ++i) rows[i].fill(luma_zero_priors[i]);
    return rows;
}();

// Regional video uses the same immutable starting rows on both sides of
// the seam. Apply the overrides once at compile time, before any group starts.
inline constexpr auto regional_zero_priors = [] {
    struct Start { uint16_t index; uint8_t z, o; };
    constexpr Start overrides[] = {
#include "../../ZeroStart.inc"
    };
    auto rows = video_zero_priors;
    for (auto p : overrides) rows[p.index / 3][p.index % 3] = Probability(p.z, p.o);
    return rows;
}();

// Preserve column parity when both causal flags are clear. Pool the
// original priors at their mean strength once, outside group processing.
inline unsigned video_zero_index(unsigned gradient, unsigned flags, unsigned parity, unsigned density) {
    return (gradient * 5 + (flags ? flags + 1 : parity)) * 5 + density;
}
inline ZeroRow pooled_zero_row(const auto& source, unsigned gradient, unsigned flags,
                               unsigned parity, unsigned density) {
    const unsigned step = flags ? 1 : 2;
    const unsigned count = 4 / step;
    ZeroRow row{};
    for (unsigned j = 0; j < 3; ++j) {
        unsigned zeros = 0, samples = 0;
        for (unsigned a = parity; a < 4; a += step) {
            const auto& p = source[((gradient + 207 * a) * 4 + flags) * 5 + density][j];
            zeros += p.zero;
            samples += p.total;
        }
        const unsigned total = (samples + count / 2) / count;
        const unsigned z = std::clamp((zeros * total + samples / 2) / samples, 1u, total - 1);
        row[j] = Probability(z, total - z);
    }
    return row;
}

inline const auto& compact_priors(bool regional) {
    static const auto sets = [] {
        std::array<std::array<ZeroRow, 207 * 25>, 2> result{};
        for (unsigned r = 0; r < 2; ++r) {
            const auto& source = r ? regional_zero_priors : video_zero_priors;
            for (unsigned g = 0; g < 207; ++g)
                for (unsigned f = 0; f < 4; ++f)
                    for (unsigned p = 0; p < (f ? 1u : 2u); ++p)
                        for (unsigned d = 0; d < 5; ++d)
                            result[r][video_zero_index(g, f, p, d)] = pooled_zero_row(source, g, f, p, d);
        }
        return result;
    }();
    return sets[regional];
}

inline constexpr auto chroma_zero_priors = [] {
    std::array<Probability, chroma_zeros> values{};
    for (unsigned i = 0; i < values.size(); ++i) values[i] = unpack_prior(chroma_counts[i]);
    return values;
}();

inline constexpr auto chroma_band_priors = [] {
    std::array<ZeroRow, chroma_positions * chroma_rows> rows{};
    for (unsigned pos = 0; pos < chroma_positions; ++pos) {
        for (unsigned flags = 0; flags < 4; ++flags) {
            const auto* p = chroma_zero_priors.data() + (4 * pos + flags) * 3;
            const ZeroRow row{p[0], p[1], p[2]};
            if (!flags) rows[chroma_row(pos, flags, 0)] = row;
            rows[chroma_row(pos, flags, 1)] = row;
            rows[chroma_row(pos, flags, 4)] = row;
        }
    }
    return rows;
}();

inline Probability sign_price(Probability p, unsigned index) {
    const unsigned odds = tie_odds[index];
    if (odds == 65536u) return p;
    const uint64_t zeros = uint64_t(p.zero) * 65536u, total = zeros + uint64_t(p.one()) * odds;
    const auto z = std::clamp<uint64_t>((1023 * zeros + total / 2) / total, 1, 1022);
    return {uint16_t(z), uint16_t(1023 - z)};
}

// Orient the 3 x 3 sign combinations in gradient order. The shared-sign priors occupy 0 and 8.
inline unsigned sign_context(int left, int above, int gradient) {
    return unsigned(4 + (left + 3 * above) * (gradient < 0 ? -1 : 1));
}
inline unsigned magnitude_band(unsigned order, unsigned e) {
    return (order >= e + 2) + (order >= e + 3);
}
inline bool shared_sign(unsigned orientation) {
    return orientation == 0 || orientation == 8;
}

// Each column holds the prior row until the current sample is restored.
// Only the two immediately preceding columns are read from the new row.
struct Column {
    uint8_t history = 0;
    int8_t sign = 0;
    uint8_t order = 0;

    void record_error(int error) {
        sign = int8_t((error > 0) - (error < 0));
        order = uint8_t(std::bit_width(unsigned(std::abs(error))));
    }
};
using RasterHistory = std::vector<Column>;

// A sign is coded only when both directions fit. Then 2*m <= ceiling,
// so the highest exponent has no sign model, even for a full-range plane.
template <unsigned depth> struct MagnitudeBank {
    std::array<Probability, depth - 1> suffix;
    std::array<std::array<Probability, 3>, depth - 1> exponent;
    std::array<std::array<Probability, 9>, depth - 1> sign;
};
using Quartet = std::array<Probability, 4>;
struct Luma {
    Quartet spatial, temporal, second;
};
struct Busy {
    Quartet spatial, temporal;
};

// The first two luma decisions have independent histories for each region.
inline constexpr auto luma_priors = [] {
    std::array<Luma, contexts> rows{};
    for (unsigned ctx = 0; ctx < contexts; ++ctx) {
        const auto* row = luma_counts + luma_zeros + 3 * prior_orders * ctx;
        auto quartet = [&](unsigned e) {
            const auto* p = luma_counts + luma_zeros + prior_bank + 6 * ctx + 3 * e;
            return Quartet{unpack_prior(row[e]), unpack_prior(p[0]), unpack_prior(p[1]), unpack_prior(p[2])};
        };
        const auto start = quartet(0);
        rows[ctx] = {start, start, quartet(1)};
    }
    return rows;
}();

inline constexpr auto busy_priors = [] {
    std::array<Busy, contexts> rows{};
    for (unsigned ctx = 0; ctx < contexts; ++ctx)
        rows[ctx] = {luma_priors[ctx].spatial, luma_priors[ctx].temporal};
    return rows;
}();

// Expand only the depths and plane types actually used. Each immutable table
// is built once, then copied into private, independently adapting histories.
template <unsigned depth, bool first>
const std::vector<MagnitudeBank<depth>>& magnitude_priors() {
    static const auto initial = [] {
        const auto* data = first ? luma_counts + luma_zeros : chroma_counts + chroma_zeros;
        std::vector<MagnitudeBank<depth>> banks(contexts);
        for (unsigned ctx = 0; ctx < contexts; ++ctx) {
            auto& bank = banks[ctx];
            const auto* row = data + 3 * prior_orders * ctx;
            // Orders beyond the trained range start at equal odds.
            for (unsigned e = 0; e < std::min(depth - 1, prior_orders); ++e) {
                bank.sign[e].fill(unpack_prior(row[2 * prior_orders + e]));
                if constexpr (first)
                    bank.sign[e][0] = bank.sign[e][8] = unpack_prior(sign_counts[ctx * prior_orders + e]);
                bank.suffix[e] = unpack_prior(row[prior_orders + e]);
                if (!first || e >= 2) bank.exponent[e].fill(unpack_prior(row[e]));
            }
        }
        return banks;
    }();
    return initial;
}

enum class ModelUse { secondary, video, regional, scan };
template <unsigned depth> struct ValueState {
    static_assert(depth == 8 || depth == 10 || depth == 16);
    RasterHistory history;
    bool relative_steps = false;
    std::vector<Probability> zero;
    std::vector<ZeroRow> zero_band;
    std::vector<MagnitudeBank<depth>> banks;
    std::vector<Luma> luma;
    std::vector<Busy> busy;

    Probability& zero_probability(unsigned index, unsigned slot) {
        if constexpr (depth == 16) return zero[index];
        else return zero_band[index][slot];
    }

    explicit ValueState(ModelUse use) {
        if (use == ModelUse::secondary) {
            if constexpr (depth == 16) zero.assign(chroma_zero_priors.begin(), chroma_zero_priors.end());
            else zero_band.assign(chroma_band_priors.begin(), chroma_band_priors.end());
            banks = magnitude_priors<depth, false>();
            return;
        }

        if constexpr (depth == 16) {
            zero.assign(luma_zero_priors.begin(), luma_zero_priors.end());
        } else {
            const auto& rows = compact_priors(use == ModelUse::regional);
            zero_band.assign(rows.begin(), rows.end());
            busy.assign(busy_priors.begin(), busy_priors.end());
        }
        banks = magnitude_priors<depth, true>();
        luma.assign(luma_priors.begin(), luma_priors.end());
    }
};

template <bool first, unsigned depth>
Probability& magnitude_probability(ValueState<depth>& model, unsigned ctx, unsigned order, unsigned e,
                                   bool temporal, bool busy) {
    if (!first || e >= 2) return model.banks[ctx].exponent[e][magnitude_band(order, e)];
    const unsigned recent = std::min(order, 3u);
    if (e == 1) return model.luma[ctx].second[recent];
    if constexpr (depth < 16) {
        if (busy) {
            auto& b = model.busy[ctx];
            return (temporal ? b.temporal : b.spatial)[recent];
        }
    }
    auto& luma = model.luma[ctx];
    return (temporal ? luma.temporal : luma.spatial)[recent];
}
template <class Coder>
bool code_label(Coder& coder, Probability& p, bool label, unsigned ctx, unsigned e, bool shared, bool tie) {
    if (!tie || e >= prior_orders) return coder.code(p, label);
    auto adjusted = sign_price(p, (ctx * prior_orders + e) * 2 + shared);
    const bool bit = coder.code(adjusted, label);
    p.update(bit);
    return bit;
}
} // namespace spatial50
