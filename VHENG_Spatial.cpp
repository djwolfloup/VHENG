#include "VHENG_Spatial.hpp"
#include "detail/spatial/QuarterMotion.hpp"
#include "detail/spatial/CoarseScore.hpp"
#include "detail/spatial/TilePrice.hpp"
#include "detail/spatial/Values.hpp"
#include "detail/spatial/MagnitudeWrite.hpp"
#include "detail/spatial/Source.hpp"
#include "detail/spatial/ProcessorCapacity.hpp"
#include <winioctl.h>
#include <deque>
#include <fstream>
#include <future>
#include <semaphore>
#include <bit>
#include <optional>
#include <atomic>
#include <chrono>
#include <sstream>
#include "detail/spatial/GpuScore.hpp"

namespace vheng70 {
namespace {
using namespace spatial70;
static_assert(std::endian::native == std::endian::little);
#include "detail/spatial/Operation.inc"

// Archive framing. A group owns its packets until publication in source order.

// Field widths are fixed by the grammar or derived from two-bit selectors.
void number(std::ostream& o, uint64_t value, unsigned bytes = 4) {
    o.write(reinterpret_cast<const char*>(&value), bytes);
}

bool has_regular_metadata(const std::vector<Frame>& frames) {
    const auto& first = frames.front();
    auto pts = first.pts;
    for (size_t i = 1; i < frames.size(); ++i) {
        const auto& frame = frames[i];
        if (!advance_timestamp(pts, first.duration) || frame.pts != pts || frame.duration != first.duration ||
            frame.metadata != first.metadata)
            return false;
    }
    return true;
}

// The header owns one copy of the metadata, motion field and tile maps.
// Lengths and selectors refer to the final packets in frame and plane order.
struct FrameHeader {
    Bytes data;
    void append(const void* p, size_t n) {
        const auto* bytes = static_cast<const uint8_t*>(p);
        data.insert(data.end(), bytes, bytes + n);
    }
    void metadata(const Frame& frame, bool first, bool regular) {
        if (first) data.push_back(regular);
        else if (regular) return;
        append(&frame.pts, sizeof frame.pts);
        append(&frame.duration, sizeof frame.duration);
        append(frame.metadata.data(), frame.metadata.size() * sizeof(uint32_t));
    }
    void length(size_t n) {
        require(n <= UINT32_MAX, "Packet too large");
        data.reserve(data.size() + sizeof(uint32_t) + n);
        const auto value = uint32_t(n);
        append(&value, sizeof value);
    }
    void blob(const Bytes& packet) {
        length(packet.size());
        append(packet.data(), packet.size());
    }
    void map(const Bytes& tiles, Shape shape, MapPlan plan) {
        length(plan.bytes);
#if VHENG_SENSORS
        const auto start = data.size();
#endif
        append_map(data, tiles, shape, plan);
#if VHENG_SENSORS
        require(data.size() - start == plan.bytes, "Tile map size mismatch");
#endif
    }
};

struct EncodedGroup {
    const Layout& layout;
    std::vector<FrameHeader> headers;
    std::vector<ValuePacket> values;
    std::vector<Bytes> padding;
    Bytes magnitude_header;
    std::optional<unsigned> storage_mode;

    EncodedGroup(size_t count, const Layout& layout)
        : layout(layout), headers(count), values(count * layout.task_count()) {}
    ValuePacket* frame_values(size_t frame) { return values.data() + frame * layout.task_count(); }
    void store_padding(size_t frame, size_t plane, Bytes& high) {
        if (high.empty()) return;
        const size_t channels = layout.planes.size();
        if (padding.empty()) padding.resize(headers.size() * channels);
        padding[frame * channels + plane] = std::move(high);
    }
    void publish(std::ostream& out) const {
        const size_t roles = layout.value_roles(!padding.empty());
        const auto prefix = selector_bytes(roles);
        std::array<size_t, PacketWidths{}.size()> largest{};
        uint64_t length = prefix + storage_mode.has_value()+magnitude_header.size();
        auto visit_frame = [&](size_t frame, auto visit) {
            const auto* packets = values.data() + frame * layout.task_count();
            layout.visit_tasks(!padding.empty(), [&](size_t task, size_t plane, size_t role, bool high) {
                visit(role, packets[task].zeros);
                visit(role + 1, packets[task].errors);
                if (high) visit(role + 2, padding[frame * layout.planes.size() + plane]);
            });
        };
        for (size_t i = 0; i < headers.size(); ++i) {
            length += headers[i].data.size();
            visit_frame(i, [&](size_t r, const Bytes& payload) {
                largest[r] = std::max(largest[r], payload.size());
                length += payload.size();
            });
        }
        PacketWidths widths{};
        uint64_t selectors = 0;
        for (size_t r = 0; r < roles; ++r) {
            require(largest[r] <= UINT32_MAX, "Packet too large");
            widths[r] = std::max(1u, (std::bit_width(uint32_t(largest[r])) + 7u) / 8u);
            selectors |= uint64_t(widths[r] - 1) << (2 * r);
            length += widths[r] * (headers.size() - (r + 1 == roles));
        }
        number(out, length, 8);
        if (storage_mode) number(out, *storage_mode, 1);
        number(out, selectors, prefix);
        if(!magnitude_header.empty())out.write(reinterpret_cast<const char*>(magnitude_header.data()),magnitude_header.size());
        for (size_t i = 0; i < headers.size(); ++i) {
            const auto& header = headers[i].data;
            if (!header.empty()) out.write(reinterpret_cast<const char*>(header.data()), header.size());
            visit_frame(i, [&](size_t r, const Bytes& payload) {
                if (i + 1 != headers.size() || r + 1 != roles) number(out, payload.size(), widths[r]);
                if (!payload.empty()) out.write(reinterpret_cast<const char*>(payload.data()), payload.size());
            });
        }
    }
};

// Frame preparation and reference selection.

// Ingest has already separated and aligned the channels. A plane is
// transferred to the worker that will own its reference for the next frame.
template <unsigned depth> Plane<depth> take_samples(Frame& frame, size_t c, Bytes& high) {
    if constexpr (depth == 8) {
        if (frame.words.empty()) return std::move(frame.bytes[c]);
        // The group was proved to consist entirely of shifted bytes.
        auto words = std::move(frame.words[c]);
        Plane<8> plane(words.size());
        for (size_t i = 0; i < plane.size(); ++i) plane[i] = uint8_t(words[i] >> 2);
        return plane;
    } else {
        auto plane = std::move(frame.words[c]);
        if constexpr (depth == 10) {
            // Clean blocks need no writes. Preserve all six storage bits, including
            // those in a final short block, when the input contains padding.
            constexpr size_t block = 32;
            for (size_t begin = 0; begin < plane.size(); begin += block) {
                const size_t end = std::min(begin + block, plane.size());
                uint16_t combined = 0;
                for (size_t i = begin; i < end; ++i) combined |= plane[i];
                if (combined <= 1023) continue;
                if (high.empty()) high.resize(plane.size());
                for (size_t i = begin; i < end; ++i) {
                    high[i] = uint8_t(plane[i] >> 10);
                    plane[i] &= 1023;
                }
            }
        }
        return plane;
    }
}

struct Motion {
    unsigned mode = spatial_mode;
    Bytes field;
    MapPlan wire_tiles{};
    Bytes tiles;
};

template <unsigned depth>
std::vector<ValueModels<depth>> primary_models(const Layout& layout, bool price_next, unsigned palette_size = 0) {
    const auto use = layout.primary_model();
    std::vector<ValueModels<depth>> models;
    models.reserve(layout.primary_count);
    for (size_t r = 0; r < layout.primary_count; ++r) models.emplace_back(use, price_next, palette_size);
    return models;
}

template <unsigned depth> struct Session {
    using Samples = Plane<depth>;
    using Models = ValueModels<depth>;
    std::vector<Models> luma;
    std::vector<Models> secondary;
    std::array<Samples, Layout::max_planes> previous;

    // Only the coordinator starts a new search, after all regions finish using this reference.
    const Shape shape;
    const Region top_left;
    Grid grid;
    size_t stationary_field_bytes = 0;
    Samples warped;
    std::vector<int> costs;
    std::unique_ptr<gpu::Lane> scorer;

    ScoredTiles stationary_scores(const Samples& current, const Samples& prior) {
        if (!scorer) {
            spatial_costs<depth>(current, shape, costs);
            return score_tiles<depth>(current, prior, shape, costs);
        }
        ScoredTiles tiles{Bytes(shape.map_bytes())};
        costs.resize(shape.tile_count());
#if VHENG_SENSORS
        std::vector<int> control;
        spatial_costs<depth>(current, shape, control);
        const auto expected = score_tiles<depth>(current, prior, shape, control);
#endif
        unsigned id = 0;
        for (int y = 0; y < shape.h; y += 16)
            for (int x = 0; x < shape.w; x += 16, ++id) {
                const auto [spatial, temporal] = scorer->values[id];
                const int cols = std::min(16, shape.w-x), rows = std::min(16, shape.h-y);
                costs[id] = spatial;
#if VHENG_SENSORS
                const int limit = control[id] - 16 * cols * rows, pos = y * shape.w + x;
                const coarse::Tile<depth> tile{current.data()+pos, prior.data()+pos,
                    coarse::prices<depth>().data(), shape.w, rows};
                const int actual = limit < 0 ? -1 : x && y && cols == 16 ?
                    coarse::selected<depth>().temporal(tile,limit) :
                    tile.template scalar<true,false>(limit,x,y,cols);
                require(control[id] == spatial && actual == temporal, "D3D11 score mismatch");
#endif
                if (temporal >= 0) tiles.consider<true>(id, cols * rows, spatial - temporal);
            }
#if VHENG_SENSORS
        require(tiles.gain == expected.gain && tiles.map == expected.map && tiles.close == expected.close,
                "D3D11 tile decision mismatch");
        std::fprintf(stderr, "[VHENG] D3D11 verified %u tiles\n", id);
#endif
        return tiles;
    }

    const Samples& reference(unsigned mode) const {
        return mode == warped_mode && !warped.empty() ? warped : previous[0];
    }

    Session(const Layout& layout, bool price_next)
        : luma(primary_models<depth>(layout, price_next)), shape(layout.planes.front()), top_left(layout.regions[0]),
          grid(shape.w, shape.h) {
        if (price_next) scorer = gpu::Lane::create(shape.w, shape.h, depth, coarse::prices<depth>().data());
        const size_t count = layout.task_count() - layout.primary_count;
        secondary.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const auto& plane = layout.planes[layout.plane_for_task(layout.primary_count+i)];
            secondary.emplace_back(ModelUse::secondary).configure_secondary(plane.h == shape.h && plane.w < shape.w,plane.w==shape.w && plane.h==shape.h);
        }
        if constexpr (depth == 8) {
            if (layout.revision == ten_revision) {
                for (auto& model : luma) model.shifted_bytes = true;
                for (auto& model : secondary) model.shifted_bytes = true;
            }
        }
    }

    const Models& pricing(const PriceTile& tile) const {
        // For an undivided plane both comparisons are always false.
        const size_t region = 2 * (tile.y0 >= top_left.end_row) + (tile.x0 >= top_left.width);
        return luma[region];
    }
    struct Finalist {
        Motion motion;
        std::vector<unsigned> close;
        int64_t gain = 0, signaling = 0;
    };
    static bool predictions_differ(const Samples& n, const PriceTile& area, const Samples& a, bool at,
                                   const Samples& b, bool bt) {
        for (int y = area.y0; y < area.y0 + area.dy; ++y) {
            for (int x = area.x0; x < area.x0 + area.dx; ++x) {
                const int w = area.w;
                const int i = y * w + x;
                const auto native = TileNeighbours::load(n, i, w, x, y);
                auto value = [&](const Samples& ref, bool temporal) {
                    if (!temporal) return native.spatial();
                    const auto taps = native.relative_to(TileNeighbours::load(ref, i, w, x, y));
                    return taps.temporal(ref[i], (1 << depth) - 1);
                };
                if (value(a, at) != value(b, bt)) return true;
            }
        }
        return false;
    }
    bool prefer_second(const Samples& n, const Finalist& best, const Finalist& second) const {
        const auto& a = best.motion;
        const auto& b = second.motion;
        const auto& ar = reference(a.mode);
        const auto& br = reference(b.mode);
        int64_t delta = (second.signaling - best.signaling) * 32768;
        for (int id = 0; id < shape.tile_count(); ++id) {
            const bool at = a.mode && tile_bit(a.tiles, id);
            const bool bt = b.mode && tile_bit(b.tiles, id);
            if (!at && !bt) continue;
            const PriceTile area(shape, id);
            if (!predictions_differ(n, area, ar, at, br, bt)) continue;
            const auto& model = pricing(area);
#if VHENG_SENSORS
            if constexpr(depth==10) final143+=area.dx*area.dy;
#endif
            delta += tile_cost(model, n, br, b.tiles, area, bt) -
                     tile_cost(model, n, ar, a.tiles, area, at);
        }
        return delta < 0;
    }
    void refine(const Samples& n, Finalist& winner) const {
        if (winner.close.empty()) return;
        auto& m = winner.motion;
        const auto& ref = reference(m.mode);
        // Price predictions against the original map. Only the run costs
        // depend on flips already accepted in this pass.
        Bytes selected = m.tiles;
        for (unsigned id : winner.close) {
            const bool temporal = tile_bit(m.tiles, id);
            const PriceTile area(shape, id);
            const auto& model = pricing(area);
            int gain;
            if constexpr(depth==10) {
#if VHENG_SENSORS
                ++close143;
                pixels143+=area.dx*area.dy;
                halo143+=(area.x0?area.dy:0)+(area.y0?area.dx:0);
                corner143+=area.x0 && area.y0;
                partial143+=area.dx!=16 || area.dy!=16;
#endif
                gain=refinement_gain(model,n,ref,m.tiles,area);
            } else {
                gain=tile_cost(model,n,ref,m.tiles,area,false)-tile_cost(model,n,ref,m.tiles,area,true);
            }
            const auto delta = flip_bits(selected, id, shape.cols, m.wire_tiles.tag);
            if ((temporal ? -gain : gain) > 4096LL * delta) selected[id / 8] ^= 1u << (id % 8);
        }
        if (selected != m.tiles) {
            m.wire_tiles = measure_map(selected, shape);
            m.tiles = std::move(selected);
        }
    }

#if VHENG_SENSORS
    bool contested=false, changed=false;
    mutable unsigned long long close143=0,pixels143=0,halo143=0,corner143=0,partial143=0,final143=0;
#endif
    Motion choose(const Samples& current, MotionRows& pool) {
        const int w = shape.w, h = shape.h;
        const auto& prior = previous[0];
        // Post one plane per frame. Grid search overlaps the GPU and runs exactly once.
        if (scorer) {
            try { scorer->post(current.data()); }
            catch (gpu::Unavailable&) { scorer.reset(); }
        }
        if (prior.empty()) return {};

#if VHENG_SENSORS
        contested=changed=false; grid.warp_cycles=grid.warp_ticks=0;
        close143=pixels143=halo143=corner143=partial143=final143=0;
#endif
        grid.search(prior, current, w, h, pool);
        if (scorer) {
            try { scorer->collect(); }
            catch (gpu::Unavailable&) { scorer.reset(); }
        }
        constexpr int64_t cost_per_byte = 2048;
        auto score = [&](unsigned mode, size_t field_bytes) {
            Finalist f;
            auto& m = f.motion;
            m.mode = mode;
            auto tiles = mode == previous_mode ? stationary_scores(current, prior)
                                                : score_tiles<depth>(current, reference(mode), shape, costs);
            m.wire_tiles = measure_map(tiles.map, shape);
            f.signaling = int64_t(m.wire_tiles.bytes + 4 + field_bytes);
            f.gain = tiles.gain - cost_per_byte * f.signaling;
            m.tiles = std::move(tiles.map);
            f.close = std::move(tiles.close);
            return f;
        };
        Finalist spatial;
        auto stationary = score(previous_mode, 0);

        // Strict comparisons retain spatial, stationary, then search on ties.
        Finalist *best = &spatial, *second = &stationary;
        if (second->gain > best->gain) std::swap(best, second);
        Finalist searched;
        const bool moved = std::any_of(grid.v.begin(), grid.v.end(), [](Vec v) { return v.x || v.y; });
        quarter::Field fractional_field;
        auto publish=[&](Motion& m){
            // A spatial tile is unshifted in the decoder's reference, even at a temporal seam.
            for(int i=0;i<shape.tile_count();++i)if(!tile_bit(m.tiles,i) && (fractional_field[i].x||fractional_field[i].y)){
                const int x=i%shape.cols*16,y=i/shape.cols*16;
                for(int row=y;row<std::min(h,y+16);++row){
                    const int p=row*w+x;
                    std::copy_n(prior.data()+p,std::min(16,w-x),warped.data()+p);
                }
            }
            return quarter::Packet<quarter::Video>::serialize(fractional_field,m.tiles,shape);
        };
        if (moved) {
            if constexpr(depth==8 || depth==10){
                warped.resize(prior.size());
                fractional_field=quarter::search<depth>(shape,{},prior,current,quarter::Video{grid},pool,warped.data());
            }else grid.warp(pool, prior, w, h, warped);
            searched = score(warped_mode, grid_estimate(w, h, grid.v) + 4);
            if (searched.gain > second->gain) {
                second = &searched;
                if (second->gain > best->gain) std::swap(best, second);
            }
        }
        if (best->gain - second->gain <= int64_t(w) * h) {
            // An identical search loses to stationary on signaling. It still
            // displaces spatial from second place if its net gain is positive.
            if (!moved && stationary.gain > 0 && !stationary_field_bytes)
                stationary_field_bytes = grid_estimate(w, h) + 4;
            const bool displaced = !moved && stationary.gain > cost_per_byte * int64_t(stationary_field_bytes);

#if VHENG_SENSORS
        contested=!displaced && (best==&searched || second==&searched);
#endif
            if constexpr (depth==8) {
                // Price the actual quarter-pixel reconstruction in a close warped contest.
                // Both finalists must carry their final maps. Publish the winning field once.
                if (!displaced && (best==&searched || second==&searched)) {
                    for(auto* finalist : {best,second}){
                        auto& m=finalist->motion;
                        if(!m.mode) continue;
                        refine(current,*finalist);
                        finalist->signaling=int64_t(m.wire_tiles.bytes)+4;
                        if(m.mode==warped_mode){
                            m.field=publish(m);
                            finalist->signaling+=int64_t(m.field.size())+4;
                        }
                    }

#if VHENG_SENSORS
                    auto initial=best;
#endif
                    if(prefer_second(current,*best,*second)) best=second;

#if VHENG_SENSORS
                    changed=best!=initial;
#endif
                    return std::move(best->motion);
                }
            }

#if VHENG_SENSORS
            auto initial=best;
#endif
            if (!displaced && prefer_second(current, *best, *second)) best = second;

#if VHENG_SENSORS
            changed=contested && best!=initial;
#endif
        }
        refine(current, *best);
        auto& m = best->motion;
        if (m.mode == warped_mode){
            if constexpr(depth==8 || depth==10)m.field=publish(m);
            else m.field=quarter::Packet<quarter::Video>::encode<depth>({grid},pool,m.tiles,shape,prior,current,warped);
        }
        return std::move(m);
    }
};

// A secondary job owns its result until the coordinator collects it in plane order.
// Each secondary worker writes its own packet slot. The coordinator retains
// ownership of the header and appends the selected maps in component order.
struct SecondaryMap {
    Bytes tiles;
    MapPlan plan{};
};

template <unsigned depth>
SecondaryMap select_secondary_map(const Plane<depth>& plane, const Plane<depth>& prior, Shape shape) {
    if (prior.empty()) return {};
    auto score = score_tiles<depth, false>(plane, prior, shape);
    if (score.gain <= 0) return {};
    const auto plan = measure_map(score.map, shape);
    if (score.gain <= 2048 * int64_t(plan.bytes + 4)) return {};
    return {std::move(score.map), plan};
}

// Compare complete opening planes. Only a strict win replaces both packets and histories.
struct TailPlan {
    unsigned b=0,level=0,row=0;
    static std::pair<unsigned,unsigned> split(unsigned x,unsigned bits){
        unsigned shift=std::max(0,int(std::bit_width(x))-1-int(bits));
        return {(shift<<bits)+(x>>shift),shift};
    }
    void fit(const std::vector<uint64_t>& counts,const Operation& op){
        using namespace magnitude_codec;
        // Cache the same double expression for frequent counts. One immutable
        // price table per process, shared by all active groups.
        static const auto prices=[](){
            std::array<double,16385> p{};
            for(unsigned i=1;i<p.size();++i)p[i]=20.-std::log2(double(i));
            return p;
        }();
        double best=1e99;
        for(unsigned v=0;v<=4;v++){
            Histogram h{};uint64_t raw=0;
            for(unsigned x=1;x<counts.size();x++)if(counts[x]){
                auto [i,s]=split(x,v);h[i]+=counts[x];raw+=s*counts[x];
            }
            std::vector<unsigned> used;
            for(unsigned i=1;i<256;i++)if(h[i])used.push_back(i);
            for(unsigned l=0;l<128;l++){
                op.check_encoding();
                for(unsigned r=0;r<rows;r++){
                    auto p=weights(l,r,true);double cost=double(raw);
                    // Frequencies cannot exceed 2^20. Terms are nonnegative
                    // and the first minimum wins, including on an exact tie.
                    for(unsigned i:used){
                        unsigned f=word(p+4*i);
                        cost+=h[i]*(f<prices.size()?prices[f]:20.-std::log2(double(f)));
                        if(cost>=best)break;
                    }
                    if(cost<best){best=cost;b=v;level=l;row=r;}
                }
            }
        }
    }
};

// Only the selected opening raster contributes. Final archive fitting stays independent.
std::unique_ptr<TenPrices> ten_prices(const magnitude_codec::Journal& journal,Operation& op){
    namespace mc=magnitude_codec;
    auto fit=std::make_unique<mc::Encoder>();
    const unsigned level=fit->select_wide<true>(journal).front();
    auto table=std::make_unique<TenPrices>();
    table->prepare(level,fit->ids.data(),true);
    TailPlan tail;
    if(journal.maximum>=255)tail.fit(journal.exceptional,op);
    else {tail.b=4;tail.level=level;tail.row=fit->ids[0];}
    const auto* row=mc::weights(tail.level,tail.row,true);
    for(unsigned m=255;m<=1023;m++){
        const auto [token,shift]=TailPlan::split(m-254,tail.b);
        table->extension[m-255]=int(std::lround(4096*(mc::precision+shift-std::log2(double(mc::word(row+4*token))))));
    }
#if VHENG_SENSORS
    uint64_t count=0,exceptions=0;
    for(unsigned i=0;i<mc::keys/3;i++){
        const auto* weights=mc::weights(level,fit->ids[i],true);
        for(unsigned m=1;m<=255;m++){
            count+=journal.frequency(i,m);
            int expected=int(std::lround(4096*(20.-std::log2(double(mc::word(weights+4*m))))));
            if(table->cost[table->ids[i]][m]!=expected)throw std::logic_error("Bad opening price");
        }
        exceptions+=journal.frequency(i,255);
    }
    for(unsigned x=1;x<=769;x++){
        auto [token,shift]=TailPlan::split(x,tail.b);
        if(!token||token>255||((token-(shift<<tail.b))<<shift)+(x&((1u<<shift)-1))!=x)
            throw std::logic_error("Bad price extension");
        if(table->price_at(0,x+254)!=table->cost[table->ids[0]][255]+table->extension[x-1])
            throw std::logic_error("Bad escape price");
    }
    std::fprintf(stderr,"[125] %u %llu %llu %u %u %u %u\n",level,(unsigned long long)count,(unsigned long long)exceptions,journal.maximum,tail.b,tail.level,tail.row);
#endif
    return table;
}

void finish_wide(EncodedGroup& output, magnitude_codec::Journal& journal, const Layout& layout,
                 bool gray,Operation& op){

#if VHENG_SENSORS
    journal.report();
#endif
    namespace mc=magnitude_codec;
    auto encoder=std::make_unique<mc::Encoder>();
    auto header=encoder->select_wide(journal,gray);
    const bool extended=journal.maximum>255;
    header.push_back(uint8_t(extended));
    TailPlan plan;
    if(extended){
        plan.fit(journal.exceptional,op);
        header.push_back(uint8_t(plan.b));header.push_back(uint8_t(plan.level));header.push_back(uint8_t(plan.row));
        encoder->extension=std::make_unique<mc::EncodingRow>();
        mc::prepare_row(*encoder->extension,plan.level,plan.row,true);
    }
    if(gray){
        auto& first=output.headers.front().data;
        first.insert(first.end(),header.begin(),header.end());
    }else output.magnitude_header=std::move(header);
    Bytes low;
    for(size_t i=0;i<output.values.size();i++){
        op.check_encoding();
        auto rec=journal.take(i);
        auto& dst=output.values[i].errors;
        low.clear();
        if(extended){
            unsigned acc=0,bits=0;
            for(size_t k=0;k<rec.size();k++)if(rec[k].m==255){
                unsigned x=1;
                if(k+1<rec.size()&&rec[k+1].hi==255){
                    auto e=rec[k+1];x=e.lo+256u*e.m-254;
                }else throw std::logic_error("Missing extension record");
                auto [token,s]=TailPlan::split(x,plan.b);
                rec[++k]={255,255,uint8_t(token)};
                acc|=(x&((1u<<s)-1))<<bits;bits+=s;
                while(bits>=8){low.push_back(uint8_t(acc));bits-=8;acc>>=8;}
            }
            if(bits)low.push_back(uint8_t(acc));
        }
        else if(journal.maximum==255)std::erase_if(rec,[](auto r){return r.hi==255;});
        encoder->pack(dst,rec,i%layout.task_count()>=layout.primary_count,!gray && layout.revision==ten_revision && layout.regions[i%layout.task_count()].width%16==0);
        if(extended){
            if(low.size()>UINT32_MAX)throw std::runtime_error("Extension length");
            dst.insert(dst.end(),low.begin(),low.end());
            for(int j=0;j<4;j++)dst.push_back(uint8_t(low.size()>>(8*j)));
        }
    }
}


// Compare the actual zero and sign packets. The first scale already owns
// the journal slots. Only a winning alternative replaces their records.
void resolve_opening_scale(const Layout& layout, Session<10>& session, magnitude_codec::Journal& journal,
                           ValuePacket* packets, const auto& code_primary) {
    auto alternative = primary_models<10>(layout, false);
    std::array<std::vector<magnitude_codec::Record>, quadrants> records;
    std::array<ValuePacket, quadrants> trial;
    for (size_t r=0; r<layout.primary_count; ++r) {
        alternative[r].relative_steps = true;
        alternative[r].collection = {nullptr, &records[r], 0};
    }
    code_primary(alternative, trial.data());
    size_t normal=0, relative=0;
    for (size_t r=0; r<layout.primary_count; ++r) {
        normal += packets[r].size();
        relative += trial[r].size();
    }
    if (relative >= normal) return;
    for (size_t r=0; r<layout.primary_count; ++r) {
        journal.swap_block(r,records[r]);
        alternative[r].collection = journal.bind(r,0);
        packets[r] = std::move(trial[r]);
    }
    session.luma = std::move(alternative);
}

// Group encoders and stream-level dispatch.

template <unsigned depth>
EncodedGroup encode_group(std::vector<Frame> batch, const Layout& layout, MotionRows& pool, Operation& op) {
    const auto& shapes = layout.planes;
    const auto& primary = shapes.front();
    Session<depth> session(layout, batch.size() > 1);
    ErrorHelper<depth> helper(pool.budget);
    EncodedGroup output(batch.size(), layout);
    magnitude_codec::Journal journal(output.values.size(),layout.planes,batch.size(),depth!=8);
    // A fourth plane shares the third key range, with private counts until join.
    std::vector<magnitude_codec::Histogram> fourth(depth==8 && shapes.size()>3?magnitude_codec::keys:0);
    std::unique_ptr<std::conditional_t<depth==10,TenPrices,LumaPrices>> prices;
    const bool regular = has_regular_metadata(batch);
    for (size_t i = 0; i < batch.size(); ++i) {
        op.check_encoding();
        auto& frame = batch[i];
        auto& header = output.headers[i];
        auto* packets = output.frame_values(i);
        {
            size_t start=i*layout.task_count();
            for(size_t r=0;r<layout.primary_count;r++)
                session.luma[r].collection=journal.bind(start+r,0);
            for(size_t task=layout.primary_count;task<layout.task_count();++task){
                const size_t c=layout.plane_for_task(task);
                auto sink=journal.bind(start+task,unsigned(c));
                if(c==3)sink.hist=fourth.data();
                session.secondary[task-layout.primary_count].collection=sink;
            }
        }
        const bool first = i == 0;
        const bool price_next = i + 1 < batch.size();

        // Jobs finish before their borrowed planes and padding buffers leave scope, even on failure.
        std::array<Bytes, Layout::max_planes> high;
        std::array<std::future<SecondaryMap>, Layout::max_planes - 1> jobs;
        for (size_t c = 1; c < shapes.size(); ++c) {
            auto permit = pool.budget.try_take();
            const auto policy = permit ? std::launch::async : std::launch::deferred;
            jobs[c - 1] = std::async(policy, [&, c, permit = std::move(permit)]() mutable {
                auto active = std::move(permit);
                auto plane = take_samples<depth>(frame, c, high[c]);
                auto& prior = session.previous[c];
                auto map = select_secondary_map<depth>(plane, prior, shapes[c]);
                // A plane owns one map, temporal reference and histogram.
                for(size_t task=layout.first_task(c);task<=layout.task_for_plane(c);++task){
                    auto& model=session.secondary[task-layout.primary_count];
                    const auto region=layout.regions[task];
                    if constexpr(depth<16){
                        if(model.secondary_map) packets[task]=encode_secondary<true>(plane,shapes[c],model,prior,map.tiles,region);
                        else packets[task]=encode_secondary(plane,shapes[c],model,prior,map.tiles,region);
                    } else packets[task]=encode_secondary(plane,shapes[c],model,prior,map.tiles,region);
                }
                prior = std::move(plane);
                return map;
            });
        }

        auto current = take_samples<depth>(frame, 0, high[0]);
        const auto motion = session.choose(current, pool);

#if VHENG_SENSORS
        if constexpr(depth==10)if(!first){
            const bool moved=std::any_of(session.grid.v.begin(),session.grid.v.end(),[](Vec v){return v.x||v.y;});
            std::fprintf(stderr,"[143] %llu %llu %llu %llu %llu %llu\n",session.close143,session.pixels143,
                session.halo143,session.corner143,session.partial143,session.final143);
            const bool won=motion.mode==warped_mode;
            unsigned selected=0;
            if(won)for(int j=0;j<primary.tile_count();++j)selected+=tile_bit(motion.tiles,j);
            LARGE_INTEGER hz; QueryPerformanceFrequency(&hz);
            std::fprintf(stderr,"[131] %d %d %d %d %d %u %llu %llu %lld %zu\n",int(moved),int(won),int(session.contested),int(session.changed),primary.tile_count(),selected,session.grid.warp_cycles,session.grid.warp_ticks,hz.QuadPart,motion.field.size());
        }
#endif
        std::array<MotionRows::Retry<SecondaryMap>, Layout::max_planes - 1> retries;
        // Retry only after the first luma batch is queued. Ten-bit opening
        // scale trials can drain and restart the helper in the same frame.
        bool offered = false;
        const auto offer_secondary = [&] {
            if (offered) return;
            offered = true;
            for (size_t c = 1; c < shapes.size(); ++c) retries[c-1].offer(pool, jobs[c-1]);
        };
        header.data.push_back(uint8_t(motion.mode | (first ? 128 : 0)));
        header.metadata(frame, first, regular);
        if (motion.mode == warped_mode) header.blob(motion.field);
        if (motion.mode) header.map(motion.tiles, primary, motion.wire_tiles);

        const auto& ref = session.reference(motion.mode);
        const auto code_primary = [&](auto& models, ValuePacket* dest) {
            encode_primary<false, depth>(current, primary, layout.primary_regions(), models, ref, motion.tiles,
                                         helper, dest, price_next, (1 << depth) - 1, offer_secondary);
        };
        code_primary(session.luma, packets);
        if constexpr (depth == 10)
            if (first) resolve_opening_scale(layout,session,journal,packets,code_primary);
        session.previous[0] = std::move(current);

        for (size_t c = 1; c < shapes.size(); ++c) {
            retries[c-1].join();
            auto secondary = jobs[c - 1].get();
            if (secondary.tiles.empty()) continue;
            header.data.front() |= chroma_flag(c);
            header.map(secondary.tiles, shapes[c], secondary.plan);
        }
        if constexpr (depth == 10) {
            for (size_t c = 0; c < shapes.size(); ++c) output.store_padding(i, c, high[c]);
        }
        if constexpr(depth==8)journal.commit((i+1)*layout.task_count());
        else journal.collect((i+1)*layout.task_count());
        if constexpr(depth==10) if(first && price_next){
            prices=ten_prices(journal,op);
            for(auto& model:session.luma)model.prices=prices.get();
        }
        if constexpr(depth==8) if(first && price_next){
            auto fit=std::make_unique<magnitude_codec::Encoder>();
            const auto level=fit->select<true>(journal.hist.data()).front();
            prices=std::make_unique<LumaPrices>();
            prices->prepare(level,fit->ids.data());
            for(auto& model:session.luma)model.prices=prices.get();
        }
        op.frame_done();
    }
    if constexpr(depth==8){
        op.check_encoding();
        for(size_t i=2*magnitude_codec::keys/3;i<fourth.size();i++)
            for(unsigned m=1;m<=255;m++)journal.hist[i][m]+=fourth[i][m];
        auto encoder=std::make_unique<magnitude_codec::Encoder>();
        output.magnitude_header=encoder->select(journal.hist.data());
        for(size_t i=0;i<output.values.size();i++){
            op.check_encoding();
            auto evidence=journal.take(i);
            encoder->pack(output.values[i].errors,evidence,i%layout.task_count()>=layout.primary_count,layout.regions[i%layout.task_count()].width%16==0);
        }
    }
    if constexpr(depth!=8)finish_wide(output,journal,layout,false,op);
    if constexpr (depth == 10)
        output.storage_mode = unsigned(!output.padding.empty()) | (session.luma[0].relative_steps ? 4u : 0u);
    return output;
}

// A single off-lattice word (including any upper bit) requires native ten-bit prediction.
EncodedGroup encode_ten(std::vector<Frame> group, const Layout& layout, MotionRows& pool, Operation& op) {
    for (const auto& frame : group) {
        op.check_encoding();
        for (const auto& plane : frame.words) {
            if (std::any_of(plane.begin(), plane.end(), [](uint16_t word) { return (word & 0xfc03) != 0; }))
                return encode_group<10>(std::move(group), layout, pool, op);
        }
    }
    auto encoded = encode_group<8>(std::move(group), layout, pool, op);
    encoded.storage_mode = 2;
    return encoded;
}

#include "detail/spatial/NativeGroup.inc"

auto group_encoder(std::string_view revision) {
    if (revision == depth_revision) return &encode_depth_group;
    if (revision == ten_revision) return &encode_ten;
    if (revision == word_revision) return &encode_group<16>;
    return &encode_group<8>;
}
} // namespace

std::string pixel_formats() {
    std::ostringstream list;
    const AVPixFmtDescriptor* desc = nullptr;
    while ((desc = av_pix_fmt_desc_next(desc))) {
        if (!desc->nb_components || (desc->flags & AV_PIX_FMT_FLAG_HWACCEL)) continue;
        const Layout layout(32, 32, av_pix_fmt_desc_get_id(desc));
        list << layout.name << ' ' << layout.revision << '\n';
    }
    return list.str();
}

Result compress(const fs::path& input, const fs::path& output, const RawInput& raw, const std::atomic<bool>& cancel,
                FrameDisplay* display) {
    Operation op(cancel, display);
    const auto capacity = processor_capacity();
    // Let container decoding use one group share of the available CPUs.
    VideoSource source(input, raw, capacity.threads / capacity.cores);
    Frame frame;
    require(source.next(frame), "Input contains no video frames");
    const auto& layout = *source.layout;
    Publication publication(output);
    auto& out = publication.out;
    const auto encode = group_encoder(layout.revision);
    out.write(layout.wire_revision.data(), layout.wire_revision.size());
    number(out, archive_format, 1);
    number(out, layout.width);
    number(out, layout.height);
    number(out, layout.name.size(), 1);
    out.write(layout.name.data(), layout.name.size());
    number(out, source.timebase.num);
    number(out, source.timebase.den);
    const auto count_pos = out.tellp();
    number(out, 0, 8);
    uint64_t frames = 0;
    MotionRows pool(capacity.threads);
    // Completion frees a core immediately. Only publication requires input order.
    std::counting_semaphore<> completed{0};
    size_t waiting = 0;
    std::deque<std::future<EncodedGroup>> pending;
    std::vector<Frame> group;
    auto publish = [&] {
        auto ready = op.join(pending.front());
        pending.pop_front();
        ready.publish(out);
        op.poll();
    };
    auto submit = [&] {
        pending.push_back(std::async(std::launch::async, [&, batch = std::move(group)]() mutable {
            struct Notify {
                std::counting_semaphore<>& done;
                ~Notify() { done.release(); }
            } notify{completed};
            auto coordinator = pool.budget.enter();
            return encode(std::move(batch), layout, pool, op);
        }));
        group.clear();
        // Keep the same physical-core limit on active groups. Backpressure
        // the reader if a full wave of results is waiting behind a slow group.
        if (pending.size() - waiting == capacity.cores) {
            while (!completed.try_acquire_for(std::chrono::milliseconds(50))) op.poll();
            ++waiting;
        }
        while (completed.try_acquire()) ++waiting;
        while (waiting && (waiting >= capacity.cores ||
               pending.front().wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
            publish();
            --waiting;
        }
        op.poll();
    };
    try {
        do {
            if (group.empty()) group.reserve(frames_per_group);
            group.push_back(std::move(frame));
            ++frames;
            if (group.size() == frames_per_group) submit();
            else op.poll();
        } while (source.next(frame));
        if (!group.empty()) submit();
        while (!pending.empty()) publish();
    } catch (...) {
        op.drain(pending);
        throw;
    }
    const auto frame_bytes = layout.bytes();
    require(frames <= uint64_t(INT64_MAX) / frame_bytes, "Decoded video exceeds file size limit");
    out.seekp(count_pos);
    number(out, frames, 8);
    return {frames, frames * frame_bytes, publication.finish()};
}
} // namespace vheng70
