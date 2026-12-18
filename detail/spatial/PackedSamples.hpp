#pragma once
#include "Simd.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace vheng50 {
// One physical row can contain equally spaced components, or two Y samples
// per Cb/Cr pair. Offsets include any X channel retained by the layout.
class PackedSamples {
    using Mask = std::array<uint8_t, 16>;
    Mask order{};
    bool pairs = false;

    template <class T> T read(const uint8_t* src, int at, int shift) const {
        if constexpr (sizeof(T) == 1) return src[order[at]];
        else return std::rotr(uint16_t(src[order[at]] | unsigned(src[order[at + 1]]) << 8), shift);
    }

    // For full portable rows and incomplete vector blocks. Three equal
    // channels occupy 12 bytes of the mask, all other patterns use 16.
    template <int channels, bool paired, class T>
    void tail(const uint8_t* src, int x, int width, T* const* dst, int shift) const {
        constexpr int step = (paired ? 4 : channels) * sizeof(T);
        for (; x < width; ++x, src += step) {
            if constexpr (paired) {
                dst[0][2 * x] = read<T>(src, 0, shift);
                dst[0][2 * x + 1] = read<T>(src, sizeof(T), shift);
                dst[1][x] = read<T>(src, 8, shift);
                dst[2][x] = read<T>(src, 12, shift);
            } else {
                constexpr int spacing = channels == 3 ? 4 : 16 / channels;
                for (int c = 0; c < channels; ++c) dst[c][x] = read<T>(src, c * spacing, shift);
            }
        }
    }

#if defined(__GNUC__) && defined(__x86_64__)
    __attribute__((target("avx2"))) static inline __m256i load(const uint8_t* src) {
        return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src));
    }
    __attribute__((target("avx2"))) static inline void halves(__m256i v, void* a, void* b) {
        _mm_storeu_si128(static_cast<__m128i*>(a), _mm256_castsi256_si128(v));
        _mm_storeu_si128(static_cast<__m128i*>(b), _mm256_extracti128_si256(v, 1));
    }
    template <class T> __attribute__((target("avx2"))) static inline __m256i align_words(__m256i v, int shift) {
        if constexpr (sizeof(T) == 1) return v;
        // A plain right shift would discard alignment bits from the original words.
        return _mm256_or_si256(_mm256_srl_epi16(v, _mm_cvtsi32_si128(shift)),
                               _mm256_sll_epi16(v, _mm_cvtsi32_si128(16 - shift)));
    }
    // Three-channel tuples straddle the 16-byte shuffle lanes. For each
    // possible low-byte offset, collect 16 output bytes from three chunks.
    template <class T> static constexpr auto triple_masks() {
        std::array<std::array<Mask, 3>, 3 * sizeof(T)> masks{};
        for (unsigned low = 0; low < masks.size(); ++low)
            for (unsigned chunk = 0; chunk < 3; ++chunk)
                for (unsigned i = 0; i < 16; ++i) {
                    const unsigned index = (i / sizeof(T)) * (3 * sizeof(T)) + (low ^ (i % sizeof(T)));
                    masks[low][chunk][i] = index / 16 == chunk ? uint8_t(index % 16) : 0x80;
                }
        return masks;
    }
    __attribute__((target("avx2"))) static inline __m256i repeat(const Mask& mask) {
        return _mm256_broadcastsi128_si256(_mm_loadu_si128(reinterpret_cast<const __m128i*>(mask.data())));
    }

    template <int channels, bool paired, class T> __attribute__((target("avx2")))
    void avx2(const uint8_t* input, ptrdiff_t stride, int width, int height, T** dst, int shift) const {
        constexpr int block = (channels == 1 || (channels == 3 && !paired) ? 32 : 16) / sizeof(T);
        constexpr int bytes = block * (paired ? 4 : channels) * sizeof(T);
        const auto mask = repeat(order);
        const auto split = _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7);
        for (int row = 0; row < height; ++row) {
            const auto* src = input + ptrdiff_t(row) * stride;
            int x = 0;
            for (; x + block <= width; x += block, src += bytes) {
                if constexpr (channels == 3 && !paired) {
                    // Put the first and second 48-byte tuples in parallel lanes.
                    const auto a = load(src), b = load(src + 32), c = load(src + 64);
                    const auto lo = _mm256_permute2x128_si256(a, b, 0x30);
                    const auto mid = _mm256_permute2x128_si256(a, c, 0x21);
                    const auto hi = _mm256_permute2x128_si256(b, c, 0x30);
                    static constexpr auto masks = triple_masks<T>();
                    for (int k = 0; k < 3; ++k) {
                        const auto& m = masks[order[k * 4]];
                        const auto left = _mm256_shuffle_epi8(lo, repeat(m[0]));
                        const auto middle = _mm256_shuffle_epi8(mid, repeat(m[1]));
                        const auto right = _mm256_shuffle_epi8(hi, repeat(m[2]));
                        const auto v = _mm256_or_si256(_mm256_or_si256(left, middle), right);
                        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst[k] + x), align_words<T>(v, shift));
                    }
                } else {
                    const auto a = align_words<T>(_mm256_shuffle_epi8(load(src), mask), shift);
                    if constexpr (channels == 1) {
                        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst[0] + x), a);
                    } else if constexpr (channels == 2) {
                        halves(_mm256_permute4x64_epi64(a, 0xd8), dst[0] + x, dst[1] + x);
                    } else {
                        const auto b = align_words<T>(_mm256_shuffle_epi8(load(src + 32), mask), shift);
                        if constexpr (paired) {
                            const auto y = _mm256_permute4x64_epi64(_mm256_unpacklo_epi64(a, b), 0xd8);
                            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst[0] + 2 * x), y);
                        } else {
                            halves(_mm256_permutevar8x32_epi32(_mm256_unpacklo_epi32(a, b), split),
                                   dst[0] + x, dst[1] + x);
                        }
                        halves(_mm256_permutevar8x32_epi32(_mm256_unpackhi_epi32(a, b), split),
                               dst[channels - 2] + x, dst[channels - 1] + x);
                    }
                }
            }
            tail<channels, paired>(src, x, width, dst, shift);
            for (int k = 0; k < channels; ++k) dst[k] += paired && k == 0 ? 2 * width : width;
        }
    }
#endif

    template <int channels, bool paired = false, class T>
    void rows(const uint8_t* input, ptrdiff_t stride, int width, int height, T** dst, int shift) const {
#if defined(__GNUC__) && defined(__x86_64__)
        if (spatial50::simd::path != spatial50::simd::Path::portable)
            return avx2<channels, paired>(input, stride, width, height, dst, shift);
#endif
        for (int row = 0; row < height; ++row) {
            tail<channels, paired>(input + ptrdiff_t(row) * stride, 0, width, dst, shift);
            for (int k = 0; k < channels; ++k) dst[k] += paired && k == 0 ? 2 * width : width;
        }
    }

  public:
    // The layout has already verified that the components partition a whole
    // storage unit. Derive the shuffle once for raw input and decoded frames.
    template <class Lane> bool bind(std::span<const Lane> lanes, int unit, bool big) {
        pairs = lanes.size() == 3 && lanes[0].step == 2 * unit &&
                lanes[1].step == 4 * unit && lanes[2].step == 4 * unit;
        const int limit = !pairs && lanes.size() == 3 ? 12 : 16;
        int pos = 0;
        for (const auto& lane : lanes) {
            if (!pairs && lane.step != int(lanes.size()) * unit) return false;
            for (int i = lane.offset; i < limit; i += lane.step) {
                order[pos++] = uint8_t(i + (unit == 2 && big));
                if (unit == 2) order[pos++] = uint8_t(i + !big);
            }
        }
        return true;
    }

    template <class T>
    void extract(const uint8_t* input, ptrdiff_t stride, int bytes, int height, int shift,
                 std::span<std::vector<T>> data) const {
        const int width = bytes / ((pairs ? 4 : data.size()) * sizeof(T));
        T* dst[4];
        for (size_t k = 0; k < data.size(); ++k) {
            data[k].resize(size_t(width) * height * (pairs && k == 0 ? 2 : 1));
            dst[k] = data[k].data();
        }
        if (pairs) return rows<3, true>(input, stride, width, height, dst, shift);
        switch (data.size()) {
        case 1: return rows<1>(input, stride, width, height, dst, shift);
        case 2: return rows<2>(input, stride, width, height, dst, shift);
        case 3: return rows<3>(input, stride, width, height, dst, shift);
        case 4: return rows<4>(input, stride, width, height, dst, shift);
        }
    }
};
} // namespace vheng50
