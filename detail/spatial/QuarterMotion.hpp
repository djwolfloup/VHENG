#pragma once
#include "Motion.hpp"
#include "Simd.hpp"
#include <bit>

namespace spatial70::quarter {
// Quarter-pixel displacements. Only the retained field is narrow.
struct Offset {
    int x, y;
};
using Field = std::vector<Vec>;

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

#if VHENG_X86_SIMD
    __attribute__((target("avx2"))) static inline __m256i blend8(__m256i a, __m256i b, __m256i phase) noexcept {
        return _mm256_add_epi32(_mm256_slli_epi32(a, 2), _mm256_mullo_epi32(_mm256_sub_epi32(b, a), phase));
    }
    __attribute__((target("avx2"))) static int avx2(const T* src, Plane* dst, int w, Phase p, int limit) noexcept {
        const auto rx = _mm256_set1_epi32(p.x), ry = _mm256_set1_epi32(p.y);
        __m256i top[2] = {blend8(simd::load8(src), simd::load8(src + 1), rx),
                          blend8(simd::load8(src + 8), simd::load8(src + 9), rx)};
        int cost = 0;
        for (int y = 0; y < 16; ++y) {
            auto sum = _mm256_setzero_si256();
            for (int k = 0; k < 2; ++k) {
                const int i = y * w + 8 * k;
                const auto bottom = blend8(simd::load8(src + i + w), simd::load8(src + i + w + 1), rx);
                const auto raw = blend8(top[k], bottom, ry);
                top[k] = bottom;
                const auto v = _mm256_srli_epi32(_mm256_add_epi32(raw, _mm256_set1_epi32(8)), 4);
                if constexpr (write) {
                    const auto words = _mm_packus_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
                    if constexpr (sizeof(T) == 1)
                        _mm_storel_epi64(reinterpret_cast<__m128i*>(dst + i), _mm_packus_epi16(words, words));
                    else _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), words);
                } else sum = _mm256_add_epi32(sum, _mm256_abs_epi32(_mm256_sub_epi32(simd::load8(dst + i), v)));
            }
            if constexpr (!write) {
                cost += simd::sum8(sum);
                if (cost >= limit) break;
            }
        }
        return cost;
    }

    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static inline __m512i blend16(__m512i a, __m512i b, __m512i phase) noexcept {
        return _mm512_add_epi32(_mm512_slli_epi32(a, 2), _mm512_mullo_epi32(_mm512_sub_epi32(b, a), phase));
    }
    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static int avx512(const T* src, Plane* dst, int w, Phase p, int limit) noexcept {
        const auto rx = _mm512_set1_epi32(p.x), ry = _mm512_set1_epi32(p.y);
        auto top = blend16(simd::load16(src), simd::load16(src + 1), rx);
        int cost = 0;
        for (int i = 0; i < 16 * w; i += w) {
            const auto bottom = blend16(simd::load16(src + i + w), simd::load16(src + i + w + 1), rx);
            const auto raw = blend16(top, bottom, ry);
            top = bottom;
            const auto v = _mm512_srli_epi32(_mm512_add_epi32(raw, _mm512_set1_epi32(8)), 4);
            if constexpr (write) {
                if constexpr (sizeof(T) == 1) _mm512_mask_cvtepi32_storeu_epi8(dst + i, 0xffff, v);
                else _mm512_mask_cvtepi32_storeu_epi16(dst + i, 0xffff, v);
            } else {
                cost += _mm512_reduce_add_epi32(_mm512_abs_epi32(_mm512_sub_epi32(simd::load16(dst + i), v)));
                if (cost >= limit) break;
            }
        }
        return cost;
    }
#endif

    static Kernel kernel() noexcept {
#if VHENG_X86_SIMD
        return simd::select(simd::path, portable, avx2, avx512);
#else
        return portable;
#endif
    }

#if VHENG_X86_SIMD
    // A full 16-pixel row fits in one register at 8 and 10 bits.
    __attribute__((target("avx2"))) static inline __m256i load_row(const T* src) noexcept {
        if constexpr (sizeof(T) == 1)
            return _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src)));
        else
            return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src));
    }
    __attribute__((target("avx2"))) static inline __m256i mix_row(__m256i a, __m256i b, __m256i phase) noexcept {
        return _mm256_add_epi16(_mm256_slli_epi16(a, 2), _mm256_mullo_epi16(_mm256_sub_epi16(b, a), phase));
    }
    __attribute__((target("avx2"))) static int narrow(const T* src, Plane* dst, int w, Phase p, int) noexcept {
        static_assert(write);
        const auto x = _mm256_set1_epi16(p.x), y = _mm256_set1_epi16(p.y);
        auto top = mix_row(load_row(src), load_row(src + 1), x);
        for (int i = 0; i < 16 * w; i += w) {
            const auto bottom = mix_row(load_row(src + i + w), load_row(src + i + w + 1), x);
            const auto sum = _mm256_add_epi16(mix_row(top, bottom, y), _mm256_set1_epi16(8));
            const auto v = _mm256_srli_epi16(sum, 4);
            top = bottom;
            if constexpr (sizeof(T) == 1) {
                const auto bytes = _mm_packus_epi16(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), bytes);
            } else {
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), v);
            }
        }
        return 0;
    }
#endif
#if VHENG_X86_SIMD
    // 10-bit maximum: 16376 before rounding shift, 16368 per column
    // across 16 rows. Widen the final sum before combining columns.
    template<int rows>
    __attribute__((target("avx2"))) static int score256(const T* src, Plane* dst, int w, Phase p, int limit) noexcept {
        static_assert(!write && rows>=1 && 16%rows==0);
        const auto x=_mm256_set1_epi16(p.x), y=_mm256_set1_epi16(p.y);
        auto top=mix_row(load_row(src),load_row(src+1),x);
        int cost=0;
        for(int i=0;i<16*w;){
            auto errors=_mm256_setzero_si256();
            for(int j=0;j<rows;++j,i+=w){
                auto b=src+i+w;
                const auto bottom=mix_row(load_row(b),load_row(b+1),x);
                const auto sum=_mm256_add_epi16(mix_row(top,bottom,y),_mm256_set1_epi16(8));
                top=bottom;
                const auto diff=_mm256_sub_epi16(load_row(dst+i),_mm256_srli_epi16(sum,4));
                errors=_mm256_add_epi16(errors,_mm256_abs_epi16(diff));
            }
            cost+=simd::sum8(_mm256_madd_epi16(errors,_mm256_set1_epi16(1)));
            if(cost>=limit)break;
        }
        return cost;
    }
    // One 512-bit register covers two successive rows of a 16-wide tile.
    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static inline __m512i two_rows(const T* src,int w) noexcept {
        return _mm512_inserti64x4(_mm512_castsi256_si512(load_row(src)),load_row(src+w),1);
    }
    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static inline __m512i mix_pair(__m512i a,__m512i b,__m512i phase) noexcept {
        return _mm512_add_epi16(_mm512_slli_epi16(a,2),_mm512_mullo_epi16(_mm512_sub_epi16(b,a),phase));
    }
    template<int rows>
    __attribute__((target("avx512f,avx512bw,avx512vl")))
    static int score512(const T* src,Plane* dst,int w,Phase p,int limit) noexcept {
        static_assert(!write && rows>=2 && rows%2==0 && 16%rows==0);
        const auto x=_mm512_set1_epi16(p.x),y=_mm512_set1_epi16(p.y);
        const auto first=mix_row(load_row(src),load_row(src+1),_mm256_set1_epi16(p.x));
        auto last=_mm512_inserti64x4(_mm512_setzero_si512(),first,1);
        int cost=0;
        for(int i=0;i<16*w;){
            auto errors=_mm512_setzero_si512();
            for(int j=0;j<rows;j+=2,i+=2*w){
                const auto* b=src+i+w;
                const auto bottom=mix_pair(two_rows(b,w),two_rows(b+1,w),x);
                const auto top=_mm512_maskz_alignr_epi32(0xffff,bottom,last,8);
                last=bottom;
                const auto sum=_mm512_add_epi16(mix_pair(top,bottom,y),_mm512_set1_epi16(8));
                const auto diff=_mm512_sub_epi16(two_rows(dst+i,w),_mm512_srli_epi16(sum,4));
                errors=_mm512_add_epi16(errors,_mm512_abs_epi16(diff));
            }
            cost+=_mm512_reduce_add_epi32(_mm512_madd_epi16(errors,_mm512_set1_epi16(1)));
            if(cost>=limit)break;
        }
        return cost;
    }

#endif
    template<unsigned depth> static Kernel candidate_kernel() noexcept {
        static_assert(depth == 8 || depth == 10 || depth == 16);
        static_assert(sizeof(T) == (depth == 8 ? 1 : 2));
#if VHENG_X86_SIMD
        // Video can also carry unrestricted words. Only bounded colour samples
        // fit both the rounded interpolation and a whole column of signed differences.
        if constexpr(depth == 8 || depth == 10){
            static_assert(16 * ((1 << depth) - 1) + 8 <= INT16_MAX);
            if(simd::path==simd::Path::avx512)return score512<16>;
            if(simd::has_avx2())return score256<16>;
        }
#endif
        return kernel();
    }

    template <unsigned depth> static Kernel publication_kernel() noexcept {
#if VHENG_X86_SIMD
        if constexpr (depth == 8 || depth == 10) {
            static_assert(16 * ((1 << depth) - 1) + 8 <= INT16_MAX);
            return simd::has_avx2() ? narrow : portable;
        }
#endif
        return kernel();
    }

    static int tile(Kernel full, Shape s, const T* src, Plane* dst, int x, int y, Offset offset, int limit) noexcept {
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

template <unsigned depth, class Policy, class T>
Field search(Shape s, const Bytes& map, const OverwriteBuffer<T>& previous, const OverwriteBuffer<T>& current, Policy seed,
             MotionRows& pool, T* image=nullptr) {
    using Score = Interpolate<T, false>;
    const auto full = Score::template candidate_kernel<depth>();
    Field field(s.tile_count());
    const auto write=Interpolate<T,true>::template publication_kernel<depth>();

#if VHENG_SENSORS
    std::atomic<ULONG64> cycles{};
#endif
    pool.run(s.rows, 1, [&](int first, int end) noexcept {

#if VHENG_SENSORS
        ULONG64 t;QueryThreadCycleTime(GetCurrentThread(),&t);
#endif
        for (int i = first * s.cols; i < end * s.cols; ++i) {
            if (!image && !tile_bit(map, i)) continue;
            const int x = i % s.cols * 16, y = i / s.cols * 16;
            auto best = seed.center(x + std::min(16, s.w - x) / 2, y + std::min(16, s.h - y) / 2);
            int score = Score::tile(full, s, previous.data(), current.data(), x, y, best, INT_MAX);
            for (int step = Policy::first_step; step && score; step /= 2) {
                const auto origin = best;
                // Keep raster order around the fixed origin. Equal scores retain the first match.
                static constexpr Offset directions[] = {
                    {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
                for (auto [dx, dy] : directions) {
                    const Offset candidate{origin.x + dx * step, origin.y + dy * step};
                    const int cost = Score::tile(full, s, previous.data(), current.data(), x, y, candidate, score);
                    if (cost >= score) continue;
                    best = candidate;
                    score = cost;
                    if (!score) break;
                }
            }
            field[i] = {int8_t(best.x), int8_t(best.y)};
            if(image) Interpolate<T,true>::tile(write,s,previous.data(),image,x,y,best,0);
        }

#if VHENG_SENSORS
        ULONG64 last;QueryThreadCycleTime(GetCurrentThread(),&last);cycles.fetch_add(last-t,std::memory_order_relaxed);
#endif
    });

#if VHENG_SENSORS
    if constexpr(depth==10)std::fprintf(stderr,"[frac131] %llu\n",cycles.load());
#endif
    return field;
}

// Borrow the unshifted plane until the first displacement. Spatial tiles and
// zero vectors must still supply unshifted neighbours at temporal boundaries.
template <class T>
inline void warp_tile(typename Interpolate<T, true>::Kernel full, Shape s, int col, int row, Vec v,
                      const OverwriteBuffer<T>& previous, OverwriteBuffer<T>& warped) {
    if (!v.x && !v.y) return;
    if (warped.empty()) warped = previous;
    Interpolate<T, true>::tile(full, s, previous.data(), warped.data(), col * 16, row * 16, {v.x, v.y}, 0);
}

inline Offset predict(int i, int col, int cols, std::span<const uint8_t> map, const Vec* row, const Vec* above) {
    Vec a[3]{};
    int n = 0;
    if (col && tile_bit(map, i - 1)) a[n++] = row[col - 1];
    if (i >= cols) {
        if (tile_bit(map, i - cols)) a[n++] = above[col];
        if (col + 1 < cols && tile_bit(map, i - cols + 1))
            a[n++] = above[col + 1];
        else if (col && tile_bit(map, i - cols - 1))
            a[n++] = above[col - 1];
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
    template<class Coder,class Visit>
    static void write_vectors(const Field& field, const Bytes& map, Shape s, Coder& out, Visit visit){
        Packet model{};
        for (int i = 0; i < s.tile_count(); ++i)
            if (tile_bit(map, i)) {
                const int col = i % s.cols;
                const auto* row = field.data() + (i - col);
                const auto p = predict(i, col, s.cols, map, row, i >= s.cols ? row - s.cols : nullptr);
                model.x.code(field[i].x - p.x, out);
                model.y.code(field[i].y - p.y, out);
                visit(i,col);
            }
    }
    static Bytes serialize(const Field& field,const Bytes& map,Shape s){
        Bytes bytes;
        entropy::Encoder out(bytes);
        write_vectors(field,map,s,out,[](int,int){});
        out.finish();
        return bytes;
    }
    Axis<Policy::limit_x> x;
    Axis<Policy::limit_y> y;
    // Five bytes of termination plus at most two byte shifts per decision.
    static constexpr size_t max_per_tile = 2 * (decltype(x)::max_bits + decltype(y)::max_bits);
    template <unsigned depth, class T>
    static Bytes encode(Policy seed, MotionRows& pool, const Bytes& map, Shape s,
                        const OverwriteBuffer<T>& previous, const OverwriteBuffer<T>& current, OverwriteBuffer<T>& warped) {
        auto field = search<depth>(s, map, previous, current, seed, pool);
        Bytes bytes;
        entropy::Encoder out(bytes);
        const auto full=Interpolate<T,true>::template publication_kernel<depth>();
        warped.clear();
        write_vectors(field,map,s,out,[&](int i,int col){
            warp_tile(full,s,col,i/s.cols,field[i],previous,warped);
        });
        out.finish();
        return bytes;
    }
    template <class T>
    static void decode(Shape s, std::span<const uint8_t> map, std::span<const uint8_t> bytes,
                       const OverwriteBuffer<T>& previous,
                       OverwriteBuffer<T>& warped, Field& history, typename Interpolate<T, true>::Kernel full) {
        entropy::Decoder in(bytes);
        Packet model{};
        warped.clear();
        // A selected neighbour is always written before use. Keep the upper
        // row intact for the upper-left fallback, even across spatial gaps.
        history.resize(2 * s.cols);
        Vec* row = history.data();
        Vec* above = row + s.cols;
        int i = 0;
        for (int y = 0; y < s.rows; ++y) {
            for (int col = 0; col < s.cols; ++col, ++i) {
                if (!tile_bit(map, i)) continue;
                const auto p = predict(i, col, s.cols, map, row, above);
                const int dx = p.x + model.x.code(0, in);
                const int dy = p.y + model.y.code(0, in);
                if (std::abs(dx) > Policy::limit_x || std::abs(dy) > Policy::limit_y)
                    throw std::runtime_error("Invalid tile displacement");
                row[col] = {int8_t(dx), int8_t(dy)};
                warp_tile(full, s, col, y, row[col], previous, warped);
            }
            std::swap(row, above);
        }
        in.finish();
    }
};
} // namespace spatial70::quarter
