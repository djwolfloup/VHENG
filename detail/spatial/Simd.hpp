#pragma once
#if defined(__GNUC__) && defined(__x86_64__)
#include <immintrin.h>
#endif

namespace spatial50::simd {
enum class Path { portable, avx2, avx512 };

// GCC's x86 feature detection includes OS support for the extended register state.
inline Path detect_path() {
#if defined(__GNUC__) && defined(__x86_64__)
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
} // namespace spatial50::simd
