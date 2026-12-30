#pragma once
#include "TileMap.hpp"

namespace spatial70 {
// Row-local prediction starts at the region edge. Plane and tile addresses
// remain absolute, and the column history persists until the next region reset.
template <bool first, bool indexed, unsigned depth, bool paired = false, bool writer = true, bool signs_only = false>
struct RasterRow {
    static constexpr int maximum = (1 << depth) - 1;
    const Plane<depth>& native;
    std::vector<typename ValueState<depth, writer>::Entry>& state;
    const std::vector<int8_t>& model_signs;
    int w, y, activity_level, stride;
    GradientLookup<6, 24, maximum, paired> diagonal_grade;
    GradientLookup<4, 12, maximum> axial_grade;
    unsigned tile_row, row_offset;
    size_t start;
    uint8_t earlier = 0;
    int previous_sign = 0;

    RasterRow(const Plane<depth>& plane, Shape shape, Region region, int row, ValueState<depth, writer>& model)
        : native(plane), state(model.history), model_signs(model.signs), w(region.width), y(row - region.y),
          activity_level(depth == 10 && model.relative_steps ? 16 : 4), stride(shape.w),
          diagonal_grade(model.template diagonal<paired>()), axial_grade(model.relative_steps),
          tile_row((row / 16) * shape.cols + region.x / 16), row_offset((y & 1) ? model.odd_row_offset : 0), start(size_t(row) * stride + region.x) {}

    [[gnu::always_inline]] Prediction predict(int x, const Plane<depth>& ref, std::span<const uint8_t> tiles, bool classify = true) const {
        const bool temporal = indexed ? !ref.empty() : !tiles.empty() && tile_bit(tiles, tile_row + x / 16);
        return sample_context<first, paired>(native, ref, start + x, stride, x, y, w,
                                             temporal, diagonal_grade, axial_grade, classify);
    }

    // The sign occupies the signed high nibble. The low nibble stores the capped class.
    static int scan_sign(int v) { return v >> 4; }
    static int8_t pack(unsigned cls, int sign) { return int8_t(sign * 16 + int(cls)); }

    [[gnu::always_inline]] unsigned neighbour_class(int x) const {
        return std::max((x ? model_signs[x-1] : int8_t(0)) & 15, model_signs[x] & 15);
    }

    unsigned ten_pair_address(const Prediction& context, unsigned cls) const {
        return (first ? 0 : row_offset) + 9*std::abs(context.key) + cls;
    }

    // Both ends select the pair from causal evidence at its first column.
    unsigned pair_address(int x, const Prediction& context, int prediction, bool scan) const {
        const int key = depth == 16 && !indexed && scan ? context.axial_key : context.key;
        const unsigned g = std::abs(key);
        if constexpr (depth == 10) {
            static_assert(!signs_only);
            unsigned left = x ? state[x-1].order : 0;
            return ten_pair_address(context, std::min(8u, std::max(left, unsigned(state[x].order))));
        } else if constexpr (indexed) {
            unsigned k = 9*g + sign_context(previous_sign, signs_only ? scan_sign(model_signs[x]) : state[x].sign, key);
            return k + (prediction == 0 ? 9*contexts : 0);
        } else {
            if constexpr (signs_only) {
                const unsigned right = x+1 < w && model_signs[x+1] != 0;
                return 8*g + (previous_sign != 0) + 2*(model_signs[x] != 0) + 4*right;
            }
            unsigned right = x+1 < w && state[x+1].sign != 0;
            return 8*g + (previous_sign != 0) + 2*(state[x].sign != 0) + 4*right;
        }
    }

    struct Nonzero {
        unsigned down, up, context, order, orientation;
        bool invert;

        unsigned limit() const { return std::max(down, up); }
        bool needs_sign(unsigned magnitude) const { return magnitude <= up && magnitude <= down; }
        bool shared() const { return first && shared_sign(orientation); }
    };

    // The zero history has advanced. The column sign and order still belong to the previous row.
    template<bool reuse = false>
    [[gnu::always_inline]] Nonzero nonzero(int x, int pred, int ceiling, int key, unsigned order = 0) const {
        int above;
        if constexpr (signs_only) {
            above = scan_sign(model_signs[x]);
            if constexpr (!reuse) order = neighbour_class(x);
        } else if constexpr (depth == 8 && !indexed) above = model_signs[x];
        else {
            order = std::max(x ? unsigned(state[x-1].order) : 0u, unsigned(state[x].order));
            above = state[x].sign;
        }
        const unsigned orientation = sign_context(previous_sign, above, key);
        // Orientation zero reverses the gradient convention on the primary plane.
        const bool invert = (key < 0) != (first && orientation == 0);
        return {unsigned(pred), unsigned(ceiling - pred), unsigned(std::abs(key)), order, orientation, invert};
    }

    void record(Column& top, int error) {
        top.record_error(error);
        previous_sign = top.sign;
    }

    // Read both histories before advancing either one.
    struct Address { unsigned index, slot, axis; };

    template<bool pricing = false>
    [[gnu::always_inline]] Address lookup(size_t i, int x, const Prediction& context,
                                          bool predicted_zero) const {
        const auto& top = state[x];
        const int l = context.left, t = context.above, ar = context.above_right;
        const int gradient = context.zero_key;
        const uint8_t left = x ? state[x - 1].history : 0;
        const int diagonal = ((left >> 1) & 1) + (x + 1 < w ? (state[x + 1].history & 1) : 0);
        const int flags = 2 * (top.history & 1) + (left & 1);
        unsigned axis = 0;
        if constexpr (depth < 16) axis = history_population[earlier] + history_population[top.history];
        unsigned zi, slot = 0;
        if constexpr (first) {
            int activity = 0;
            if constexpr (indexed)
                activity = 2 * predicted_zero + (x >= 2 && l == native[i - 2]);
            else if constexpr (pricing || depth == 16) {
                const bool vertical = y >= 2 ? std::abs(t - native[i - 2 * stride]) >= activity_level
                                             : (y && x + 1 < w && std::abs(ar - t) >= activity_level);
                activity = flags == 0 ? 2 * vertical + (x & 1)
                                      : 2 * (x >= 2 && std::abs(l - native[i - 2]) >= activity_level) + vertical;
            }
            const int den = diagonal + (x >= 2 ? (state[x - 2].history & 1) : 0) + ((top.history >> 1) & 1);
            if constexpr (pricing || depth == 16)
                zi = ((gradient + 207 * activity) * 4 + flags) * 5 + den;
            else
                zi = video_zero_index(gradient, flags, x & 1, den);
            if constexpr (depth < 16) {
                const int spread = int(axis) - den - 2 * ((flags & 1) + (flags >> 1));
                slot = (spread >= 1) + (spread >= 6);
            }
        } else {
            const unsigned position = std::abs(gradient) * 4 + 2 * (y & 1) + (x & 1);
            if constexpr (depth < 16) {
                zi = chroma_row(position, flags, axis);
                slot = diagonal;
            } else
                zi = (position * 4 + flags) * 3 + diagonal;
        }
        return {zi, slot, axis};
    }

    template<bool pricing = false>
    [[gnu::always_inline]] Address reduced(unsigned trail,size_t i, int x, const Prediction& context,
                                          bool predicted_zero) const {
        const auto& top = state[x];
        const int l = context.left, t = context.above, ar = context.above_right;
        const int gradient = context.zero_key;
        const uint8_t left = uint8_t(trail);
        const int diagonal = int(trail >> 8) + (x + 1 < w ? (state[x + 1].history & 1) : 0);
        const int flags = 2 * (top.history & 1) + (left & 1);
        unsigned axis = 0;
        if constexpr (depth < 16) axis = history_population[left] + history_population[top.history];
        unsigned zi, slot = 0;
        if constexpr (first) {
            int activity = 0;
            if constexpr (indexed)
                activity = 2 * predicted_zero + (x >= 2 && l == native[i - 2]);
            else if constexpr (pricing || depth == 16) {
                const bool vertical = y >= 2 ? std::abs(t - native[i - 2 * stride]) >= activity_level
                                             : (y && x + 1 < w && std::abs(ar - t) >= activity_level);
                activity = flags == 0 ? 2 * vertical + (x & 1)
                                      : 2 * (x >= 2 && std::abs(l - native[i - 2]) >= activity_level) + vertical;
            }
            const int den = diagonal + ((left >> 1) & 1) + ((top.history >> 1) & 1);
            if constexpr (pricing || depth == 16)
                zi = ((gradient + 207 * activity) * 4 + flags) * 5 + den;
            else
                zi = video_zero_index(gradient, flags, x & 1, den);
            if constexpr (depth < 16) {
                const int spread = int(axis) - den - 2 * ((flags & 1) + (flags >> 1));
                slot = (spread >= 1) + (spread >= 6);
            }
        } else {
            const unsigned position = std::abs(gradient) * 4 + 2 * (y & 1) + (x & 1);
            if constexpr (depth < 16) {
                zi = chroma_row(position, flags, axis);
                slot = diagonal;
            } else
                zi = (position * 4 + flags) * 3 + diagonal;
        }
        return {zi, slot, axis};
    }

    void advance(Column& top, bool nz) {
        if constexpr (depth < 16) earlier = uint8_t((earlier << 1) | nz);
        top.history = uint8_t((top.history << 1) | nz);
    }
};
} // namespace spatial70
