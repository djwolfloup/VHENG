#pragma once
#if defined(__GNUC__) && defined(__x86_64__)
#define VHENG_X86_SIMD 1
#include <immintrin.h>
#include <type_traits>
#else
#define VHENG_X86_SIMD 0
#endif

namespace spatial70::simd {
enum class Path { portable, avx2, avx512 };

// GCC's x86 feature detection includes OS support for the extended register state.
inline Path detect_path() {
#if VHENG_X86_SIMD
    if (__builtin_cpu_supports("avx2")) {
        if (__builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512bw") &&
            __builtin_cpu_supports("avx512vl"))
            return Path::avx512;
        return Path::avx2;
    }
#endif
    return Path::portable;
}
inline const Path path = detect_path();

// Integer search and unpacking use AVX2 on either vector path.
inline bool has_avx2() noexcept { return path != Path::portable; }

template <class Kernel>
constexpr Kernel select(Path use, Kernel portable, Kernel avx2, Kernel avx512) noexcept {
    if (use == Path::avx512) return avx512;
    if (use == Path::avx2) return avx2;
    return portable;
}

#if VHENG_X86_SIMD
// Load exactly one vector of samples, widening unsigned bytes or words to 32-bit lanes.
template <class T>
__attribute__((target("avx2"))) inline __m256i load8(const T* src) noexcept {
    static_assert(std::is_unsigned_v<T> && sizeof(T) <= 2);
    if constexpr (sizeof(T) == 1) return _mm256_cvtepu8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(src)));
    else return _mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src)));
}

template <class T>
__attribute__((target("avx512f,avx512bw,avx512vl"))) inline __m512i load16(const T* src) noexcept {
    static_assert(std::is_unsigned_v<T> && sizeof(T) <= 2);
    if constexpr (sizeof(T) == 1) return _mm512_cvtepu8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src)));
    else return _mm512_cvtepu16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src)));
}

// Both scoring loops reduce all eight lanes before testing the row cutoff.
__attribute__((target("avx2"))) inline int sum8(__m256i lanes) noexcept {
    auto r = _mm_add_epi32(_mm256_castsi256_si128(lanes), _mm256_extracti128_si256(lanes, 1));
    r = _mm_add_epi32(r, _mm_srli_si128(r, 8));
    return _mm_cvtsi128_si32(_mm_add_epi32(r, _mm_srli_si128(r, 4)));
}
#endif
} // namespace spatial70::simd
