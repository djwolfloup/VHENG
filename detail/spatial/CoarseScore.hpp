#pragma once
#include "TileMap.hpp"
#include "Simd.hpp"

namespace spatial50 {
struct ScoredTiles {
    Bytes map;
    int64_t gain = 0;
    std::vector<unsigned> close{};
};

namespace coarse {
template <unsigned depth> const auto& prices() {
    static const auto cost = [] {
        std::array<int, 1u << depth> table{};
        for (unsigned i = 0; i < table.size(); ++i) table[i] = int(std::lround(256 * std::log2(1 + 2 * i)));
        return table;
    }();
    return cost;
}

// A row contributes at most 16 * 4352 even for full-width words. All predictions,
// signed differences and reductions fit in int. A tie must still visit the next row.
template <unsigned depth> struct Tile {
    using Sample = Pixel<depth>;
    static constexpr int maximum = (1 << depth) - 1;
    const Sample* native;
    const Sample* ref;
    const int* cost;
    int stride, rows;

    // The portable interior has a fixed width and no per-pixel boundary tests.
    // The first tile row/column and partial widths use the ordinary causal edges.
    template <bool temporal, bool interior>
    int scalar(int limit, int x0 = 0, int y0 = 0, int cols = 16) const {
        auto get = [&](int i) {
            return int(native[i]) - (temporal ? int(ref[i]) : 0);
        };
        int sum = 0;
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < (interior ? 16 : cols); ++x) {
                const int i = y * stride + x;
                int pred;
                if constexpr (interior) {
                    pred = median(get(i - 1), get(i - stride), get(i - stride - 1));
                } else {
                    const int u = x0 + x, v = y0 + y;
                    pred = predict(u, v, u ? get(i - 1) : 0, v ? get(i - stride) : 0,
                                   u && v ? get(i - stride - 1) : 0);
                }
                if constexpr (temporal) pred = std::clamp(int(ref[i]) + pred, 0, maximum);
                sum += cost[std::abs(int(native[i]) - pred)];
            }
            if (temporal && sum > limit) break;
        }
        return sum;
    }

    template <bool temporal> static int portable(const Tile& t, int limit) {
        return t.scalar<temporal, true>(limit);
    }

#if defined(__GNUC__) && defined(__x86_64__)
    __attribute__((target("avx2"))) static inline __m256i load8(const Sample* p) {
        if constexpr (depth == 8) return _mm256_cvtepu8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)));
        else return _mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)));
    }
    template <bool temporal> __attribute__((target("avx2"))) inline __m256i neighbour8(int i) const {
        const auto a = load8(native + i);
        if constexpr (temporal) return _mm256_sub_epi32(a, load8(ref + i));
        return a;
    }
    template <bool temporal> __attribute__((target("avx2"))) static int avx2(const Tile& t, int limit) {
        int sum = 0;
        for (int y = 0; y < t.rows; ++y) {
            auto row = _mm256_setzero_si256();
            for (int x = 0; x < 16; x += 8) {
                const int i = y * t.stride + x;
                const auto l = t.neighbour8<temporal>(i - 1);
                const auto a = t.neighbour8<temporal>(i - t.stride);
                const auto d = t.neighbour8<temporal>(i - t.stride - 1);
                auto p = _mm256_sub_epi32(_mm256_add_epi32(l, a), d);
                p = _mm256_max_epi32(_mm256_min_epi32(l, a), _mm256_min_epi32(_mm256_max_epi32(l, a), p));
                if constexpr (temporal) {
                    p = _mm256_add_epi32(load8(t.ref + i), p);
                    p = _mm256_min_epi32(_mm256_set1_epi32(maximum), _mm256_max_epi32(_mm256_setzero_si256(), p));
                }
                const auto e = _mm256_abs_epi32(_mm256_sub_epi32(load8(t.native + i), p));
                row = _mm256_add_epi32(row, _mm256_i32gather_epi32(t.cost, e, 4));
            }
            auto r = _mm_add_epi32(_mm256_castsi256_si128(row), _mm256_extracti128_si256(row, 1));
            r = _mm_add_epi32(r, _mm_srli_si128(r, 8));
            sum += _mm_cvtsi128_si32(_mm_add_epi32(r, _mm_srli_si128(r, 4)));
            if (temporal && sum > limit) break;
        }
        return sum;
    }

    __attribute__((target("avx512f,avx512bw,avx512vl"))) static inline __m512i load16(const Sample* p) {
        if constexpr (depth == 8) return _mm512_cvtepu8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)));
        else return _mm512_cvtepu16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)));
    }
    template <bool temporal> __attribute__((target("avx512f,avx512bw,avx512vl")))
    inline __m512i neighbour16(int i) const {
        const auto a = load16(native + i);
        if constexpr (temporal) return _mm512_sub_epi32(a, load16(ref + i));
        return a;
    }
    template <bool temporal> __attribute__((target("avx512f,avx512bw,avx512vl")))
    static int avx512(const Tile& t, int limit) {
        int sum = 0;
        for (int y = 0; y < t.rows; ++y) {
            const int i = y * t.stride;
            const auto l = t.neighbour16<temporal>(i - 1);
            const auto a = t.neighbour16<temporal>(i - t.stride);
            const auto d = t.neighbour16<temporal>(i - t.stride - 1);
            auto p = _mm512_sub_epi32(_mm512_add_epi32(l, a), d);
            p = _mm512_max_epi32(_mm512_min_epi32(l, a), _mm512_min_epi32(_mm512_max_epi32(l, a), p));
            if constexpr (temporal) {
                p = _mm512_add_epi32(load16(t.ref + i), p);
                p = _mm512_min_epi32(_mm512_set1_epi32(maximum), _mm512_max_epi32(_mm512_setzero_si512(), p));
            }
            const auto e = _mm512_abs_epi32(_mm512_sub_epi32(load16(t.native + i), p));
            sum += _mm512_reduce_add_epi32(_mm512_i32gather_epi32(e, t.cost, 4));
            if (temporal && sum > limit) break;
        }
        return sum;
    }
#endif

    using Kernel = int (*)(const Tile&, int);
    struct Kernels {
        Kernel spatial, temporal;
    };
    static constexpr Kernels kernels(simd::Path use) {
#if defined(__GNUC__) && defined(__x86_64__)
        if (use == simd::Path::avx512) return {avx512<false>, avx512<true>};
        if (use == simd::Path::avx2) return {avx2<false>, avx2<true>};
#else
        (void)use;
#endif
        return {portable<false>, portable<true>};
    }
};

template <unsigned depth> auto selected() {
    static const auto kernels = Tile<depth>::kernels(simd::path);
    return kernels;
}
} // namespace coarse

// Luma reuses the spatial sum for both reference candidates. Secondary planes
// have one candidate and calculate their spatial sum during that same visit.
template <unsigned depth> std::vector<int> spatial_costs(const Plane<depth>& n, int w, int h) {
    const auto* cost = coarse::prices<depth>().data();
    const auto spatial = coarse::selected<depth>().spatial;
    std::vector<int> sums;
    sums.reserve(size_t((w + 15) / 16) * ((h + 15) / 16));
    for (int y = 0; y < h; y += 16)
        for (int x = 0; x < w; x += 16) {
            const int cols = std::min(16, w - x);
            const coarse::Tile<depth> tile{n.data() + y * w + x, nullptr, cost, w, std::min(16, h - y)};
            sums.push_back(x && y && cols == 16 ? spatial(tile, 0)
                                                : tile.template scalar<false, false>(0, x, y, cols));
        }
    return sums;
}

template <unsigned depth, bool first = true>
ScoredTiles score_tiles(const Plane<depth>& native, const Plane<depth>& ref, int w, int h,
                        std::span<const int> spatial = {}) {
    const auto* cost = coarse::prices<depth>().data();
    const auto kernels = coarse::selected<depth>();
    ScoredTiles result{Bytes(map_size(w, h))};
    unsigned id = 0;
    for (int y = 0; y < h; y += 16)
        for (int x = 0; x < w; x += 16, ++id) {
            const int cols = std::min(16, w - x), rows = std::min(16, h - y);
            const int pixels = cols * rows, pos = y * w + x;
            const coarse::Tile<depth> tile{native.data() + pos, ref.data() + pos, cost, w, rows};
            const bool interior = x && y && cols == 16;
            // A secondary tile needs a strict win. Only luma collects close ties.
            const int minimum = first ? 16 * pixels : 32 * pixels + 1;
            int gain;
            if constexpr (first) gain = spatial[id];
            else gain = interior ? kernels.spatial(tile, 0) : tile.template scalar<false, false>(0, x, y, cols);
            if (gain < minimum) continue;
            const int limit = gain - minimum;
            gain -= interior ? kernels.temporal(tile, limit) : tile.template scalar<true, false>(limit, x, y, cols);
            if constexpr (first)
                if (gain >= minimum && gain <= 64 * pixels) result.close.push_back(id);
            if (gain > 32 * pixels) {
                result.map[id / 8] |= 1u << (id % 8);
                result.gain += gain;
            }
        }
    return result;
}
} // namespace spatial50
