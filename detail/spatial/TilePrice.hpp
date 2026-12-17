#pragma once
#include "Values.hpp"
namespace spatial50 {
template<unsigned depth>
int tile_cost(const ValueModels<depth>& model,const Plane<depth>& n,const Plane<depth>& ref,const Bytes& map,
                     int w,int h,int id,bool temporal){
    constexpr int maximum=(1<<depth)-1;
    const int cols=(w+15)/16,x0=id%cols*16,y0=id/cols*16;
    const int dx=std::min(16,w-x0),dy=std::min(16,h-y0);
    int errs[18][19]{};
    const bool scaled=maximum==1023 && model.relative_steps;
    const int activity_level=scaled?16:4;
    const auto diagonal_grade=gradient_lookup<6,24,maximum>(scaled);
    const auto axial_grade=gradient_lookup<4,12,maximum>(scaled);
    int cost=0;
    for(int yy=-2;yy<dy;++yy)for(int xx=-2;xx<=dx;++xx){
        const int x=x0+xx,y=y0+yy;
        if(x<0||y<0||x>=w||y>=h)continue;
        const int p=y*w+x;
        const bool inside=xx>=0&&xx<dx&&yy>=0;
        const int tile=y/16*cols+x/16;
        const bool use=inside?temporal:bool(map[tile/8]&(1u<<(tile%8)));
        const int l=x?n[p-1]:0,t=y?n[p-w]:0,d=x&&y?n[p-w-1]:0;
        int pred=x&&y?median(l,t,d):x?l:t;
        int dl=0,dt=0,dd=0;
        if(use){
            dl=x?l-ref[p-1]:0;dt=y?t-ref[p-w]:0;dd=x&&y?d-ref[p-w-1]:0;
            pred=std::clamp(ref[p]+(x&&y?median(dl,dt,dd):x?dl:dt),0,maximum);
        }
        int* row=&errs[yy+2][xx+2];
        const int error=n[p]-pred;
        *row=error;
        if(!inside)continue;
        const auto& above=errs[yy+1];
        const int le=row[-1],te=above[xx+2];
        const int den=(above[xx+1]!=0)+(above[xx+3]!=0)+(row[-2]!=0)+(errs[yy][xx+2]!=0);
        const int ar=y&&x+1<w?n[p-w+1]:t;
        const int q=diagonal_grade(ar-t),rest=9*axial_grade(t-d)+axial_grade(d-l);
        const int key=x&&y?81*q+rest:365+int(x!=0)+2*int(y!=0);
        const int ctx=std::abs(key);
        const int zg=x&&y?std::abs(81*((q>0)-(q<0))*(1+(std::abs(q)>=3))+rest):203+ctx-365;
        const bool left=x>=2&&std::abs(l-n[p-2])>=activity_level;
        const bool vert=y>=2?std::abs(t-n[p-2*w])>=activity_level:(y&&x+1<w&&std::abs(ar-t)>=activity_level);
        const int zi=((zg+207*(2*left+vert))*4+2*(te!=0)+(le!=0))*5+den;
        cost+=price(model.zero[zi],error!=0);
        if(!error)continue;
        int signed_key=key;
        if(use&&x&&y){
            const int dr=x+1<w?ar-ref[p-w+1]:dt;
            signed_key=81*diagonal_grade(dr-dt)+9*axial_grade(dt-dd)+axial_grade(dd-dl);
        }
        const int mc=std::abs(signed_key);
        const int m=std::abs(error),neighbor=std::max(std::abs(le),std::abs(te));
        const int recent=(neighbor>=1)+(neighbor>=2)+(neighbor>=4);
        const int limit=std::max(pred,maximum-pred);int e=0;
        const auto& b=model.banks[mc];
        while((2<<e)<=limit){
            const bool more=m>=(2<<e);
            cost+=price(e<2&&recent?model.density[mc][3*e+recent-1]:b.exponent[e],more);
            if(!more)break;
            ++e;
        }
        int base=1<<e;
        for(int j=e;j--;){
            const int weight=1<<j;
            if(base+weight<=limit){cost+=price(b.suffix[j],(m&weight)!=0);base+=m&weight;}
        }
        if(m<=std::min(pred,maximum-pred)){
            const bool shared=le&&te&&((le<0)==(te<0));
            const bool neg=(error<0)!=(signed_key<0);
            const bool invert=shared&&((le<0)!=(signed_key<0));
            auto counts=shared?model.sign[mc*depth+e]:b.sign[e];
            if(e<8 && !use && x && y && l==t && d!=l && pred==l){
                const unsigned odds=tie_odds[(mc*8+e)*2+shared];
                if(odds!=65536u){
                    const uint64_t zeros=uint64_t(counts.zero)*65536u,total=zeros+uint64_t(counts.one)*odds;
                    const auto z=std::clamp<uint64_t>((1023*zeros+total/2)/total,1,1022);
                    counts={uint16_t(z),uint16_t(1023-z)};
                }
            }
            cost+=price(counts,neg!=invert);
        }
    }
    return cost;
}
}
