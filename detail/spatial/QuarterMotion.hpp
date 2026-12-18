#pragma once
#include "Motion.hpp"
#include <bit>

namespace spatial50::quarter {
// Quarter-pixel displacements. Only the retained field is narrow.
struct Offset {
    int x, y;
};
using Field = std::vector<Vec>;

struct Tiles {
    int w, h, cols, rows;
    Tiles(int width, int height) : w(width), h(height), cols((w + 15) / 16), rows((h + 15) / 16) {}
    int count() const { return cols * rows; }
};

// The video grid is a search seed. No grid nodes reach the decoder.
struct Video {
    const Grid& grid;
    static constexpr int first_step = 4;
    static constexpr int limit_x = 4 * outer_x + 7, limit_y = 4 * outer_y + 7;
    Offset center(int x, int y) const noexcept {
        const int i = x / pitch, j = y / pitch, u = x % pitch, v = y % pitch;
        auto at = [&](int a, int b) {
            return grid.v[std::min(b, grid.ny - 1) * grid.nx + std::min(a, grid.nx - 1)];
        };
        const Vec a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), d = at(i + 1, j + 1);
        auto axis = [&](int tl, int tr, int bl, int br) {
            constexpr int scale = pitch * pitch / 4;
            const int sum = ((pitch - u) * tl + u * tr) * (pitch - v) + ((pitch - u) * bl + u * br) * v;
            return (sum + scale / 2) >> std::countr_zero(unsigned(scale));
        };
        return {axis(a.x, b.x, c.x, d.x), axis(a.y, b.y, c.y, d.y)};
    }
};
struct Scan {
    static constexpr int first_step = 1, limit_x = 1, limit_y = 1;
    Offset center(int, int) const noexcept { return {0, 0}; }
};
static_assert(std::has_single_bit(unsigned(pitch)) && pitch >= 2);
static_assert(Video::limit_x <= INT8_MAX && Video::limit_y <= INT8_MAX);

// The integer part locates a 17x17 source footprint for a full tile.
// Keep both interpolation passes unrounded until the final division.
struct Phase {
    int x, y;
};
struct Weights {
    int tl, tr, bl, br;
    explicit Weights(Phase p) noexcept : tl((4 - p.x) * (4 - p.y)), tr(p.x * (4 - p.y)),
                                         bl((4 - p.x) * p.y), br(p.x * p.y) {}
    template <class T> T value(T a, T b, T c, T d) const noexcept {
        // Even after rounding the byte path needs only 12 bits (16 * 255 + 8).
        using Sum = std::conditional_t<sizeof(T) == 1, uint16_t, uint32_t>;
        return T(Sum(tl * a + tr * b + bl * c + br * d + 8) >> 4);
    }
};

template <class T, bool write> struct Interpolate {
    using Plane = std::conditional_t<write, T, const T>;
    using Kernel = int (*)(const T*, Plane*, int, Phase, int) noexcept;

    static int portable(const T* src, Plane* dst, int w, Phase p, int limit) noexcept {
        const Weights weights(p);
        int cost = 0;
        for (int y = 0; y < 16; ++y) {
            const T* row = src + y * w;
            Plane* target = dst + y * w;
            for (int i = 0; i < 16; ++i) {
                const T v = weights.value(row[i], row[i + 1], row[i + w], row[i + w + 1]);
                if constexpr (write) target[i] = v;
                else cost += std::abs(int(target[i]) - int(v));
            }
            if constexpr (!write) if (cost >= limit) break;
        }
        return cost;
    }

#if defined(__GNUC__) && defined(__x86_64__)
    __attribute__((target("avx2"))) static inline __m256i load8(const T* s) noexcept {
        if constexpr (sizeof(T) == 1) return _mm256_cvtepu8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(s)));
        else return _mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(s)));
    }
    __attribute__((target("avx2"))) static inline __m256i blend8(__m256i a, __m256i b, __m256i phase) noexcept {
        return _mm256_add_epi32(_mm256_slli_epi32(a, 2), _mm256_mullo_epi32(_mm256_sub_epi32(b, a), phase));
    }
    __attribute__((target("avx2"))) static int avx2(const T* src, Plane* dst, int w, Phase p, int limit) noexcept {
        const auto rx = _mm256_set1_epi32(p.x), ry = _mm256_set1_epi32(p.y);
        __m256i top[2] = {blend8(load8(src), load8(src + 1), rx),
                          blend8(load8(src + 8), load8(src + 9), rx)};
        int cost = 0;
        for (int y = 0; y < 16; ++y) {
            auto sum = _mm256_setzero_si256();
            for (int k = 0; k < 2; ++k) {
                const int i = y * w + 8 * k;
                const auto bottom = blend8(load8(src + i + w), load8(src + i + w + 1), rx);
                const auto raw = blend8(top[k], bottom, ry);
                top[k] = bottom;
                const auto v = _mm256_srli_epi32(_mm256_add_epi32(raw, _mm256_set1_epi32(8)), 4);
                if constexpr (write) {
                    const auto words = _mm_packus_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
                    if constexpr (sizeof(T) == 1)
                        _mm_storel_epi64(reinterpret_cast<__m128i*>(dst + i), _mm_packus_epi16(words, words));
                    else _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), words);
                } else sum = _mm256_add_epi32(sum, _mm256_abs_epi32(_mm256_sub_epi32(load8(dst + i), v)));
            }
            if constexpr (!write) {
                auto r = _mm_add_epi32(_mm256_castsi256_si128(sum), _mm256_extracti128_si256(sum, 1));
                r = _mm_add_epi32(r, _mm_srli_si128(r, 8));
                cost += _mm_cvtsi128_si32(_mm_add_epi32(r, _mm_srli_si128(r, 4)));
                if (cost >= limit) break;
            }
        }
        return cost;
    }

    __attribute__((target("avx512f,avx512bw,avx512vl"))) static inline __m512i load16(const T* s) noexcept {
        if constexpr (sizeof(T) == 1) return _mm512_cvtepu8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(s)));
        else return _mm512_cvtepu16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(s)));
    }
    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static inline __m512i blend16(__m512i a, __m512i b, __m512i phase) noexcept {
        return _mm512_add_epi32(_mm512_slli_epi32(a, 2), _mm512_mullo_epi32(_mm512_sub_epi32(b, a), phase));
    }
    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static int avx512(const T* src, Plane* dst, int w, Phase p, int limit) noexcept {
        const auto rx = _mm512_set1_epi32(p.x), ry = _mm512_set1_epi32(p.y);
        auto top = blend16(load16(src), load16(src + 1), rx);
        int cost = 0;
        for (int i = 0; i < 16 * w; i += w) {
            const auto bottom = blend16(load16(src + i + w), load16(src + i + w + 1), rx);
            const auto raw = blend16(top, bottom, ry);
            top = bottom;
            const auto v = _mm512_srli_epi32(_mm512_add_epi32(raw, _mm512_set1_epi32(8)), 4);
            if constexpr (write) {
                if constexpr (sizeof(T) == 1) _mm512_mask_cvtepi32_storeu_epi8(dst + i, 0xffff, v);
                else _mm512_mask_cvtepi32_storeu_epi16(dst + i, 0xffff, v);
            } else {
                cost += _mm512_reduce_add_epi32(_mm512_abs_epi32(_mm512_sub_epi32(load16(dst + i), v)));
                if (cost >= limit) break;
            }
        }
        return cost;
    }
#endif

    static Kernel kernel() noexcept {
#if defined(__GNUC__) && defined(__x86_64__)
        if (simd::path == simd::Path::avx512) return avx512;
        if (simd::path == simd::Path::avx2) return avx2;
#endif
        return portable;
    }

    static int tile(Kernel full, Tiles s, const T* src, Plane* dst, int x, int y, Offset offset, int limit) noexcept {
        const int u = x + (offset.x >> 2), v = y + (offset.y >> 2);
        const Phase p{offset.x & 3, offset.y & 3};
        if (u >= 0 && v >= 0 && u + 16 < s.w && v + 16 < s.h && x + 16 <= s.w && y + 16 <= s.h)
            return full(src + v * s.w + u, dst + y * s.w + x, s.w, p, limit);

        // Replicating each tap at an edge also handles one-pixel dimensions.
        const Weights weights(p);
        int cost = 0;
        for (int j = 0; j < std::min(16, s.h - y); ++j) {
            const auto* a = src + std::clamp(v + j, 0, s.h - 1) * s.w;
            const auto* b = src + std::clamp(v + j + 1, 0, s.h - 1) * s.w;
            for (int i = 0; i < std::min(16, s.w - x); ++i) {
                const int l = std::clamp(u + i, 0, s.w - 1), r = std::clamp(u + i + 1, 0, s.w - 1);
                const int value = weights.value(a[l], a[r], b[l], b[r]);
                const int pos = (y + j) * s.w + x + i;
                if constexpr (write) dst[pos] = T(value);
                else cost += std::abs(int(dst[pos]) - value);
            }
            if constexpr (!write) if (cost >= limit) break;
        }
        return cost;
    }
};

template <class Policy, class T>
Field search(Tiles s, const Bytes& map, const std::vector<T>& previous, const std::vector<T>& current, Policy seed,
             MotionRows& pool) {
    using Score = Interpolate<T, false>;
    const auto full = Score::kernel();
    Field field(s.count());
    pool.run(s.rows, 1, [&](int first, int end) noexcept {
        for (int i = first * s.cols; i < end * s.cols; ++i) {
            if (!tile_bit(map, i)) continue;
            const int x = i % s.cols * 16, y = i / s.cols * 16;
            auto best = seed.center(x + std::min(16, s.w - x) / 2, y + std::min(16, s.h - y) / 2);
            int score = Score::tile(full, s, previous.data(), current.data(), x, y, best, INT_MAX);
            for (int step = Policy::first_step; step && score; step /= 2) {
                const auto origin = best;
                for (int dy = -step; dy <= step; dy += step)
                    for (int dx = -step; dx <= step; dx += step) {
                        if (!dx && !dy) continue;
                        const Offset candidate{origin.x + dx, origin.y + dy};
                        const int cost = Score::tile(full, s, previous.data(), current.data(), x, y, candidate, score);
                        if (cost < score) {
                            best = candidate;
                            score = cost;
                        }
                    }
            }
            field[i] = {int8_t(best.x), int8_t(best.y)};
        }
    });
    return field;
}

// Zero vectors and spatial tiles keep the unshifted reference. Temporal
// boundary pixels can read those neighbours for their causal correction.
template <class T>
void translate(Tiles s, const Field& field, const std::vector<T>& previous, std::vector<T>& warped) {
    // An empty result borrows the previous plane. Materialize a separate
    // reference only if a tile needs interpolation.
    using Write = Interpolate<T, true>;
    const auto full = Write::kernel();
    warped.clear();
    for (int i = 0; i < s.count(); ++i) {
        const Offset p{field[i].x, field[i].y};
        if (!p.x && !p.y) continue;
        if (warped.empty()) warped = previous;
        const int x = i % s.cols * 16, y = i / s.cols * 16;
        Write::tile(full, s, previous.data(), warped.data(), x, y, p, 0);
    }
}

inline Offset predict(int i, int cols, const Bytes& map, const Field& field) {
    Vec a[3]{};
    int n = 0;
    if (i % cols && tile_bit(map, i - 1)) a[n++] = field[i - 1];
    if (i >= cols) {
        if (tile_bit(map, i - cols)) a[n++] = field[i - cols];
        if (i % cols < cols - 1 && tile_bit(map, i - cols + 1))
            a[n++] = field[i - cols + 1];
        else if (i % cols && tile_bit(map, i - cols - 1))
            a[n++] = field[i - cols - 1];
    }
    auto axis = [n](int l, int t, int r) {
        if (n == 3) return std::clamp(r, std::min(l, t), std::max(l, t));
        return n == 2 ? (l + t) / 2 : l;
    };
    return {axis(a[0].x, a[1].x, a[2].x), axis(a[0].y, a[1].y, a[2].y)};
}

// Predictors stay inside the axis bounds. A correction spans at most twice
// the limit. The leading level and suffix encode abs(delta)+1, then the sign.
template <int limit> struct Axis {
    static constexpr unsigned levels = std::bit_width(unsigned(2 * limit + 1));
    static constexpr unsigned max_bits = 2 * levels;
    Probability lead[levels], suffix[levels - 1], sign;
    template <class Coder> int code(int value, Coder& coder) {
        const unsigned mag = std::abs(value) + 1;
        unsigned level = 0;
        while (coder.code(lead[level], mag >= (2u << level))) {
            if (++level >= levels) throw std::runtime_error("Invalid motion delta");
        }
        int r = 1 << level;
        for (unsigned j = level; j--;)
            if (coder.code(suffix[j], (mag >> j) & 1u)) r += 1 << j;
        --r;
        return r && coder.code(sign, value < 0) ? -r : r;
    }
};
template <class Policy> struct Packet {
    Axis<Policy::limit_x> x;
    Axis<Policy::limit_y> y;
    // Five bytes of termination plus at most two byte shifts per decision.
    static constexpr size_t max_per_tile = 2 * (decltype(x)::max_bits + decltype(y)::max_bits);
    template <class T>
    static Bytes encode(Policy seed, MotionRows& pool, const Bytes& map, int w, int h,
                        const std::vector<T>& previous, const std::vector<T>& current, std::vector<T>& warped) {
        const Tiles s(w, h);
        auto field = search(s, map, previous, current, seed, pool);
        Bytes bytes;
        entropy::Encoder out(bytes);
        Packet model{};
        for (int i = 0; i < s.count(); ++i)
            if (tile_bit(map, i)) {
                const auto p = predict(i, s.cols, map, field);
                model.x.code(field[i].x - p.x, out);
                model.y.code(field[i].y - p.y, out);
            }
        out.finish();
        translate(s, field, previous, warped);
        return bytes;
    }
    template <class T>
    static void decode(Tiles s, const Bytes& map, const Bytes& bytes, const std::vector<T>& previous,
                       std::vector<T>& warped) {
        entropy::Decoder in(bytes);
        Packet model{};
        Field field(s.count());
        for (int i = 0; i < s.count(); ++i)
            if (tile_bit(map, i)) {
                const auto p = predict(i, s.cols, map, field);
                const int dx = p.x + model.x.code(0, in);
                const int dy = p.y + model.y.code(0, in);
                if (std::abs(dx) > Policy::limit_x || std::abs(dy) > Policy::limit_y)
                    throw std::runtime_error("Invalid tile displacement");
                field[i] = {int8_t(dx), int8_t(dy)};
            }
        in.finish();
        translate(s, field, previous, warped);
    }
};
} // namespace spatial50::quarter
