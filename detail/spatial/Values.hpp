#pragma once
#include "VHENG_Entropy.hpp"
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
template <unsigned depth> using Plane = std::vector<Pixel<depth>>;
// These priors are part of the program. Validate the tables once at compilation.
inline constexpr unsigned contexts = 369, prior_orders = 8;
inline constexpr unsigned luma_zeros = 207 * 4 * 4 * 5, chroma_zeros = contexts * 4 * 4 * 3;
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
// Each column holds the prior row until the current sample is restored.
// Only the two immediately preceding columns are read from the new row.
struct Column {
    uint8_t history = 0;
    int8_t sign = 0;
    uint8_t order = 0;
};
using RasterHistory = std::vector<Column>;

// The quiet, exact-neighbour contexts pool the two old horizontal activity
// classes. Derive the packed prior once, without a setup pass for each group.
inline constexpr auto luma_zero_priors = [] {
    std::array<uint8_t, luma_zeros> result{};
    constexpr unsigned stride = 207 * 4 * 5;
    for (unsigned i = 0; i < result.size(); ++i) {
        if (i / 5 % 4) {
            result[i] = luma_counts[i];
            continue;
        }
        const unsigned base = i % stride + (i / (2 * stride)) * stride;
        const unsigned a = luma_counts[base], b = luma_counts[base + 2 * stride];
        const unsigned z = (a >> 4) + (b >> 4), n = z + (a & 15) + (b & 15);
        const unsigned value = std::clamp((16 * z + n / 2) / n, 1u, 15u);
        result[i] = uint8_t((value << 4) | (16 - value));
    }
    return result;
}();

inline Probability sign_price(Probability p, unsigned index) {
    const unsigned odds = tie_odds[index];
    if (odds == 65536u) return p;
    const uint64_t zeros = uint64_t(p.zero) * 65536u, total = zeros + uint64_t(p.one()) * odds;
    const auto z = std::clamp<uint64_t>((1023 * zeros + total / 2) / total, 1, 1022);
    return {uint16_t(z), uint16_t(1023 - z)};
}

enum class ModelUse { secondary, first, priced_first };
template <unsigned depth> struct ValueModels {
    static_assert(depth == 8 || depth == 10 || depth == 16);
    // The highest exponent terminates by the sample bound. Its sign is
    // still coded, but it has no further exponent decision or suffix bit.
    struct Bank {
        std::array<Probability, depth - 1> suffix;
        std::array<std::array<Probability, 3>, depth - 1> exponent;
        std::array<std::array<Probability, 9>, depth> sign;
    };
    using Quartet = std::array<Probability, 4>;
    struct Luma {
        Quartet spatial, temporal, second;
    };
    struct Busy {
        Quartet spatial, temporal;
    };
    // Only a video encoder's first plane is used to price future tiles.
    struct Pricing {
        Quartet first;
        std::array<Probability, depth - 3> higher;
        std::array<Probability, depth> sign, shared_sign;
    };
    RasterHistory history;
    bool relative_steps = false;
    std::vector<Probability> zero;
    std::vector<std::array<Probability, 3>> zero_band;
    std::vector<Bank> banks;
    std::vector<Luma> luma;
    std::vector<Busy> busy;
    std::vector<Pricing> pricing;

    explicit ValueModels(ModelUse use) : banks(contexts) {
        const bool first = use != ModelUse::secondary, priced = use == ModelUse::priced_first;
        const auto* data = first ? luma_counts : chroma_counts;
        const auto* zeros = first ? luma_zero_priors.data() : chroma_counts;
        const unsigned count = first ? luma_zeros : chroma_zeros;
        auto unpack = [](unsigned v) {
            return Probability{uint16_t(v >> 4), uint16_t(v & 15)};
        };
        if (depth == 16 || priced) zero.reserve(count);
        if constexpr (depth < 16) zero_band.reserve(count);
        for (unsigned j = 0; j < count; ++j) {
            const auto p = unpack(zeros[j]);
            if (depth == 16 || priced) zero.push_back(p);
            if constexpr (depth < 16) zero_band.push_back({p, p, p});
        }
        if (first) {
            luma.resize(contexts);
            if constexpr (depth < 16) busy.resize(contexts);
        }
        if (priced) pricing.resize(contexts);
        for (unsigned ctx = 0; ctx < contexts; ++ctx) {
            auto& bank = banks[ctx];
            const auto* row = data + count + 3 * prior_orders * ctx;
            auto prior = [&](unsigned kind, unsigned e) {
                return e < prior_orders ? unpack(row[kind * prior_orders + e]) : Probability{};
            };
            for (unsigned e = 0; e < depth; ++e) {
                const auto sign = prior(2, e);
                const auto shared =
                    first && e < prior_orders ? unpack(sign_counts[ctx * prior_orders + e]) : Probability{};
                bank.sign[e].fill(sign);
                if (first) bank.sign[e][0] = bank.sign[e][8] = shared;
                if (priced) {
                    pricing[ctx].sign[e] = sign;
                    pricing[ctx].shared_sign[e] = shared;
                }
                if (e == depth - 1) break;
                bank.suffix[e] = prior(1, e);
                const auto exponent = prior(0, e);
                if (!first || e >= 2) bank.exponent[e].fill(exponent);
                if (priced && e >= 2) pricing[ctx].higher[e - 2] = exponent;
            }
            if (!first) continue;
            const auto* density = data + count + prior_bank + 6 * ctx;
            auto quartet = [&](unsigned e) {
                const auto* p = density + 3 * e;
                return Quartet{prior(0, e), unpack(p[0]), unpack(p[1]), unpack(p[2])};
            };
            const auto start = quartet(0);
            luma[ctx] = {start, start, quartet(1)};
            if constexpr (depth < 16) busy[ctx] = {start, start};
            if (priced) pricing[ctx].first = start;
        }
    }
};
inline int price(const Probability& p, bool one) {
    static const auto log = [] {
        std::array<int, 1024> t{};
        for (size_t i = 1; i < t.size(); ++i) t[i] = int(std::lround(4096 * std::log2(double(i))));
        return t;
    }();
    return log[p.total] - log[one ? p.one() : p.zero];
}
inline int median(int l, int t, int d) {
    return std::clamp(l + t - d, std::min(l, t), std::max(l, t));
}
inline int predict(int x, int y, int l, int t, int d) {
    if (!x) return t;
    return y ? median(l, t, d) : l;
}
inline constexpr int zero_diagonal(int q) {
    return 81 * ((q > 0) - (q < 0)) * (1 + (q <= -3 || q >= 3));
}
inline int zero_gradient(int q, int rest) {
    return std::abs(zero_diagonal(q) + rest);
}
// The two luma contexts differ only in the weight of their diagonal grade.
// Maximum magnitudes are 324 and 162. Keep the axial sums and final keys wide.
struct DiagonalTerms {
    int16_t error, zero;
};
static_assert(sizeof(DiagonalTerms) == 4);
// A compensated gradient spans twice the sample range. The 16-bit path
// saturates beyond the last class. Only native ten-bit luma can use scale 4.
template <int weak, int strong, unsigned maximum, bool paired = false> inline auto gradient_lookup(bool scaled) {
    using Entry = std::conditional_t<paired, DiagonalTerms, int8_t>;
    constexpr int bound = maximum == 1023 ? 2046 : 510;
    static constexpr auto table = [] {
        std::array<std::array<Entry, 2 * bound + 1>, maximum == 1023 ? 2 : 1> values{};
        for (size_t scale = 0; scale < values.size(); ++scale) {
            for (int d = -bound; d <= bound; ++d) {
                const int n = (d < 0 ? -d : d) >> (2 * scale);
                const int category = n < 2 ? n : n < weak ? 2 : n < strong ? 3 : 4;
                const int grade = d < 0 ? -category : category;
                if constexpr (paired)
                    values[scale][d + bound] = {int16_t(81 * grade), int16_t(zero_diagonal(grade))};
                else
                    values[scale][d + bound] = int8_t(grade);
            }
        }
        return values;
    }();
    const auto* origin = table[maximum == 1023 && scaled].data() + bound;
    return [origin](int d) {
        if constexpr (maximum > 1023) d = std::clamp(d, -510, 510);
        if constexpr (paired)
            return origin[d];
        else
            return int(origin[d]);
    };
}
// Orient the 3 x 3 sign combinations in gradient order. The shared-sign priors occupy 0 and 8.
inline unsigned sign_context(int left, int above, int gradient) {
    return unsigned(4 + (left + 3 * above) * (gradient < 0 ? -1 : 1));
}
inline unsigned magnitude_band(unsigned order, unsigned e) {
    return (order >= e + 2) + (order >= e + 3);
}
// All writers and readers visit the same bounded exponent and suffix.
// The asynchronous writer additionally advances the encoder's pricing history.
template <unsigned depth>
Probability& first_magnitude(ValueModels<depth>& model, unsigned ctx, unsigned recent, bool temporal, bool busy) {
    if constexpr (depth < 16) {
        if (busy) {
            auto& b = model.busy[ctx];
            return (temporal ? b.temporal : b.spatial)[recent];
        }
    }
    auto& luma = model.luma[ctx];
    return (temporal ? luma.temporal : luma.spatial)[recent];
}
template <bool first, bool priced = false, unsigned start = 0, unsigned depth, class Coder>
unsigned magnitude(Coder& coder, ValueModels<depth>& model, unsigned ctx, unsigned order, unsigned limit,
                   unsigned actual, bool temporal, bool busy, unsigned& e) {
    auto& bank = model.banks[ctx];
    const unsigned recent = std::min(order, 3u);
    e = start;
    while ((2u << e) <= limit) {
        auto& p = [&]() -> Probability& {
            if constexpr (first) {
                if (e == 0) return first_magnitude(model, ctx, recent, temporal, busy);
                if (e == 1) return model.luma[ctx].second[recent];
            }
            return bank.exponent[e][magnitude_band(order, e)];
        }();
        const bool more = coder.code(p, actual >= (2u << e), e < 2 ? 256 : 1024);
        if constexpr (priced) {
            auto& pool = model.pricing[ctx];
            if (e == 0)
                pool.first[recent].update(more, 256);
            else if (e >= 2)
                pool.higher[e - 2].update(more);
        }
        if (!more) break;
        ++e;
    }
    unsigned m = 1u << e;
    for (unsigned j = e; j--;) {
        const unsigned n = 1u << j;
        if (m + n <= limit && coder.code(bank.suffix[j], actual & n)) m += n;
    }
    return m;
}
template <class Coder>
bool code_label(Coder& coder, Probability& p, bool label, unsigned ctx, unsigned e, bool shared, bool tie) {
    if (!tie || e >= prior_orders) return coder.code(p, label);
    auto adjusted = sign_price(p, (ctx * prior_orders + e) * 2 + shared);
    const bool bit = coder.code(adjusted, label);
    p.update(bit);
    return bit;
}
}
#include "ErrorHelper.hpp"
namespace spatial50 {
struct ValuePacket {
    Bytes zeros, errors;
};
template <bool first, bool indexed = false, unsigned depth, class ZeroCoder, class Errors>
void raster_row(Plane<depth>& native, int w, ValueModels<depth>& model, const Plane<depth>& ref, const Bytes& tiles,
                ZeroCoder& zero, Errors& errors, int y, int ceiling) {
    auto& state = model.history;
    constexpr bool writing = std::is_same_v<ZeroCoder, entropy::Encoder>;
    constexpr bool deferred =
        writing && first && !indexed && std::is_same_v<Errors, std::vector<LumaMiss<Pixel<depth>>>>;
    constexpr bool video_luma_reader = first && !indexed && depth < 16 && std::is_same_v<Errors, entropy::Decoder>;
    constexpr int maximum = (1 << depth) - 1;
    const bool scaled = depth == 10 && model.relative_steps;
    const int activity_level = scaled ? 16 : 4;
    const auto diagonal_grade = gradient_lookup<6, 24, maximum, video_luma_reader>(scaled);
    const auto axial_grade = gradient_lookup<4, 12, maximum>(scaled);
    const int cols = (w + 15) / 16;
    static constexpr auto population = [] {
        std::array<uint8_t, 256> table{};
        for (unsigned i = 0; i < 256; ++i) table[i] = uint8_t(std::popcount(i));
        return table;
    }();
    uint8_t earlier = 0;
    int previous_sign = 0;
    for (int x = 0; x < w; ++x) {
        const size_t i = size_t(y) * w + x;
        const int l = x ? native[i - 1] : 0, t = y ? native[i - w] : 0, d = x && y ? native[i - w - 1] : 0;
        const int ar = y && x + 1 < w ? native[i - w + 1] : t;
        const unsigned tile = (y / 16) * cols + x / 16;
        const bool temporal = indexed ? !ref.empty() : !tiles.empty() && (tiles[tile / 8] & (1u << (tile % 8)));
        const bool interior = x && y;
        const bool compensated = temporal && interior;
        const int dl = temporal && x ? l - ref[i - 1] : l;
        const int dt = temporal && y ? t - ref[i - w] : t;
        const int dd = compensated ? d - ref[i - w - 1] : d;
        const int corr = predict(x, y, dl, dt, dd);
        const int pred = temporal ? std::clamp(ref[i] + corr, 0, ceiling) : corr;
        int key, zero_key;
        if (interior) {
            const int dr = !compensated ? ar : x + 1 < w ? ar - ref[i - w + 1] : dt;
            const auto q = diagonal_grade(dr - dt);
            const int rest = 9 * axial_grade(dt - dd) + axial_grade(dd - dl);
            if constexpr (video_luma_reader) {
                key = q.error + rest;
                zero_key = std::abs(q.zero + rest);
            } else {
                key = 81 * q + rest;
                if constexpr (first) zero_key = zero_gradient(q, rest);
            }
        } else {
            key = 365 + int(x != 0) + 2 * int(y != 0);
            if constexpr (first) zero_key = 203 + key - 365;
        }
        auto& top = state[x];
        const uint8_t left = x ? state[x - 1].history : 0;
        const int diagonal = ((left >> 1) & 1) + (x + 1 < w ? (state[x + 1].history & 1) : 0);
        const int flags = 2 * (top.history & 1) + (left & 1);
        int zi, den = diagonal;
        if constexpr (first) {
            int activity;
            if constexpr (indexed)
                activity = 2 * (pred == 0) + (x >= 2 && l == native[i - 2]);
            else {
                const bool vertical = y >= 2 ? std::abs(t - native[i - 2 * w]) >= activity_level
                                             : (y && x + 1 < w && std::abs(ar - t) >= activity_level);
                activity = flags == 0 ? 2 * vertical + (x & 1)
                                      : 2 * (x >= 2 && std::abs(l - native[i - 2]) >= activity_level) + vertical;
            }
            den += (x >= 2 ? (state[x - 2].history & 1) : 0) + ((top.history >> 1) & 1);
            zi = ((zero_key + 207 * activity) * 4 + flags) * 5 + den;
        } else
            zi = ((std::abs(key) * 4 + 2 * (y & 1) + (x & 1)) * 4 + flags) * 3 + diagonal;
        int error = writing ? int(native[i]) - pred : 0;
        unsigned axis = 0;
        bool nz;
        if constexpr (depth < 16) {
            axis = population[earlier] + population[top.history];
            const int spread = int(axis) - den - 2 * ((flags & 1) + (flags >> 1));
            const unsigned band = first ? (spread >= 1) + (spread >= 6) : (axis >= 1) + (axis >= 4);
            nz = zero.code(model.zero_band[zi][band], error != 0, first ? 256 : 1024);
            if constexpr (deferred) model.zero[zi].update(nz, 256);
            earlier = uint8_t((earlier << 1) | nz);
        } else
            nz = zero.code(model.zero[zi], error != 0, first ? 256 : 1024);
        top.history = uint8_t((top.history << 1) | nz);
        if (nz) {
            const unsigned actual = std::abs(error), down = pred, up = ceiling - pred;
            const unsigned ctx = std::abs(key), limit = std::max(down, up);
            const unsigned order = std::max(x ? unsigned(state[x - 1].order) : 0u, unsigned(top.order));
            const bool shared = first && previous_sign && previous_sign == top.sign;
            const bool invert = shared ? previous_sign < 0 : key < 0;
            const unsigned orientation = sign_context(previous_sign, top.sign, key);
            // For a spatial interior with l == t the median is always l.
            const bool tie = first && interior && !temporal && l == t && d != l;
            if constexpr (deferred) {
                using Miss = LumaMiss<Pixel<depth>>;
                errors.push_back(
                    {uint16_t(ctx), Pixel<depth>(actual), Pixel<depth>(limit),
                     uint8_t(order + Miss::stride * orientation),
                     uint8_t((actual <= up && actual <= down) * Miss::code_sign + shared * Miss::shared_sign +
                             ((error < 0) != invert) * Miss::negative_label + tie * Miss::adjusted_odds +
                             temporal * Miss::temporal_tile + (axis >= 8) * Miss::busy)});
            } else {
                unsigned e;
                unsigned m;
                if constexpr (video_luma_reader) {
                    // For full-range video the limit is at least 128.
                    auto& p = first_magnitude(model, ctx, std::min(order, 3u), temporal, axis >= 8);
                    const bool more = errors.code(p, false, 256);
                    e = 0;
                    m = more ? magnitude<true, false, 1>(errors, model, ctx, order, limit, 0, temporal, axis >= 8, e) : 1u;
                } else {
                    m = magnitude<first>(errors, model, ctx, order, limit, actual, temporal, axis >= 8, e);
                }
                bool negative = m > up;
                if (m <= up && m <= down) {
                    auto& p = model.banks[ctx].sign[e][orientation];
                    negative = code_label(errors, p, (error < 0) != invert, ctx, e, shared, tie) != invert;
                }
                if constexpr (!writing) error = negative ? -int(m) : int(m);
            }
        }
        previous_sign = (error > 0) - (error < 0);
        top.sign = int8_t(previous_sign);
        top.order = uint8_t(std::bit_width(unsigned(std::abs(error))));
        if constexpr (!writing) {
#if VHENG_SENSORS
            if (pred + error < 0 || pred + error > ceiling) throw std::logic_error("Residual outside native range");
#endif
            native[i] = static_cast<Pixel<depth>>(pred + error);
        }
    }
}
// The two grayscale modes and secondary video planes write both packets
// synchronously. Video luma sends the same error symbols to its group helper.
template <bool first, bool indexed = false, unsigned depth>
ValuePacket encode_values(Plane<depth>& plane, int w, int h, ValueModels<depth>& model, const Plane<depth>& ref,
                          const Bytes& tiles, int ceiling = (1 << depth) - 1) {
    ValuePacket packet;
    entropy::Encoder zero(packet.zeros), error(packet.errors);
    if (!indexed || ceiling) {
        model.history.assign(w, {});
        for (int y = 0; y < h; ++y)
            raster_row<first, indexed>(plane, w, model, ref, tiles, zero, error, y, ceiling);
    }
    zero.finish();
    error.finish();
    return packet;
}
template <unsigned depth>
ValuePacket encode_luma(Plane<depth>& native, int w, int h, ValueModels<depth>& model, const Plane<depth>& ref,
                        const Bytes& tiles, ErrorHelper<depth>& helper) {
    ValuePacket packet;
    entropy::Encoder zeros(packet.zeros), errors(packet.errors);
    model.history.assign(w, {});
    try {
        for (int row = 0; row < h;) {
            const int last = row + std::min(h - row, 8);
            auto& batch = helper.acquire(model, errors);
            batch.reserve(size_t(last - row) * w);
            for (int y = row; y < last; ++y)
                raster_row<true>(native, w, model, ref, tiles, zeros, batch, y, (1 << depth) - 1);
            if (!batch.empty()) helper.publish();
            row = last;
        }
    } catch (...) {
        helper.finish();
        throw;
    }
    helper.finish();
    zeros.finish();
    errors.finish();
    return packet;
}
template <bool first, bool indexed = false, unsigned depth>
void decode_values(Plane<depth>& plane, const ValuePacket& packet, int w, int h, ValueModels<depth>& model,
                   const Plane<depth>& ref, const Bytes& tiles, int ceiling = (1 << depth) - 1) {
    entropy::Decoder zero(packet.zeros), error(packet.errors);
    // One level implies all ranks are zero. Both terminations are mandatory.
    if (indexed && !ceiling)
        plane.assign(size_t(w) * h, 0);
    else {
        plane.resize(size_t(w) * h);
        model.history.assign(w, {});
        for (int y = 0; y < h; ++y)
            raster_row<first, indexed>(plane, w, model, ref, tiles, zero, error, y, ceiling);
    }
    zero.finish();
    error.finish();
}
} // namespace spatial50
