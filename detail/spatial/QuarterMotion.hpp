#pragma once
#include "Motion.hpp"
#include "TileMap.hpp"
#include <bit>

namespace spatial50::quarter {
// Quarter-pixel displacements. Only the retained field is narrow.
struct Offset { int x,y; };
using Field=std::vector<Vec>;

struct Tiles {
    int w,h,cols,rows;
    Tiles(int width,int height):w(width),h(height),cols((w+15)/16),rows((h+15)/16){}
    int count() const {return cols*rows;}
};

// The video grid is a search seed. No grid nodes reach the decoder.
struct Video {
    const Grid& grid;
    static constexpr int first_step=4;
    static constexpr int limit_x=4*outer_x+7,limit_y=4*outer_y+7;
    Offset center(int x,int y) const noexcept {
        const int i=x/pitch,j=y/pitch,u=x%pitch,v=y%pitch;
        auto at=[&](int a,int b){
            return grid.v[std::min(b,grid.ny-1)*grid.nx+std::min(a,grid.nx-1)];
        };
        const Vec a=at(i,j),b=at(i+1,j),c=at(i,j+1),d=at(i+1,j+1);
        auto axis=[&](int tl,int tr,int bl,int br){
            constexpr int scale=pitch*pitch/4;
            const int sum=((pitch-u)*tl+u*tr)*(pitch-v)+((pitch-u)*bl+u*br)*v;
            return (sum+scale/2)>>std::countr_zero(unsigned(scale));
        };
        return {axis(a.x,b.x,c.x,d.x),axis(a.y,b.y,c.y,d.y)};
    }
};
struct Scan {
    static constexpr int first_step=1,limit_x=1,limit_y=1;
    Offset center(int,int) const noexcept {return {0,0};}
};
static_assert(std::has_single_bit(unsigned(pitch)) && pitch>=2);
static_assert(Video::limit_x<=INT8_MAX && Video::limit_y<=INT8_MAX);

// Clamp the translated position before taking the four bilinear weights.
// This also handles single-column and single-row planes.
template<class T>
inline int sample(Tiles s,const std::vector<T>& a,int x,int y,Offset p) noexcept {
    const int xx=std::clamp(x*4+p.x,0,(s.w-1)*4),yy=std::clamp(y*4+p.y,0,(s.h-1)*4);
    const int i=xx/4,j=yy/4,m=std::min(s.w-1,i+1),n=std::min(s.h-1,j+1),rx=xx%4,ry=yy%4;
    const int top=(4-rx)*int(a[j*s.w+i])+rx*int(a[j*s.w+m]);
    const int bot=(4-rx)*int(a[n*s.w+i])+rx*int(a[n*s.w+m]);
    return ((4-ry)*top+ry*bot+8)/16;
}

// All valid positions count. With strict tie order a losing row sum is final.
template<class T>
inline int sad(Tiles s,const std::vector<T>& a,const std::vector<T>& b,int x,int y,Offset p,int limit) noexcept {
    const int w=s.w,h=s.h,X=x+(p.x>>2),Y=y+(p.y>>2),rx=p.x&3,ry=p.y&3;
    int cost=0;
    if(X>=0 && Y>=0 && X+16<w && Y+16<h && x+16<=w && y+16<=h){
        const int tl=(4-rx)*(4-ry),tr=rx*(4-ry),bl=(4-rx)*ry,br=rx*ry;
        for(int j=0;j<16;++j){
            const T* src=a.data()+(Y+j)*w+X;
            const T* dst=b.data()+(y+j)*w+x;
            for(int i=0;i<16;++i){
                const int v=(tl*src[i]+tr*src[i+1]+bl*src[i+w]+br*src[i+w+1]+8)/16;
                cost+=std::abs(int(dst[i])-v);
            }
            if(cost>=limit)break;
        }
    }else{
        for(int j=y;j<std::min(y+16,h);++j){
            for(int i=x;i<std::min(x+16,w);++i)
                cost+=std::abs(int(b[j*w+i])-sample(s,a,i,j,p));
            if(cost>=limit)break;
        }
    }
    return cost;
}

template<class Policy,class T>
Field search(Tiles s,const Bytes& map,const std::vector<T>& previous,const std::vector<T>& current,
             Policy seed,MotionRows& pool){
    Field field(s.count());
    pool.run(s.rows,1,[&](int first,int end)noexcept{
        for(int i=first*s.cols;i<end*s.cols;++i){
            if(!tile_bit(map,i))continue;
            const int x=i%s.cols*16,y=i/s.cols*16;
            auto best=seed.center(x+std::min(16,s.w-x)/2,y+std::min(16,s.h-y)/2);
            int score=sad(s,previous,current,x,y,best,INT_MAX);
            for(int step=Policy::first_step;step && score;step/=2){
                const auto origin=best;
                for(int dy=-step;dy<=step;dy+=step)for(int dx=-step;dx<=step;dx+=step){
                    if(!dx && !dy)continue;
                    const Offset candidate{origin.x+dx,origin.y+dy};
                    const int cost=sad(s,previous,current,x,y,candidate,score);
                    if(cost<score){best=candidate;score=cost;}
                }
            }
            field[i]={int8_t(best.x),int8_t(best.y)};
        }
    });
    return field;
}

// Zero vectors and spatial tiles keep the unshifted reference. Temporal
// boundary pixels can read those neighbours for their causal correction.
template<class T>
void translate(Tiles s,const Field& field,const std::vector<T>& previous,std::vector<T>& warped){
    warped=previous;
    for(int i=0;i<s.count();++i){
        const Offset p{field[i].x,field[i].y};
        if(!p.x && !p.y)continue;
        const int x=i%s.cols*16,y=i/s.cols*16;
        for(int j=y;j<std::min(y+16,s.h);++j)
            for(int k=x;k<std::min(x+16,s.w);++k)
                warped[j*s.w+k]=T(sample(s,previous,k,j,p));
    }
}

inline Offset predict(int i,int cols,const Bytes& map,const Field& field){
    Vec a[3]{};
    int n=0;
    if(i%cols && tile_bit(map,i-1))a[n++]=field[i-1];
    if(i>=cols){
        if(tile_bit(map,i-cols))a[n++]=field[i-cols];
        if(i%cols<cols-1 && tile_bit(map,i-cols+1))a[n++]=field[i-cols+1];
        else if(i%cols && tile_bit(map,i-cols-1))a[n++]=field[i-cols-1];
    }
    auto axis=[n](int l,int t,int r){
        if(n==3)return std::clamp(r,std::min(l,t),std::max(l,t));
        return n==2?(l+t)/2:l;
    };
    return {axis(a[0].x,a[1].x,a[2].x),axis(a[0].y,a[1].y,a[2].y)};
}

// Predictors stay inside the axis bounds. A correction spans at most twice
// the limit. The leading level and suffix encode abs(delta)+1, then the sign.
template<int limit> struct Axis {
    static constexpr unsigned levels=std::bit_width(unsigned(2*limit+1));
    static constexpr unsigned max_bits=2*levels;
    Probability lead[levels],suffix[levels-1],sign;
    template<class F> int code(int value,F& bit){
        const unsigned mag=std::abs(value)+1;
        unsigned level=0;
        while(bit(lead[level],mag>=(2u<<level))){
            if(++level>=levels)throw std::runtime_error("Invalid motion delta");
        }
        int r=1<<level;
        for(unsigned j=level;j--;)
            if(bit(suffix[j],(mag>>j)&1u))r+=1<<j;
        --r;
        return r && bit(sign,value<0)?-r:r;
    }
};
template<class Policy> struct Packet {
    Axis<Policy::limit_x> x;
    Axis<Policy::limit_y> y;
    // Five bytes of termination plus at most two byte shifts per decision.
    static constexpr size_t max_per_tile=2*(decltype(x)::max_bits+decltype(y)::max_bits);
    template<class T>
    static Bytes encode(Policy seed,MotionRows& pool,const Bytes& map,int w,int h,
                        const std::vector<T>& previous,const std::vector<T>& current,std::vector<T>& warped){
        const Tiles s(w,h);
        auto field=search(s,map,previous,current,seed,pool);
        Bytes bytes;
        entropy::Encoder out([&](unsigned b){bytes.push_back(uint8_t(b));});
        auto put=[&](Probability& p,bool b){out.put(b,p);return b;};
        Packet model{};
        for(int i=0;i<s.count();++i)if(tile_bit(map,i)){
            const auto p=predict(i,s.cols,map,field);
            model.x.code(field[i].x-p.x,put);
            model.y.code(field[i].y-p.y,put);
        }
        out.finish();
        translate(s,field,previous,warped);
        return bytes;
    }
    template<class T>
    static void decode(Tiles s,const Bytes& map,const Bytes& bytes,const std::vector<T>& previous,std::vector<T>& warped){
        size_t pos=0;
        entropy::Decoder in(bytes.size(),[&]{return bytes[pos++];});
        auto get=[&](Probability& p,bool){return in.get(p);};
        Packet model{};
        Field field(s.count());
        for(int i=0;i<s.count();++i)if(tile_bit(map,i)){
            const auto p=predict(i,s.cols,map,field);
            const int dx=p.x+model.x.code(0,get);
            const int dy=p.y+model.y.code(0,get);
            if(std::abs(dx)>Policy::limit_x || std::abs(dy)>Policy::limit_y)
                throw std::runtime_error("Invalid tile displacement");
            field[i]={int8_t(dx),int8_t(dy)};
        }
        in.finish();
        translate(s,field,previous,warped);
    }
};
} // namespace spatial50::quarter
