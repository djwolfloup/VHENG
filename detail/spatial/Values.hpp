#pragma once
#include "VHENG_Entropy.hpp"
#include "Priors.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <stdexcept>
#include <vector>
#include <cmath>
#include <bit>
#include <type_traits>

namespace spatial50 {
using Bytes=std::vector<uint8_t>;
using entropy::Probability;
#include "TieOdds.hpp"
// Video sample width is bound once at group dispatch. Depth maps have a separate policy.
template<unsigned depth> using Pixel=std::conditional_t<depth==8,uint8_t,uint16_t>;
template<unsigned depth> using Plane=std::vector<Pixel<depth>>;
enum class ModelUse { coding, tile_pricing };
template<unsigned orders> struct ValueModels {
    static constexpr unsigned magnitude_orders=orders;
    bool relative_steps=false;
    struct Bank {std::array<Probability,orders> exponent, suffix, sign;};
    std::vector<Probability> zero, sign;
    std::array<Bank,369> banks{};
    std::vector<std::array<Probability,6>> density;
    using FirstMagnitudeBank=std::vector<std::array<Probability,4>>;
    FirstMagnitudeBank spatial_first,temporal_first;
    // Only the video luma writer also trains pooled counts for tile scoring.
    std::vector<std::array<Probability,3>> zero_band,exponent_band;
    std::vector<std::array<Probability,9>> sign_band;
    FirstMagnitudeBank spatial_busy,temporal_busy;
    ValueModels(bool y,ModelUse use):zero(y?207*4*4*5:369*4*4*3),sign(y?369*orders:0),density(y?369:0){
        std::span<const uint8_t> data=y?std::span<const uint8_t>(luma_counts):std::span<const uint8_t>(chroma_counts);
        auto unpack=[](unsigned v){return Probability{uint16_t(v>>4),uint16_t(v&15)};};
        if(data.size()!=zero.size()+24*banks.size()+6*density.size())throw std::logic_error("Invalid model prior");
        size_t i=0;
        for(auto& p:zero)p=unpack(data[i++]);
        if(y)for(size_t j=0;j<zero.size();++j){
            if ((j / 5) % 4 != 0) continue;
            const auto base=(j/20%207)*20+j%20;
            unsigned a=0,b=0;
            for(unsigned q=j/(2*4140);q<4;q+=2){auto v=unpack(data[base+4140*q]);a+=v.zero;b+=v.one;}
            unsigned n=std::clamp((16*a+(a+b)/2)/(a+b),1u,15u);
            zero[j]={uint16_t(n),uint16_t(16-n)};
        }
        for(auto& bank:banks)for(auto* row:{&bank.exponent,&bank.suffix,&bank.sign})
            for(unsigned k=0;k<8;++k)(*row)[k]=unpack(data[i++]);
        for(auto& row:density)for(auto& p:row)p=unpack(data[i++]);
        if(y){
            temporal_first.resize(banks.size());
            for(size_t k=0;k<banks.size();++k){
                temporal_first[k][0]=banks[k].exponent[0];
                std::copy_n(density[k].begin(),3,temporal_first[k].begin()+1);
            }
            // The writer retains pooled counts for tile pricing. The reader uses those slots for spatial symbols.
            if(use==ModelUse::tile_pricing)spatial_first=temporal_first;
        }
        if(y)for(size_t j=0;j<std::size(sign_counts);++j)sign[j/8*orders+j%8]=unpack(sign_counts[j]);
        if constexpr(orders==8 || orders==10){
            zero_band.reserve(zero.size());
            for(const auto& p:zero)zero_band.push_back({p,p,p});
            if(y){
                // The reader reuses its main first-magnitude slots for the quiet case.
                spatial_busy=temporal_first;
                temporal_busy=temporal_first;
            }
        }
        const auto entries=banks.size()*orders;
        sign_band.resize(entries);
        exponent_band.resize(entries);
        for(size_t i=0;i<entries;++i){
            const auto& bank=banks[i/orders];
            const auto sp=bank.sign[i%orders];
            const auto ep=bank.exponent[i%orders];
            sign_band[i].fill(sp);
            exponent_band[i].fill(ep);
            if(y)sign_band[i][0]=sign_band[i][8]=sign[i];
        }
    }
};
inline int price(const Probability& p,bool one){
    static const auto log=[]{
        std::array<int,2049> t{};
        for(size_t i=1;i<t.size();++i)t[i]=int(std::lround(4096*std::log2(double(i))));
        return t;
    }();
    return log[p.zero+p.one]-log[one?p.one:p.zero];
}
inline int median(int l,int t,int d){return std::clamp(l+t-d,std::min(l,t),std::max(l,t));}
// A compensated gradient spans twice the sample range. The 16-bit path
// saturates beyond the last class. Only native ten-bit luma can use scale 4.
template<int weak,int strong,unsigned maximum>
inline auto gradient_lookup(bool scaled){
    constexpr int bound=maximum==1023?2046:510;
    static constexpr auto table=[]{
        std::array<std::array<int8_t,2*bound+1>,maximum==1023?2:1> values{};
        for(size_t scale=0;scale<values.size();++scale){
            for(int d=-bound;d<=bound;++d){
                const int n=(d<0?-d:d)>>(2*scale);
                const int category=n<2?n:n<weak?2:n<strong?3:4;
                values[scale][d+bound]=int8_t(d<0?-category:category);
            }
        }
        return values;
    }();
    const auto* origin=table[maximum==1023 && scaled].data()+bound;
    return [origin](int d){
        if constexpr(maximum>1023)d=std::clamp(d,-510,510);
        return int(origin[d]);
    };
}
// Orient the 3 x 3 sign combinations in gradient order. The shared-sign priors occupy 0 and 8.
inline unsigned sign_context(int left,int above,int gradient){
    return unsigned(4+(left+3*above)*(gradient<0?-1:1));
}
inline unsigned magnitude_band(unsigned order,unsigned e){
    return (order>=e+2)+(order>=e+3);
}
inline void shorten(Probability& p){
    if(p.zero+p.one>=256){p.zero=(p.zero+1)/2;p.one=(p.one+1)/2;}
}
}
#include "ErrorHelper.hpp"
namespace spatial50 {
struct ValuePacket {Bytes zeros,errors;};
// Each frame starts with zero history. Reading a column precedes replacing its top neighbour.
struct RasterHistory {
    std::vector<uint8_t> nonzero;
    std::vector<int8_t> sign;
    std::vector<uint8_t> magnitude;
    explicit RasterHistory(int w):nonzero(w),sign(w),magnitude(w){}
};
template<bool writing,unsigned max_sample=255,bool palette_zero=false,class Sample,class Model,class Flags,class Values>
void raster_row(std::vector<Sample>& native,int w,bool luma,Model& model,const std::vector<Sample>& ref,const Bytes& tiles,
            Flags flag,Values bit,
            int y,RasterHistory& state,int ceiling=max_sample){
    const bool scaled=max_sample==1023 && model.relative_steps;
    const int activity_level=scaled?16:4;
    const auto diagonal_grade=gradient_lookup<6,24,max_sample>(scaled);
    const auto axial_grade=gradient_lookup<4,12,max_sample>(scaled);
    auto& history=state.nonzero;
    auto& signs=state.sign;
    auto& error_class=state.magnitude;
    const int cols=(w+15)/16;
    // The eight earlier columns and eight earlier rows include the two immediate flags.
    static constexpr auto population=[]{
        std::array<uint8_t,256> table{};
        for(unsigned i=0;i<256;i++)table[i]=uint8_t(std::popcount(i));
        return table;
    }();
    uint8_t earlier=0;
    int previous_sign=0;
    for(int x=0;x<w;++x){
        const size_t i=size_t(y)*w+x;
        const int l=x?native[i-1]:0,t=y?native[i-w]:0,d=x&&y?native[i-w-1]:0;
        const int ar=y&&x+1<w?native[i-w+1]:t;
        int pred=x&&y?median(l,t,d):x?l:t;
        const unsigned tile=(y/16)*cols+x/16;
        const bool temporal=!tiles.empty() && (tiles[tile/8]&(1u<<(tile%8)));
        int dl=0,dt=0,dd=0;
        if(temporal){
            dl=x?l-ref[i-1]:0; dt=y?t-ref[i-w]:0; dd=x&&y?d-ref[i-w-1]:0;
            const int corr=x&&y?median(dl,dt,dd):x?dl:dt;
            pred=std::clamp(ref[i]+corr,0,ceiling);
        }
        constexpr int lower=0;
        const int upper=ceiling;
        const bool interior=x && y;
        const bool compensated=temporal && interior;
        int zq,zrest;
        if(compensated){
            const int dr=x+1<w?ar-ref[i-w+1]:dt;
            zq=diagonal_grade(dr-dt);
            zrest=9*axial_grade(dt-dd)+axial_grade(dd-dl);
        }else{
            zq=diagonal_grade(ar-t);
            zrest=9*axial_grade(t-d)+axial_grade(d-l);
        }
        const int value_key=interior?81*zq+zrest:365+int(x!=0)+2*int(y!=0);
        const int diagonal=(x?((history[x-1]>>1)&1):0)+(x+1<w?(history[x+1]&1):0);
        const int flags=2*(history[x]&1)+(x?(history[x-1]&1):0);
        int zi,den=diagonal;
        if(luma){
            const int zg=x&&y?std::abs(81*((zq>0)-(zq<0))*(1+(std::abs(zq)>=3))+zrest):203+value_key-365;
            int activity;
            if constexpr(palette_zero){
                activity=2*(pred==0)+(x>=2 && l==native[i-2]);
            }else{
                const bool vertical=y>=2?std::abs(t-native[i-2*w])>=activity_level:(y&&x+1<w&&std::abs(ar-t)>=activity_level);
                activity = flags == 0 ? 2*vertical+(x&1)
                                            : 2*(x>=2 && std::abs(l-native[i-2])>=activity_level)+vertical;
            }
            den+=(x>=2?(history[x-2]&1):0)+((history[x]>>1)&1);
            zi=((zg+207*activity)*4+flags)*5+den;
        }else zi=((std::abs(value_key)*4+2*(y&1)+(x&1))*4+flags)*3+diagonal;
        int error=writing?int(native[i])-pred:0;
        unsigned axis=0;
        if constexpr(max_sample<=1023)axis=population[earlier]+population[history[x]];
        // Discount the nearby misses already represented in the luma context.
        const int spread=int(axis)-den-2*((flags&1)+(flags>>1));
        const unsigned band=luma ? (spread>=1)+(spread>=6) : (axis>=1)+(axis>=4);
        auto& z=max_sample<=1023 ? model.zero_band[zi][band] : model.zero[zi];
        const bool nz=lower!=upper && flag(z,error!=0);
        if(luma && lower!=upper)shorten(z);
        if constexpr(writing && max_sample<=1023){
            if(luma && lower!=upper){
                auto& pooled=model.zero[zi];
                pooled.update(nz);
                shorten(pooled);
            }
        }
        history[x]=uint8_t((history[x]<<1)|nz);
        earlier=uint8_t((earlier<<1)|nz);
        using Miss=LumaMiss<Sample>;
        if constexpr(std::is_same_v<Values,std::vector<Miss>*>) {
            if(nz){
                const int actual=std::abs(error);
                const int down=pred-lower,up=upper-pred;
                const int left_sign=previous_sign;
                const bool shared=left_sign && left_sign==signs[x];
                const bool label=(error<0)!=(shared?(left_sign<0):(value_key<0));
                const bool tie=l==t && d!=l && pred==l && interior && !temporal;
                bit->push_back({uint16_t(std::abs(value_key)),Sample(actual),Sample(std::max(down,up)),
                    uint8_t(std::max(x?int(error_class[x-1]):0,int(error_class[x])) +
                        16*sign_context(left_sign,signs[x],value_key)),
                    uint8_t((actual<=up && actual<=down)*Miss::code_sign + shared*Miss::shared_sign +
                            label*Miss::negative_label + tie*Miss::adjusted_odds + temporal*Miss::temporal_tile +
                            (axis>=8)*Miss::busy)});
            }
        } else if(nz){
            const int key=value_key;
            const int ctx=std::abs(key);
            const int lo=key<0?pred-upper:lower-pred,hi=key<0?pred-lower:upper-pred;
            const int limit=std::max(-lo,hi),actual=std::abs(error);
            unsigned e=0;
            const int magnitude_context=std::abs(value_key);
            auto& b=model.banks[magnitude_context];
            const unsigned near_order=std::max(x?unsigned(error_class[x-1]):0u,unsigned(error_class[x]));
            const unsigned recent=luma?std::min(near_order,3u):0u;
            while((2<<e)<=limit){
                auto& p=luma && e<2 && recent?model.density[magnitude_context][3*e+recent-1]:b.exponent[e];
                auto& selected=[&]() -> Probability& {
                    if(!luma || e>=2){
                        return model.exponent_band[magnitude_context*Model::magnitude_orders+e][magnitude_band(near_order,e)];
                    }
                    if(!e){
                        if constexpr(max_sample<=1023){
                            if(axis>=8)return (temporal?model.temporal_busy:model.spatial_busy)[magnitude_context][recent];
                        }
                        if(temporal)return model.temporal_first[magnitude_context][recent];
                    }
                    return p;
                }();
                const bool more=bit(selected,actual>=(2<<e));
                if(e<2)shorten(selected);
                if(!more)break;
                ++e;
            }
            int m=1<<e;
            for(unsigned j=e;j--;){const int n=1<<j;if(m+n<=limit){
                const bool set=bit(b.suffix[j],(actual&n)!=0);
                if(set)m+=n;
            }}
            bool negative=m>hi;
            if(!negative && -m>=lo){
                const int s=luma?previous_sign:0;
                const bool shared=s && s==signs[x];
                const bool invert=shared && ((s<0)!=(key<0));
                const int orientation=sign_context(previous_sign,signs[x],key);
                auto& p=model.sign_band[ctx*Model::magnitude_orders+e][orientation];
                const bool label=((key<0?-error:error)<0)!=invert;
                bool coded;
                const bool tie=(l==t) & (d!=l) & (pred==l) & (x!=0) & (y!=0) & (!temporal) & luma;
                const unsigned index=(ctx*8+e)*2+shared;
                const unsigned odds=e<8 && tie?tie_odds[index]:65536u;
                if(odds!=65536u){
                    const uint64_t zeros=uint64_t(p.zero)*65536u;
                    const uint64_t total=zeros+uint64_t(p.one)*odds;
                    const auto z=std::clamp<uint64_t>((1023*zeros+total/2)/total,1,1022);
                    Probability priced{uint16_t(z),uint16_t(1023-z)};
                    coded=bit(priced,label);
                    p.update(coded);
                }else coded=bit(p,label);
                negative=coded!=invert;
            }
            error=(negative?-m:m)*(key<0?-1:1);
        }
        previous_sign=(error>0)-(error<0);
        signs[x]=int8_t(previous_sign);
        error_class[x]=uint8_t(std::bit_width(unsigned(std::abs(error))));
        if constexpr(!writing){
            if(pred+error<lower||pred+error>upper)throw std::runtime_error("Residual outside native range");
            native[i]=static_cast<Sample>(pred+error);
        }
    }
}
template<unsigned depth>
ValuePacket encode_chroma(Plane<depth>& native,int w,int h,ValueModels<depth>& model,
                          const Plane<depth>& ref,const Bytes& tiles){
    RasterHistory history(w);
    ValuePacket pkt;
    entropy::Encoder z([&](unsigned v){pkt.zeros.push_back(v);}),e([&](unsigned v){pkt.errors.push_back(v);});
    for(int y=0;y<h;++y)
        raster_row<true,(1u<<depth)-1>(native,w,false,model,ref,tiles,
            [&](auto& p,bool v){z.put(v,p);return v;},[&](auto& p,bool v){e.put(v,p);return v;},y,history);
    z.finish();e.finish();return pkt;
}
template<unsigned depth>
ValuePacket encode_luma(Plane<depth>& native,int w,int h,ValueModels<depth>& model,
                        const Plane<depth>& ref,const Bytes& tiles,ErrorHelper<depth>& helper){
    ValuePacket packet;
    entropy::Encoder zeros([&](unsigned v){packet.zeros.push_back(v);});
    entropy::Encoder errors([&](unsigned v){packet.errors.push_back(v);});
    RasterHistory history(w);
    auto flag=[&](Probability& p,bool v){zeros.put(v,p);return v;};
    try{
        for(int row=0;row<h;){
            const int last=row+std::min(h-row,8);
            auto& batch=helper.acquire(model,errors);
            batch.reserve(size_t(last-row)*w);
            for(int y=row;y<last;++y)raster_row<true,(1u<<depth)-1>(native,w,true,model,ref,tiles,flag,&batch,y,history);
            helper.publish();
            row=last;
        }
    }catch(...){helper.finish();throw;}
    helper.finish();
    zeros.finish();
    errors.finish();
    return packet;
}
template<unsigned depth>
Plane<depth> decode_values(const ValuePacket& pkt,int w,int h,bool luma,ValueModels<depth>& model,
                           const Plane<depth>& ref,const Bytes& tiles){
    Plane<depth> native(size_t(w)*h);size_t a=0,b=0;
    entropy::Decoder z(pkt.zeros.size(),[&]{return pkt.zeros.at(a++);}),e(pkt.errors.size(),[&]{return pkt.errors.at(b++);});
    RasterHistory state(w);
    auto zero=[&](auto& p,bool){return z.get(p);};
    auto error=[&](auto& p,bool){return e.get(p);};
    for(int y=0;y<h;++y)
        raster_row<false,(1u<<depth)-1>(native,w,luma,model,ref,tiles,zero,error,y,state);
    z.finish();e.finish();return native;
}
}


