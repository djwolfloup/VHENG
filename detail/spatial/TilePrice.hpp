#pragma once
#include "TileMap.hpp"
namespace spatial50 {
template <unsigned depth>
int tile_cost(const ValueModels<depth>& model, const Plane<depth>& n, const Plane<depth>& ref, const Bytes& map,
              int w, int h, int id, bool temporal) {
    constexpr int maximum = (1 << depth) - 1;
    const int cols = (w + 15) / 16, x0 = id % cols * 16, y0 = id / cols * 16;
    const int dx = std::min(16, w - x0), dy = std::min(16, h - y0);
    int errs[18][19]{};
    const bool scaled = maximum == 1023 && model.relative_steps;
    const int activity_level = scaled ? 16 : 4;
    const auto diagonal_grade = gradient_lookup<6, 24, maximum>(scaled);
    const auto axial_grade = gradient_lookup<4, 12, maximum>(scaled);
    int cost = 0;
    for (int yy = -2; yy < dy; ++yy)
        for (int xx = -2; xx <= dx; ++xx) {
            const int x = x0 + xx, y = y0 + yy;
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            const int p = y * w + x;
            const bool inside = xx >= 0 && xx < dx && yy >= 0;
            const int tile = y / 16 * cols + x / 16;
            const bool use = inside ? temporal : !map.empty() && tile_bit(map, tile);
            const int l = x ? n[p - 1] : 0, t = y ? n[p - w] : 0, d = x && y ? n[p - w - 1] : 0;
            int pred;
            int dl = 0, dt = 0, dd = 0;
            if (use) {
                dl = x ? l - ref[p - 1] : 0;
                dt = y ? t - ref[p - w] : 0;
                dd = x && y ? d - ref[p - w - 1] : 0;
                pred = std::clamp(ref[p] + predict(x, y, dl, dt, dd), 0, maximum);
            } else
                pred = predict(x, y, l, t, d);
            int* row = &errs[yy + 2][xx + 2];
            const int error = n[p] - pred;
            *row = error;
            if (!inside) continue;
            const auto& above = errs[yy + 1];
            const int le = row[-1], te = above[xx + 2];
            const int den = (above[xx + 1] != 0) + (above[xx + 3] != 0) + (row[-2] != 0) + (errs[yy][xx + 2] != 0);
            const int ar = y && x + 1 < w ? n[p - w + 1] : t;
            const int q = diagonal_grade(ar - t), rest = 9 * axial_grade(t - d) + axial_grade(d - l);
            const int key = x && y ? 81 * q + rest : 365 + int(x != 0) + 2 * int(y != 0);
            const int ctx = std::abs(key);
            const int zg = x && y ? zero_gradient(q, rest) : 203 + ctx - 365;
            const bool left = x >= 2 && std::abs(l - n[p - 2]) >= activity_level;
            const bool vert = y >= 2 ? std::abs(t - n[p - 2 * w]) >= activity_level
                                     : (y && x + 1 < w && std::abs(ar - t) >= activity_level);
            const int zi = ((zg + 207 * (2 * left + vert)) * 4 + 2 * (te != 0) + (le != 0)) * 5 + den;
            cost += price(model.zero[zi], error != 0);
            if (!error) continue;
            int signed_key = key;
            if (use && x && y) {
                const int dr = x + 1 < w ? ar - ref[p - w + 1] : dt;
                signed_key = 81 * diagonal_grade(dr - dt) + 9 * axial_grade(dt - dd) + axial_grade(dd - dl);
            }
            const int mc = std::abs(signed_key);
            const int m = std::abs(error), neighbor = std::max(std::abs(le), std::abs(te));
            const int recent = (neighbor >= 1) + (neighbor >= 2) + (neighbor >= 4);
            const int limit = std::max(pred, maximum - pred);
            int e = 0;
            const auto& b = model.banks[mc];
            const auto& pool = model.pricing[mc];
            while ((2 << e) <= limit) {
                const bool more = m >= (2 << e);
                const auto& counts = e == 0   ? pool.first[recent]
                                     : e == 1 ? model.luma[mc].second[recent]
                                              : pool.higher[e - 2];
                cost += price(counts, more);
                if (!more) break;
                ++e;
            }
            int base = 1 << e;
            for (int j = e; j--;) {
                const int weight = 1 << j;
                if (base + weight <= limit) {
                    cost += price(b.suffix[j], (m & weight) != 0);
                    base += m & weight;
                }
            }
            if (m <= std::min(pred, maximum - pred)) {
                const bool shared = le && te && ((le < 0) == (te < 0));
                const bool invert = shared ? le < 0 : signed_key < 0;
                auto counts = (shared ? pool.shared_sign : pool.sign)[e];
                if (e < int(prior_orders) && !use && x && y && l == t && d != l)
                    counts = sign_price(counts, (mc * prior_orders + e) * 2 + shared);
                cost += price(counts, (error < 0) != invert);
            }
        }
    return cost;
}
}
