#pragma once
#include "Simd.hpp"
#include "OverwriteBuffer.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace vheng50 {
// One physical row can contain equally spaced components, or two Y samples
// per Cb/Cr pair. Offsets include any X channel retained by the layout.
class PackedSamples {
  public:
    template <class T>
    using Writer = void (PackedSamples::*)(uint8_t*, size_t, int, const T* const*) const;

  private:
    using Mask = std::array<uint8_t, 16>;
    Mask order{}, inverse{};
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

#if VHENG_X86_SIMD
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
    // One mapping in both directions: a component byte and its location
    // in a 48-byte run of RGB tuples. Unused shuffle positions produce zero.
    template <class T, bool output = false> static constexpr auto triple_masks() {
        std::array<std::array<Mask, 3>, 3 * sizeof(T)> masks{};
        for (unsigned low = 0; low < masks.size(); ++low) {
            for (auto& chunk : masks[low]) chunk.fill(0x80);
            for (unsigned i = 0; i < 16; ++i) {
                const unsigned index = (i / sizeof(T)) * (3 * sizeof(T)) + (low ^ (i % sizeof(T)));
                auto& chunk = masks[low][index / 16];
                if constexpr (output) chunk[index % 16] = uint8_t(i);
                else chunk[i] = uint8_t(index % 16);
            }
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
#if VHENG_X86_SIMD
        if (spatial50::simd::has_avx2())
            return avx2<channels, paired>(input, stride, width, height, dst, shift);
#endif
        for (int row = 0; row < height; ++row) {
            tail<channels, paired>(input + ptrdiff_t(row) * stride, 0, width, dst, shift);
            for (int k = 0; k < channels; ++k) dst[k] += paired && k == 0 ? 2 * width : width;
        }
    }

#if VHENG_X86_SIMD
    // Gather 16 or 8 bytes of native samples, widening shifted video first.
    template <bool expand, int bytes, class T>
    __attribute__((target("avx2"))) static inline __m128i part(const T* src) {
        auto p = reinterpret_cast<const __m128i*>(src);
        if constexpr (!expand && bytes == 16) return _mm_loadu_si128(p);
        if constexpr (!expand) return _mm_loadl_epi64(p);
        if constexpr (bytes == 16) return _mm_cvtepu8_epi16(_mm_loadl_epi64(p));
        return _mm_cvtepu8_epi16(_mm_loadu_si32(p));
    }

    static constexpr size_t block = 32, triple_block = 3 * block;
    enum class Alignment { native, expand, shift_left, rotate };

    template <Alignment mode>
    __attribute__((target("avx2"))) static inline __m256i output_words(__m256i v, int shift) {
        if constexpr (mode == Alignment::expand || mode == Alignment::shift_left)
            return _mm256_sll_epi16(v, _mm_cvtsi32_si128(shift + (mode == Alignment::expand ? 2 : 0)));
        if constexpr (mode == Alignment::rotate) return align_words<uint16_t>(v, 16 - shift);
        return v;
    }

    template <Alignment mode, class T>
    __attribute__((target("avx2"))) static inline __m256i component(const T* src) {
        if constexpr (mode == Alignment::expand)
            return _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src)));
        else return load(reinterpret_cast<const uint8_t*>(src));
    }

    template <Alignment mode, class T>
    __attribute__((target("avx2"))) void triples(uint8_t* dst, size_t bytes, int shift, const T* const* src) const {
        using Unit = std::conditional_t<mode == Alignment::expand, uint16_t, T>;
        static constexpr auto masks = triple_masks<Unit, true>();
        __m256i mask[3][3];
        for (int c = 0; c < 3; ++c)
            for (int j = 0; j < 3; ++j) mask[c][j] = repeat(masks[order[4 * c]][j]);

        // Each lane assembles 48 bytes. Put the six halves back into
        // contiguous order, overlapping the last full block for a short tail.
        for (size_t pos = 0; ; pos = std::min(pos + triple_block, bytes - triple_block)) {
            const size_t i = pos / (3 * sizeof(Unit));
            const auto a = output_words<mode>(component<mode>(src[0] + i), shift);
            const auto b = output_words<mode>(component<mode>(src[1] + i), shift);
            const auto c = output_words<mode>(component<mode>(src[2] + i), shift);
            __m256i parts[3];
            for (int j = 0; j < 3; ++j) {
                const auto ab = _mm256_or_si256(_mm256_shuffle_epi8(a, mask[0][j]), _mm256_shuffle_epi8(b, mask[1][j]));
                parts[j] = _mm256_or_si256(ab, _mm256_shuffle_epi8(c, mask[2][j]));
            }
            auto* out = reinterpret_cast<__m256i*>(dst + pos);
            _mm256_storeu_si256(out, _mm256_permute2x128_si256(parts[0], parts[1], 0x20));
            _mm256_storeu_si256(out + 1, _mm256_permute2x128_si256(parts[2], parts[0], 0x30));
            _mm256_storeu_si256(out + 2, _mm256_permute2x128_si256(parts[1], parts[2], 0x31));
            if (pos == bytes - triple_block) break;
        }
    }

    template <int channels, Alignment mode, class T>
    __attribute__((target("avx2"))) void assemble(uint8_t* dst, size_t bytes, int shift, const T* const* src) const {
        constexpr bool expand = mode == Alignment::expand;
        using Unit = std::conditional_t<expand, uint16_t, T>;
        constexpr size_t unit = sizeof(Unit);
        const auto mask = repeat(inverse);
        // A physical plane consists of complete tuples. Revisit the final
        // block on an uneven tail so neither reads nor writes cross its end.
        for (size_t pos = 0; ; pos = std::min(pos + block, bytes - block)) {
            __m256i v;
            if constexpr (channels == 1) {
                v = component<mode>(src[0] + pos / unit);
            } else {
                // Each 128-bit shuffle lane receives half of every component.
                const size_t i = pos / (2 * unit);
                __m128i a, b;
                if constexpr (channels == 4) {
                    a = _mm_unpacklo_epi32(part<expand, 8>(src[0] + i / 2), part<expand, 8>(src[1] + i / 2));
                    b = _mm_unpacklo_epi32(part<expand, 8>(src[2] + i / 2), part<expand, 8>(src[3] + i / 2));
                } else {
                    a = part<expand, 16>(src[0] + i);
                    if constexpr (channels == 2) b = part<expand, 16>(src[1] + i);
                    else b = _mm_unpacklo_epi32(part<expand, 8>(src[1] + i / 2), part<expand, 8>(src[2] + i / 2));
                }
                v = _mm256_permute4x64_epi64(_mm256_set_m128i(b, a), 0xd8);
            }
            v = output_words<mode>(v, shift);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + pos), _mm256_shuffle_epi8(v, mask));
            if (pos == bytes - block) break;
        }
    }

    template <Alignment mode, class T>
    Writer<T> select_writer(size_t count) const {
        if (pairs) return &PackedSamples::assemble<3, mode, T>;
        if (count == 3) return &PackedSamples::triples<mode, T>;
        if (count == 4) return &PackedSamples::assemble<4, mode, T>;
        if (count == 2) return &PackedSamples::assemble<2, mode, T>;
        return &PackedSamples::assemble<1, mode, T>;
    }
#endif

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
        for (int i = 0; i < pos; ++i) inverse[order[i]] = uint8_t(i);
        return true;
    }

    // Bind once per physical plane per group. Short planes use the scalar writer.
    template <unsigned depth, class T>
    Writer<T> writer(size_t bytes, size_t count, int shift, bool shifted) const {
#if VHENG_X86_SIMD
        const size_t minimum = count == 3 && !pairs ? triple_block : block;
        if (bytes < minimum || !spatial50::simd::has_avx2()) return nullptr;
        if constexpr (depth == 8) {
            if (shifted) return select_writer<Alignment::expand, T>(count);
        } else if (shift) {
            if constexpr (depth == 10) return select_writer<Alignment::shift_left, T>(count);
            else return select_writer<Alignment::rotate, T>(count);
        }
        return select_writer<Alignment::native, T>(count);
#else
        (void)bytes;
        (void)count;
        (void)shift;
        (void)shifted;
        return nullptr;
#endif
    }

    template <class T>
    void extract(const uint8_t* input, ptrdiff_t stride, int bytes, int height, int shift,
                 std::span<spatial50::OverwriteBuffer<T>> data) const {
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
