#pragma once
#include "../../../detail/spatial/MagnitudeRead.hpp"
#include <optional>
#include <immintrin.h>
#include "../../../detail/spatial/Raster.hpp"

namespace reader_spatial70 {
using namespace spatial70;

struct LowBits{
 const magnitude_codec::DecodeTables* ext=nullptr;const uint8_t* data=nullptr;size_t size=0,used=0;
 [[gnu::noinline]] unsigned expand(magnitude_codec::Decoder& d){
  auto r=d.rows;d.rows=ext->extension.get();unsigned t=d.next(0);d.rows=r;
  unsigned b=ext->bits,s=(t>>b)?(t>>b)-1:0;
  if(s>15||used+s>size*8)throw std::runtime_error("bad low length");
  unsigned v=0;std::memcpy(&v,data+(used>>3),4);
  v=(v>>(used&7))&((1u<<s)-1);used+=s;
  return 254+((t-(s<<b))<<s)+v;
 }
};
inline constexpr auto orders=[](){std::array<uint8_t,256> a{};for(unsigned i=0;i<256;i++)a[i]=std::bit_width(i);return a;}();

struct InputPacket {
    InputBytes zeros, errors;
};

#include "Wave166.hpp"
[[gnu::noinline]] bool adjusted_label(auto& errors, Probability& p, unsigned index) {
    auto adjusted = sign_price(p, index);
    const bool bit = errors.code(adjusted, false);
    p.update(bit);
    return bit;
}

// Keep the arithmetic loop separate from packet setup for every sample depth.
template <bool first, bool indexed, bool spatial, bool scan, unsigned depth>
[[gnu::noinline]] void raster_row(Plane<depth>& native, Shape shape, ValueState<depth>& model,
        const Plane<depth>& ref, const InputBytes& tiles, auto& zero_stream,
        entropy::RangeDecoder<!first>& errors, int row, int ceiling, Region region, magnitude_codec::Decoder* magnitudes,LowBits& low) {
    auto zero = zero_stream;
    constexpr bool direct=std::is_same_v<decltype(zero),direct153::Reader>;
    unsigned pair=0;
    constexpr bool video_luma_reader = first && !indexed && depth < 16;
    constexpr bool dual_gradient = video_luma_reader && depth != 8;
    constexpr bool packed = scan || depth == 10;
    RasterRow<first, indexed, depth, dual_gradient, false, packed> raster(native, shape, region, row, model);
    auto reconstruct = [&]<bool second>(int x) __attribute__((always_inline)) {
        const size_t i = raster.start + x;
        const bool classify = !second || (pair & 1);
        const auto context = [&] {
            if constexpr (spatial || indexed)
                return sample_context<first,dual_gradient>(native,ref,i,raster.stride,x,raster.y,raster.w,
                                                   !spatial,raster.diagonal_grade,raster.axial_grade,classify);
            else return raster.predict(x,ref,tiles,classify);
        }();
        // Reuse the signed axial differences for the median endpoint selection.
        auto prediction = [&]() __attribute__((always_inline)) {
            const int l=context.dl, t=context.dt, g=t-context.dd, h=context.dd-l;
            const int endpoint=((g^(t-l))<0) ? l : t;
            const int correction=((g^h)<0) ? endpoint : l+g;
            return context.temporal ? std::clamp(ref[i]+correction,0,ceiling) : correction;
        };
        int pred = 0;
        if constexpr (!video_luma_reader) pred = prediction();
        int error=0;
        if constexpr(depth==8 && !indexed) {
            auto& above=model.signs[x];
            int sign = 0;
            if (classify) {
                const unsigned o=sign_context(raster.previous_sign,above,context.key);
                const unsigned g=std::abs(context.key);
                const unsigned k=9*g+o;
                if constexpr(!second){
                    if constexpr(direct) pair=zero.pair(k);
                    else pair=zero.pair(model.pairs[k]);
                }
                if constexpr(first) pred=prediction();
                if (second || (pair & 2)) {
                    const unsigned descriptor=magnitudes->ids[k];
                    const unsigned m=magnitudes->next(descriptor);
                    const unsigned down=pred,up=ceiling-pred;
                    if(m>std::max(down,up)) throw std::runtime_error("Magnitude outside prediction limits");
                    bool negative=m>up;
                    if(m<=down && m<=up) {
                        auto& p=model.sign_probabilities[k];
                        const bool invert=(context.key<0)!=(first && (descriptor&128));
                        negative=errors.code(p,false)!=invert;
                    }
                    sign=negative?-1:1;
                    error=sign*int(m);
                }
            } else if constexpr (first) {
                pred = prediction();
            }
            above=raster.previous_sign=sign;
        } else {


            constexpr bool reuse = depth == 10 && !second;
            unsigned cls = 0;
            if constexpr (reuse) {
                cls = raster.neighbour_class(x);
                auto address=raster.ten_pair_address(context,cls);
                if constexpr(direct) pair=zero.pair(address);
                else pair=zero.pair(model.pairs[address]);
            } else if constexpr (!second) {
                pair = zero.pair(model.pairs[raster.pair_address(x, context, pred, model.scan)]);
            }
            const bool nz = (pair & (second ? 1u : 2u)) != 0;
            typename ValueState<depth>::Entry next{};
            if constexpr (video_luma_reader) pred = prediction();
            if (nz) {
                const auto miss = raster.template nonzero<reuse>(x, pred, ceiling, context.key, cls);
                Probability* sign_probability=nullptr;
                if constexpr (packed)
                    sign_probability=&model.sign_probabilities[9*miss.context+miss.orientation];
                unsigned key=miss.context*9+(packed ? miss.order : std::min(8u,miss.order));
                unsigned m=magnitudes->next(magnitudes->ids[key]);
                if constexpr (packed) next.order = orders[m];
                if(m==255&&low.ext->extension)m=low.expand(*magnitudes);
                if(m>miss.limit())throw std::runtime_error("Magnitude exceeds prediction range");
                if constexpr (!packed) next.order=uint8_t(m<256?orders[m]:std::bit_width(m));
                unsigned e=next.order-1;
                bool negative = m > miss.up;
                if (miss.needs_sign(m)) {
                    bool bit;
                    if constexpr (packed) {
                        bit = errors.code(*sign_probability, false, 256);
                    } else {
                        auto& p = model.sign_probabilities[9 * (e * contexts + miss.context) + miss.orientation];
                        if (first && context.tie && e < prior_orders) [[unlikely]]
                            bit = adjusted_label(errors, p, (miss.context * prior_orders + e) * 2 + miss.shared());
                        else bit = errors.code(p, false);
                    }
                    negative = bit != miss.invert;
                }
                next.sign = negative ? -1 : 1;
                error = next.sign * int(m);
            }
            if constexpr (packed) model.signs[x] = raster.pack(next.order, next.sign);
            else raster.state[x] = next;
            raster.previous_sign = next.sign;
        }
#if VHENG_SENSORS
        if (pred + error < 0 || pred + error > ceiling) throw std::logic_error("Residual outside native range");
#endif
        native[i] = static_cast<Pixel<depth>>(pred + error);
    };
    {
        int x = 0;
        for (; x + 1 < raster.w; x += 2) {
            // Equal left and upper values plus neutral signs give both exact pairs
            // address 4. In mixed bands all four samples must share a spatial tile.
            if constexpr (depth == 8 && !indexed && !first && !direct) {
                if (x && raster.y && x + 3 < raster.w && !raster.previous_sign &&
                    !model.signs[x] && !model.signs[x + 2] &&
                    (spatial || ((x & 15) <= 12 && !tile_bit(tiles, raster.tile_row + x / 16)))) {
                    const size_t i = raster.start + x;
                    const auto v = native[i - 1];
                    const size_t t = i - raster.stride;
                    if (native[t - 1] == v && native[t] == v && native[t + 1] == v &&
                        native[t + 2] == v && native[t + 3] == v && zero.exact_twice(model.pairs[4])) {
                        std::fill_n(native.data() + i, 4, v);
                        std::fill_n(model.signs.data() + x, 4, 0);
                        x += 2;
                        continue;
                    }
                }
            }
            reconstruct.template operator()<false>(x);
            reconstruct.template operator()<true>(x + 1);
        }
        if (x < raster.w) {
            reconstruct.template operator()<false>(x);
            if (pair & 1) throw std::runtime_error("Invalid trailing pair bit");
        }
    }
    zero_stream = zero;
}

// The caller sizes the destination before any worker borrows it.
template <bool first, bool indexed = false, bool stationary = false, bool direct = first, unsigned depth>
void decode_rows(Plane<depth>& plane, const InputPacket& packet, Shape shape, Region region,
                 ValueState<depth>& model, const Plane<depth>& ref, const InputBytes& tiles,
                 int ceiling = (1 << depth) - 1, const magnitude_codec::DecodeTables* tables=nullptr,unsigned plane_id=0) {
    if constexpr(depth<16)if(region.width%16==0){
        if(!tables||!__builtin_cpu_supports("avx2")||!__builtin_cpu_supports("bmi2"))throw std::runtime_error("Staggered decoding needs AVX2 and BMI2");
        return wave166::restore<first,direct,depth>(plane,packet,shape,region,model,ref,tiles,ceiling,*tables,plane_id);
    }
    std::span<const uint8_t> sign(packet.errors);
    std::optional<magnitude_codec::Decoder> magnitudes;
    LowBits low;low.ext=tables;
    {
        if constexpr(depth!=8)if(tables&&tables->extension){
            if(sign.size()<45)throw std::runtime_error("Short extension");
            auto len=magnitude_codec::word(sign.data()+sign.size()-4);
            if(len>sign.size()-45)throw std::runtime_error("Extension size");
            sign=sign.first(sign.size()-4-len);low.size=len;low.data=sign.data()+sign.size();
        }
        if(!tables||sign.size()<41)throw std::runtime_error("Missing magnitude packet");
        size_t n=magnitude_codec::word(sign.data());
        if(n<5||n>sign.size()-36||(sign.size()-36-n)%4)throw std::runtime_error("Invalid magnitude packet length");
        magnitudes.emplace(*tables,plane_id,sign,n);
        sign=sign.subspan(4,n);
    }
    entropy::RangeDecoder<!first> error(sign);
    auto zero=[&](){
        if constexpr(depth<16 && direct)return direct153::Reader(packet.zeros,model.direct,(first?direct153::maps[depth==10][0]:model.secondary_map));
        else return entropy::RangeDecoder<!first>(packet.zeros);
    }();
    if ((depth==8 && !indexed) || depth == 10 || model.scan) model.signs.assign(region.width,0); else model.history.assign(region.width, {});
    // A band stays in raster order and retains the full region's causal state.
    auto rows = [&]<bool spatial>(int begin, int end) {
        auto band = [&]<bool scan>() {
            for (int y = begin; y < end; ++y)
                raster_row<first, indexed, spatial, scan>(plane, shape, model, ref, tiles, zero, error,
                                                         y, ceiling, region, &*magnitudes,low);
        };
        if constexpr (depth == 16 && first) {
            if (model.scan) band.template operator()<true>();
            else band.template operator()<false>();
        } else band.template operator()<false>();
    };
    if constexpr (!indexed) {
        if (tiles.empty()) rows.template operator()<true>(region.y,region.end_row);
        else for (int y = region.y; y < region.end_row;) {
            const int end = std::min(region.end_row, (y/16+1)*16);
            const int offset = (y/16)*shape.cols;
            int tile = region.x/16;
            const int limit = (region.x+region.width+15)/16;
            while (tile<limit && !tile_bit(tiles,offset+tile)) ++tile;
            if (tile==limit) rows.template operator()<true>(y,end);
            else rows.template operator()<false>(y,end);
            y=end;
        }
    } else rows.template operator()<!stationary>(region.y,region.end_row);
    zero.finish();
    error.finish();
    magnitudes->finish();
    if((low.used+7)/8!=low.size)throw std::runtime_error("Extension termination");
}
} // namespace reader_spatial70
