#pragma once
#include "TileMap.hpp"
#include "EncoderModel.hpp"
namespace spatial70 {
inline unsigned pair_count(const entropy::Pair& p, unsigned symbol) {
    const unsigned ends[] = {0, p.a, p.b, p.c, p.total};
    return ends[symbol + 1] - ends[symbol];
}

inline int pair_price(const entropy::Pair& p, unsigned symbol) {
    static const auto log = [] {
        std::array<int, 2052> table{};
        for (unsigned i = 1; i < table.size(); ++i) table[i] = int(std::lround(4096 * std::log2(double(i))));
        return table;
    }();
    return log[p.total] - log[pair_count(p,symbol)];
}

// Selection uses the full plane's edges, even when a coding region starts inside it.
struct TileNeighbours {
    int left, above, diagonal;

    template <class Samples>
    static TileNeighbours load(const Samples& plane, size_t i, int stride, int x, int y) {
        return {x ? plane[i - 1] : 0, y ? plane[i - stride] : 0, x && y ? plane[i - stride - 1] : 0};
    }

    int spatial() const { return median(left, above, diagonal); }

    // Keep the signed differences for the nonzero gradient calculation.
    TileNeighbours relative_to(TileNeighbours ref) const {
        return {left - ref.left, above - ref.above, diagonal - ref.diagonal};
    }

    int temporal(int reference, int maximum) const {
        return std::clamp(reference + spatial(), 0, maximum);
    }
};

// Both alternatives use the same clipped tile, including the last partial row and column.
struct PriceTile {
    int w, cols, x0, y0, dx, dy;
    PriceTile(Shape shape, int id)
        : w(shape.w), cols(shape.cols), x0(id % cols * 16), y0(id / cols * 16),
          dx(std::min(16, w - x0)), dy(std::min(16, shape.h - y0)) {}
};

template <unsigned depth>
int tile_cost(const ValueModels<depth>& model, const Plane<depth>& n, const Plane<depth>& ref, const Bytes& map,
              const PriceTile& area, bool temporal) {
    constexpr int maximum = (1 << depth) - 1;
    const auto& [w, cols, x0, y0, dx, dy] = area;
    // Each visited position precedes all its consumers. Only missing neighbours
    // need explicit zeros, including the above-right tap beyond the last column.
    int errs[18][19];
    const bool scaled = maximum == 1023 && model.relative_steps;
    const int activity_level = scaled ? 16 : 4;
    const auto diagonal_grade = model.diagonal();
    const GradientLookup<4, 12, maximum> axial_grade(scaled);
    int cost = 0;
    unsigned pair_key = 0, high = 0;
    // Tile origins are multiples of 16. At a plane edge the two preceding
    // rows or columns are both absent. Only the right side needs one extra tap.
    constexpr int halo = depth < 16 ? 1 : 2;
    const int first_x = x0 ? -halo : 0, first_y = y0 ? -halo : 0;
    const bool right_edge = x0 + dx == w;
    const int end_x = depth < 16 || right_edge ? dx : dx + 1;
    if (!y0) {
        std::fill_n(errs[0], dx + 3, 0);
        std::fill_n(errs[1], dx + 3, 0);
    }
    for (int yy = first_y; yy < dy; ++yy) {
        auto& errors = errs[yy + 2];
        if (!x0) errors[0] = errors[1] = 0;
        if (right_edge) errors[dx + 2] = 0;
        const int y = y0 + yy;
        for (int xx = first_x; xx < end_x; ++xx) {
            const int x = x0 + xx;
            const int p = y * w + x;
            const bool inside = xx >= 0 && xx < dx && yy >= 0;
            const int tile = y / 16 * cols + x / 16;
            const bool use = inside ? temporal : !map.empty() && tile_bit(map, tile);
            const auto native = TileNeighbours::load(n, p, w, x, y);
            const auto taps = use ? native.relative_to(TileNeighbours::load(ref, p, w, x, y)) : native;
            const int pred = use ? taps.temporal(ref[p], maximum) : taps.spatial();
            int* row = &errors[xx + 2];
            const int error = n[p] - pred;
            *row = error;
            if (!inside) continue;
            const auto& above = errs[yy + 1];
            const int le = row[-1], te = above[xx + 2];
            if constexpr (depth < 16) {
                // Tile starts are even. Only the rightmost tile can have a lone first sample.
                if (xx & 1) {
                    cost += pair_price(model.pairs[pair_key], high | unsigned(error != 0));
                    if (!error) continue;
                }
                const auto [dl,dt,dd] = taps;
                int signed_key = 365 + int(x != 0) + 2 * int(y != 0);
                if (x && y) {
                    const int dr = x+1 < w ? n[p-w+1] - (use ? int(ref[p-w+1]) : 0) : dt;
                    signed_key = 81*diagonal_grade(dr-dt) + 9*axial_grade(dt-dd) + axial_grade(dd-dl);
                }
                const unsigned o = sign_context((le>0)-(le<0),(te>0)-(te<0),signed_key);
                const unsigned ctx = std::abs(signed_key);
                const unsigned address = 9 * ctx + o;
                unsigned id = address;
                if constexpr (depth == 10) {
                    const unsigned order = std::bit_width(unsigned(std::max(std::abs(le), std::abs(te))));
                    id = magnitude_codec::key(0, ctx, std::min(8u, order));
                }
                if (!(xx & 1)) {
                    high = unsigned(error != 0) << 1;
                    pair_key = id;
                    if (xx+1 == dx) cost += pair_price(model.pairs[pair_key], high);
                    if (!error) continue;
                }
                const int m = std::abs(error);
                const auto& table = *model.prices;
                if constexpr (depth == 10) cost += table.price_at(id, m);
                else cost += table.cost[table.ids[id]][m];
                if (m <= std::min(pred, maximum - pred)) {
                    const bool invert = (signed_key < 0) != (o == 0);
                    cost += price(model.sign_probabilities[address], (error < 0) != invert);
                }
            } else {
                const int den = (above[xx + 1] != 0) + (above[xx + 3] != 0) + (row[-2] != 0) + (errs[yy][xx + 2] != 0);
                const auto [l, t, d] = native;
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
                    const auto [dl, dt, dd] = taps;
                    const int dr = x + 1 < w ? ar - ref[p - w + 1] : dt;
                    signed_key = 81 * diagonal_grade(dr - dt) + 9 * axial_grade(dt - dd) + axial_grade(dd - dl);
                }
                const int mc = std::abs(signed_key);
                const int m=std::abs(error);
                const int neighbor = std::max(std::abs(le), std::abs(te));
                const auto& pool = model.pricing[mc];
                int e;
                const int recent = (neighbor >= 1) + (neighbor >= 2) + (neighbor >= 4);
                const int limit = std::max(pred, maximum - pred);
                e = 0;
                const auto& b = model.banks[mc];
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
        }
    }
    return cost;
}

// Both refinement candidates see the same original map outside this tile.
// Once inside, each candidate advances its own residual and pair state.
inline int refinement_gain(const ValueModels<10>& model, const Plane<10>& n, const Plane<10>& ref,
                           const Bytes& map, const PriceTile& area) {
    const auto& [w,cols,x0,y0,dx,dy]=area;
    const auto diagonal=model.diagonal();
    const GradientLookup<4,12,1023> axial(model.relative_steps);
    struct Cost {
        int top[16], left, sum=0;
        unsigned pair=0, high=0;
    } a,b;
    const auto outside=[&](int x,int y) {
        if(x<0 || y<0) return 0;
        const int i=y*w+x;
        const auto t=TileNeighbours::load(n,i,w,x,y);
        if(!tile_bit(map,y/16*cols+x/16)) return n[i]-t.spatial();
        return n[i]-t.relative_to(TileNeighbours::load(ref,i,w,x,y)).temporal(ref[i],1023);
    };
    for(int j=0;j<dx;++j) a.top[j]=b.top[j]=outside(x0+j,y0-1);
    for(int y=y0;y<y0+dy;++y) {
        a.left=b.left=outside(x0-1,y);
        const int base=y*w+x0;
        const auto visit=[&]<bool temporal>(Cost& c,int j,TileNeighbours native) {
            const int x=x0+j,i=base+j;
            const auto t=temporal ? native.relative_to(TileNeighbours::load(ref,i,w,x,y)) : native;
            const int pred=temporal ? t.temporal(ref[i],1023) : t.spatial();
            const int error=n[i]-pred, le=c.left, te=c.top[j];
            c.left=c.top[j]=error;
            if(j&1) {
                c.sum+=pair_price(model.pairs[c.pair],c.high|unsigned(error!=0));
                if(!error) return;
            }
            int key=365+int(x!=0)+2*int(y!=0);
            if(x && y) {
                const int dr=x+1<w ? n[i-w+1]-(temporal?int(ref[i-w+1]):0) : t.above;
                key=81*diagonal(dr-t.above)+9*axial(t.above-t.diagonal)+axial(t.diagonal-t.left);
            }
            const unsigned order=std::bit_width(unsigned(std::max(std::abs(le),std::abs(te))));
            const unsigned id=magnitude_codec::key(0,std::abs(key),std::min(8u,order));
            if(!(j&1)) {
                c.high=unsigned(error!=0)<<1;
                c.pair=id;
                if(j+1==dx) c.sum+=pair_price(model.pairs[id],c.high);
                if(!error) return;
            }
            const int m=std::abs(error);
            c.sum+=model.prices->price_at(id,m);
            if(m<=std::min(pred,1023-pred)) {
                const auto o=sign_context((le>0)-(le<0),(te>0)-(te<0),key);
                const bool invert=(key<0)!=(o==0);
                c.sum+=price(model.sign_probabilities[9*std::abs(key)+o],(error<0)!=invert);
            }
        };
        for(int j=0;j<dx;++j) {
            const auto native=TileNeighbours::load(n,base+j,w,x0+j,y);
            visit.template operator()<false>(a,j,native);
            visit.template operator()<true>(b,j,native);
        }
    }
#if VHENG_SENSORS
    const int original_a=tile_cost(model,n,ref,map,area,false);
    const int original_b=tile_cost(model,n,ref,map,area,true);
    if(a.sum!=original_a || b.sum!=original_b) throw std::logic_error("Refinement cost mismatch");
#endif
    return a.sum-b.sum;
}
}
