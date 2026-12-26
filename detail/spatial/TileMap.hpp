#pragma once
#include "ValueContext.hpp"
#include <bit>
namespace spatial50 {

inline bool tile_bit(std::span<const uint8_t> map, unsigned p) {
    return (map[p / 8] >> (p % 8)) & 1;
}

// Local prediction stops at these edges. Native and reference offsets retain the plane stride.
struct Region {
    int x, y, width, end_row;
    size_t samples() const { return size_t(width) * (end_row - y); }
};
inline constexpr size_t quadrants = 4;

// One immutable geometry per coding plane, including partially occupied edge tiles.
struct Shape {
    int w, h, cols, rows;
    Shape(int width, int height) : w(width), h(height), cols((w + 15) / 16), rows((h + 15) / 16) {}
    Region full() const { return {0, 0, w, h}; }
    int tile_count() const { return cols * rows; }
    size_t map_bytes() const { return (size_t(tile_count()) + 7) / 8; }
    size_t samples() const { return size_t(w) * h; }
};

inline constexpr unsigned max_map_rice_k = 6;

struct BoundedRice {
    unsigned bound, k;

    // The maximum quotient is inferred without a terminating zero.
    bool has_stop(unsigned q) const { return q < (bound >> k); }
    unsigned suffix_width(unsigned q) const { return std::bit_width(std::min((1u << k) - 1, bound - (q << k))); }
    unsigned bits(unsigned value) const {
        const unsigned q = value >> k;
        return q + has_stop(q) + suffix_width(q);
    }
};
inline unsigned run_length_bits(unsigned start, unsigned end, unsigned cols, unsigned k) {
    return BoundedRice{cols - start - 1, k}.bits(end - start - 1);
}

template <class Buffer> struct MapBits {
    Buffer& data;
    size_t position = 0;
    void put(unsigned bit) {
        if (position % 8 == 0) data.push_back(0);
        data.back() |= (bit & 1) << (position % 8);
        ++position;
    }
    unsigned get() {
        if (position / 8 >= data.size()) throw std::runtime_error("Truncated split map");
        unsigned bit = (data[position / 8] >> (position % 8)) & 1;
        ++position;
        return bit;
    }
    void write(unsigned value, BoundedRice code) {
        const unsigned q = value >> code.k;
        for (unsigned i = 0; i < q; ++i) put(1);
        if (code.has_stop(q)) put(0);
        const unsigned width = code.suffix_width(q);
        for (unsigned i = 0; i < width; ++i) put((value >> i) & 1);
    }
    unsigned read(BoundedRice code) {
        unsigned q = 0;
        while (code.has_stop(q) && get()) ++q;
        unsigned value = q << code.k;
        const unsigned width = code.suffix_width(q);
        for (unsigned i = 0; i < width; ++i) value |= get() << i;
        if (value > code.bound) throw std::runtime_error("Map code exceeds row");
        return value;
    }
};

template <class F> void visit_runs(const Bytes& map, unsigned cols, unsigned rows, F visit) {
    for (unsigned y = 0; y < rows; ++y) {
        const unsigned row = y * cols;
        bool value = tile_bit(map, row);
        for (unsigned x = 0; x < cols;) {
            unsigned end = x + 1;
            while (end < cols && tile_bit(map, row + end) == value) ++end;
            visit(x, end, value);
            x = end;
            value = !value;
        }
    }
}
struct MapPlan {
    size_t bytes;
    unsigned tag;
};
inline MapPlan measure_map(const Bytes& map, Shape shape) {
    const unsigned cols = shape.cols, rows = shape.rows;
    std::array<uint64_t, 1 + max_map_rice_k> bits;
    bits.fill(rows);
    visit_runs(map, cols, rows, [&](unsigned x, unsigned end, bool) {
        for (unsigned k = 0; k < bits.size(); ++k) bits[k] += run_length_bits(x, end, cols, k);
    });
    MapPlan best{map.size() + 1, 0};
    for (unsigned k = 0; k < bits.size(); ++k) {
        const size_t bytes = 1 + (bits[k] + 7) / 8;
        if (bytes < best.bytes) best = {bytes, 1 + k};
    }
    return best;
}
inline void append_map(Bytes& dest, const Bytes& map, Shape shape, MapPlan plan) {
    dest.push_back(uint8_t(plan.tag));
    if (!plan.tag) {
        dest.insert(dest.end(), map.begin(), map.end());
        return;
    }
    const unsigned cols = shape.cols;
    MapBits bits{dest};
    visit_runs(map, cols, shape.rows, [&](unsigned x, unsigned end, bool value) {
        if (x == 0) bits.put(value);
        bits.write(end - x - 1, {cols - x - 1, plan.tag - 1});
    });
}
// Only runs touching the flipped tile or its immediate neighbours can change.
inline int flip_bits(const Bytes& map, unsigned id, unsigned cols, unsigned tag) {
    if (!tag) return 0;
    const unsigned x = id % cols, row = id - x;
    unsigned start = x ? x - 1 : x, end = std::min(cols, x + 2);
    const bool left = tile_bit(map, row + start), right = tile_bit(map, row + end - 1);
    while (start && tile_bit(map, row + start - 1) == left) --start;
    while (end < cols && tile_bit(map, row + end) == right) ++end;
    auto cost = [&](bool flip) {
        auto bit = [&](unsigned i) {
            return tile_bit(map, row + i) ^ (flip && i == x);
        };
        int sum = 0;
        for (unsigned i = start; i < end;) {
            unsigned j = i + 1;
            const auto value = bit(i);
            while (j < end && bit(j) == value) ++j;
            sum += run_length_bits(i, j, cols, tag - 1);
            i = j;
        }
        return sum;
    };
    return cost(true) - cost(false);
}
inline InputBytes restore_map(InputBytes coded, Shape shape, unsigned tag) {
    const unsigned cols = shape.cols, rows = shape.rows;
    const size_t size = shape.map_bytes();
    if (!tag) {
        if (coded.size() != size) throw std::runtime_error("Bad literal map");
        return coded;
    }
    if (tag > 1 + max_map_rice_k) throw std::runtime_error("Bad map selector");
    const unsigned k = tag - 1;
    InputBytes map(size, 0); // Run expansion only sets the one bits.
    MapBits bits{coded};
    for (unsigned y = 0; y < rows; ++y) {
        const unsigned row = y * cols;
        bool value = bits.get();
        for (unsigned x = 0; x < cols;) {
            const unsigned end = x + 1 + bits.read({cols - x - 1, k});
            if (value)
                for (unsigned col = x; col < end; ++col) map[(row + col) / 8] |= 1u << ((row + col) % 8);
            x = end;
            value = !value;
        }
    }
    if ((bits.position + 7) / 8 != bits.data.size()) throw std::runtime_error("Trailing map bytes");
    const unsigned used = bits.position % 8;
    if (used && (coded.back() >> used)) throw std::runtime_error("Nonzero padding");
    return map;
}

}
