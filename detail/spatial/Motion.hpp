#pragma once
#include "TileMap.hpp"
#include "MotionRows.hpp"
#include "Simd.hpp"
#include <climits>
#include <cstdint>
#include <zlib.h>
namespace spatial70 {
constexpr int pitch = 32, radius = 8;
struct Vec {
    std::int8_t x, y;
};
constexpr int outer_x = 12, outer_y = 10;
static_assert(sizeof(Vec) == 2 && outer_x <= INT8_MAX && outer_y <= INT8_MAX);

// Retain the calibrated size estimate used by the frame and tile selectors.
// Only the length is used. The grid stays on the encoder side.
constexpr unsigned edge_code(int x, int y) {
    if (x == -12) return 475 + y + 8;
    if (x == 12) return 492 + y + 8;
    if (x == -11) return 441 + y + 8;
    if (x == 11) return 458 + y + 8;
    if (y == -10) return 361 + x + 10;
    if (y == 10) return 382 + x + 10;
    if (x == -10) return 403 + y + 9;
    if (x == 10) return 422 + y + 9;
    if (y == -9) return 289 + x + 9;
    if (y == 9) return 308 + x + 9;
    if (x == -9) return 327 + y + 8;
    if (x == 9) return 344 + y + 8;
    return (y + 8) * 17 + x + 8;
}
inline size_t grid_estimate(int w, int h, std::span<const Vec> nodes = {}) {
    const size_t count = nodes.empty() ? size_t((w + pitch - 1) / pitch) * ((h + pitch - 1) / pitch) : nodes.size();
    Bytes raw((9 * count + 7) / 8);
    for (size_t i = 0; i < count; ++i) {
        const Vec v = nodes.empty() ? Vec{} : nodes[i];
        const unsigned bits = edge_code(v.x, v.y) << ((9 * i) % 8);
        raw[9 * i / 8] |= uint8_t(bits);
        raw[9 * i / 8 + 1] = uint8_t(bits >> 8);
    }
    uLongf n = compressBound(raw.size());
    OverwriteBuffer<uint8_t> packed(n);
    if (compress2(packed.data(), &n, raw.data(), raw.size(), 1) != Z_OK)
        throw std::runtime_error("Cannot estimate motion cost");
    return 1 + std::min<size_t>(n, raw.size());
}
namespace integer_motion {
constexpr int half = pitch / 2, step = 4;
static_assert(pitch == 32 && (pitch / step) * (pitch / step) * 65535 * 32 + outer_x + outer_y <= INT_MAX);

// The cutoff excludes this candidate's displacement penalty. A row that
// reaches it cannot win a strict comparison, even with zero remaining error.
template <class Cost> inline Vec select(Cost cost) noexcept {
    int best = INT_MAX, best_dx = 0, best_dy = 0;
    auto visit = [&](int dx, int dy) {
        const int penalty = std::abs(dx) + std::abs(dy);
        const int score = cost(dx, dy, best - penalty) + penalty;
        if (score < best) {
            best = score;
            best_dx = dx;
            best_dy = dy;
        }
    };
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) visit(dx, dy);
    // Only the winning point on the current edge can extend the
    // search. Keep the usual cost, strict tie order and row early exit.
    for (int r = radius + 1; r <= outer_x; ++r) {
        const int x = best_dx, y = best_dy;
        if (std::max(std::abs(x), std::abs(y)) != r - 1) break;
        const bool ex = std::abs(x) == r - 1, ey = r <= outer_y && std::abs(y) == r - 1;
        if (!ex && !ey) break;
        const int next_x = x > 0 ? r : -r, next_y = y > 0 ? r : -r;
        const int span = r <= outer_y ? r - 1 : radius;
        auto extend = [&](int d) {
            if (ey && std::abs(x + d) <= span) visit(x + d, next_y);
            if (ex && std::abs(y + d) <= span) visit(next_x, y + d);
        };
        extend(0);
        if (ex && ey) visit(next_x, next_y);
        for (int d = 1; d <= 4; ++d) {
            extend(-d);
            extend(d);
        }
    }
    return {int8_t(best_dx), int8_t(best_dy)};
}

// Only the edges need coordinate clamping. An incomplete window starts
// at its first valid target position, just as it did before specialization.
template <class T>
inline Vec border(const T* previous, const T* current, int w, int h, int left, int top) noexcept {
    const int x0 = std::max(0, left), x1 = std::min(left + pitch, w);
    const int y0 = std::max(0, top), y1 = std::min(top + pitch, h);
    return select([&](int dx, int dy, int cutoff) {
        int sad = 0;
        for (int y = y0; y < y1; y += step) {
            const T* ref = previous + std::clamp(y + dy, 0, h - 1) * w;
            const T* row = current + y * w;
            for (int x = x0; x < x1; x += step)
                sad += std::abs(int(row[x]) - int(ref[std::clamp(x + dx, 0, w - 1)]));
            if (sad * 32 >= cutoff) break;
        }
        return sad * 32;
    });
}

template <class T> struct Interior {
    static int portable(const T* ref, const T* cur, int w, int cutoff) noexcept {
        int sad = 0;
        for (int y = 0; y < pitch; y += step) {
            const int row = y * w;
            for (int x = 0; x < pitch; x += step)
                sad += std::abs(int(cur[row + x]) - int(ref[row + x]));
            if (sad * 32 >= cutoff) break;
        }
        return sad * 32;
    }

#if VHENG_X86_SIMD
    __attribute__((target("avx2"))) static inline __m256i sparse(const T* p) noexcept {
        const auto row = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
        if constexpr (sizeof(T) == 1) return _mm256_and_si256(row, _mm256_set1_epi32(255));
        else return _mm256_and_si256(row, _mm256_set1_epi64x(65535));
    }

    __attribute__((target("avx2"))) static int avx2(const T* ref, const T* cur, int w, int) noexcept {
        auto total = _mm256_setzero_si256();
        for (int y = 0; y < pitch; y += step) {
            const int row = y * w;
            __m256i sums;
            if constexpr (sizeof(T) == 1) {
                sums = _mm256_sad_epu8(sparse(cur + row), sparse(ref + row));
            } else {
                // Masking every fourth word also zero-extends it before the
                // signed difference. The full range 0..65535 is valid.
                const auto a = _mm256_sub_epi32(sparse(cur + row), sparse(ref + row));
                const auto b = _mm256_sub_epi32(sparse(cur + row + 16), sparse(ref + row + 16));
                sums = _mm256_add_epi32(_mm256_abs_epi32(a), _mm256_abs_epi32(b));
            }
            total = _mm256_add_epi32(total, sums);
        }
        // Eight sampled rows fit four independent 32-bit sums even for full native words.
        const auto pair = _mm_add_epi32(_mm256_castsi256_si128(total), _mm256_extracti128_si256(total, 1));
        return 32 * _mm_cvtsi128_si32(_mm_add_epi32(pair, _mm_srli_si128(pair, 8)));
    }
#endif

    template <auto score> static Vec match(const T* previous, const T* current, int w) noexcept {
        return select([&](int dx, int dy, int cutoff) {
            return score(previous + dy * w + dx, current, w, cutoff);
        });
    }
    static auto kernel() noexcept {
#if VHENG_X86_SIMD
        if (simd::has_avx2()) return &match<avx2>;
#endif
        return &match<portable>;
    }
};
} // namespace integer_motion

struct Grid {
    int nx, ny;
    std::vector<Vec> v;

#if VHENG_SENSORS
    mutable ULONG64 warp_cycles=0,warp_ticks=0;
#endif
    Grid(int w, int h) : nx((w + pitch - 1) / pitch), ny((h + pitch - 1) / pitch) {}
    template <class Sample>
    void search_rows(std::span<const Sample> a, std::span<const Sample> target, int w, int h, int first,
                     int end) noexcept {
        const auto interior = integer_motion::Interior<Sample>::kernel();
        for (int gy = first; gy < end; ++gy) {
            const int top = gy * pitch - integer_motion::half;
            const bool safe_y = top >= outer_y && top + pitch - integer_motion::step + outer_y < h;
            for (int gx = 0; gx < nx; ++gx) {
                const int left = gx * pitch - integer_motion::half;
                auto& node = v[gy * nx + gx];
                // A load covers 32 columns, even though the last sample is
                // column 28. Include the furthest legal extension on both axes.
                if (safe_y && left >= outer_x && left + pitch + outer_x <= w) {
                    const int start = top * w + left;
                    node = interior(a.data() + start, target.data() + start, w);
                } else {
                    node = integer_motion::border(a.data(), target.data(), w, h, left, top);
                }
            }
        }
    }
    template <class Sample>
    void search(const OverwriteBuffer<Sample>& a, const OverwriteBuffer<Sample>& target, int w, int h, MotionRows& pool) {
        v.resize(size_t(nx) * ny);
        pool.run(ny, 1, [&](int first, int end) noexcept { search_rows<Sample>(a, target, w, h, first, end); });
    }
    // Within a motion-grid row segment the weighted displacement is linear in x.
    template <class Sample>
    void warp_unit_row(const OverwriteBuffer<Sample>& source, OverwriteBuffer<Sample>& dest, int w, int h, int y) const {
        const int gy = y / pitch, gy1 = std::min(gy + 1, ny - 1), ry = y % pitch;
        for (int first = 0; first < w; first += pitch) {
            const int gx = first / pitch, gx1 = std::min(gx + 1, nx - 1);
            auto tl = v[gy * nx + gx], tr = v[gy * nx + gx1], bl = v[gy1 * nx + gx], br = v[gy1 * nx + gx1];
            int lx = tl.x * (pitch - ry) + bl.x * ry, ly = tl.y * (pitch - ry) + bl.y * ry;
            int dx = tr.x * (pitch - ry) + br.x * ry - lx, dy = tr.y * (pitch - ry) + br.y * ry - ly;
            int sx = pitch * lx, sy = pitch * ly;
            const int end = std::min(w, first + pitch);
            if (!sx && !sy && !dx && !dy) {
                std::copy_n(source.data() + y * w + first, end - first, dest.data() + y * w + first);
                continue;
            }
            for (int x = first; x < end; ++x, sx += dx, sy += dy) {
                // Convert the weighted grid offset to thirty-seconds of a pixel.
                // C++20 signed right shift preserves the rounding of negative offsets.
                const int ax = std::clamp(x * 32 + ((sx + 16) >> 5), 0, (w - 1) * 32);
                const int ay = std::clamp(y * 32 + ((sy + 16) >> 5), 0, (h - 1) * 32);
                int i = ax / 32, j = ay / 32, i1 = std::min(i + 1, w - 1), j1 = std::min(j + 1, h - 1);
                int u = ax % 32, t = ay % 32;
                int top = (32 - u) * int(source[j * w + i]) + u * int(source[j * w + i1]);
                int bot = (32 - u) * int(source[j1 * w + i]) + u * int(source[j1 * w + i1]);
                dest[y * w + x] = Sample(((32 - t) * top + t * bot + 512) / 1024);
            }
        }
    }
    template <class Sample>
    void warp(MotionRows& pool, const OverwriteBuffer<Sample>& a, int w, int h, OverwriteBuffer<Sample>& out) const {
        // Every row is fully overwritten, including segments with zero displacement.

#if VHENG_SENSORS
        std::atomic<ULONG64> cycles{}; LARGE_INTEGER start; QueryPerformanceCounter(&start);
#endif
        out.resize(a.size());
        pool.run(h, 16, [&](int first, int end) noexcept {

#if VHENG_SENSORS
            ULONG64 t;QueryThreadCycleTime(GetCurrentThread(),&t);
#endif
            for (int y = first; y < end; ++y) warp_unit_row(a, out, w, h, y);

#if VHENG_SENSORS
            ULONG64 last;QueryThreadCycleTime(GetCurrentThread(),&last);cycles.fetch_add(last-t,std::memory_order_relaxed);
#endif
        });

#if VHENG_SENSORS
        LARGE_INTEGER stop; QueryPerformanceCounter(&stop); warp_ticks=stop.QuadPart-start.QuadPart;warp_cycles=cycles.load();
#endif
    }
};
} // namespace spatial70
