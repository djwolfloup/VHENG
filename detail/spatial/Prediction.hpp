#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <type_traits>

namespace spatial70 {

// Callers supply zero for missing neighbours. At either edge the planar
// term then equals the available neighbour, even for signed corrections.
inline int median(int l, int t, int d) {
    return std::clamp(l + t - d, std::min(l, t), std::max(l, t));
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
// The unscaled 10-bit table includes every 8-bit gradient. For native words
// both signs saturate at the last cutoff. Only 10-bit luma can use scale 4.
inline constexpr int gradient_bound = 2 * 1023;
template <int weak, int strong, bool paired> inline constexpr auto gradient_grades = [] {
    using Entry = std::conditional_t<paired, DiagonalTerms, int8_t>;
    std::array<std::array<Entry, 2 * gradient_bound + 1>, 2> values{};
    for (size_t scale = 0; scale < values.size(); ++scale) {
        for (int d = -gradient_bound; d <= gradient_bound; ++d) {
            const int n = (d < 0 ? -d : d) >> (2 * scale);
            const int category = n < 2 ? n : n < weak ? 2 : n < strong ? 3 : 4;
            const int grade = d < 0 ? -category : category;
            if constexpr (paired)
                values[scale][d + gradient_bound] = {int16_t(81 * grade), int16_t(zero_diagonal(grade))};
            else
                values[scale][d + gradient_bound] = int8_t(grade);
        }
    }
    return values;
}();

template <int weak, int strong, unsigned maximum, bool paired = false> struct GradientLookup {
    using Entry = std::conditional_t<paired, DiagonalTerms, int8_t>;
    const Entry* origin;

    explicit GradientLookup(bool scaled)
        : origin(gradient_grades<weak, strong, paired>[maximum == 1023 && scaled].data() + gradient_bound) {}

    auto operator()(int d) const {
        if constexpr (maximum > 1023) d = std::clamp(d, -strong, strong);
        if constexpr (paired) return origin[d];
        else return int(origin[d]);
    }
};

// A region has local prediction edges but shares the native plane stride and reference.
// Leave the median lazy so the video reader can resolve its zero decision first.
struct Prediction {
    int left, above, above_right;
    int dl, dt, dd;
    int key, zero_key;
    bool temporal, tie;
    int axial_key = 0; // Native scans omit the diagonal only for paired zeros.

    template <class Samples> int value(const Samples& ref, size_t i, int ceiling) const {
        const int correction = median(dl, dt, dd);
        return temporal ? std::clamp(ref[i] + correction, 0, ceiling) : correction;
    }
};

template <bool first, bool paired, class Samples, class Diagonal, class Axial>
[[gnu::always_inline]] inline Prediction sample_context(const Samples& native, const Samples& ref, size_t i,
        int stride, int x, int y, int width, bool temporal, Diagonal diagonal, Axial axial, bool classify = true) {
    const int l = x ? native[i - 1] : 0;
    const int t = y ? native[i - stride] : 0;
    const int d = x && y ? native[i - stride - 1] : 0;
    const int ar = y && x + 1 < width ? native[i - stride + 1] : t;
    const int dl = temporal && x ? l - ref[i - 1] : l;
    const int dt = temporal && y ? t - ref[i - stride] : t;
    const int dd = temporal && x && y ? d - ref[i - stride - 1] : d;
    int key, zero_key, axial_key;
    if (x && y) {
        const int dr = !temporal ? ar : x + 1 < width ? ar - ref[i - stride + 1] : dt;
        if (!classify) return {l, t, ar, dl, dt, dd, 0, 0, temporal, false};
        const auto q = diagonal(dr - dt);
        const int rest = 9 * axial(dt - dd) + axial(dd - dl);
        axial_key = rest;
        if constexpr (paired) {
            key = q.error + rest;
            zero_key = std::abs(q.zero + rest);
        } else {
            key = 81 * q + rest;
            zero_key = first ? zero_gradient(q, rest) : key;
        }
    } else {
        key = 365 + int(x != 0) + 2 * int(y != 0);
        axial_key = key;
        zero_key = first ? 203 + key - 365 : key;
    }
    return {l, t, ar, dl, dt, dd, key, zero_key, temporal, first && x && y && !temporal && l == t && d != l, axial_key};
}

} // namespace spatial70
