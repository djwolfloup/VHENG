#pragma once
#include "Values.hpp"
#include "MotionRows.hpp"
#include <climits>
#include <cstdint>
#include <zlib.h>
namespace spatial50 {
constexpr int pitch=32,radius=8;
struct Vec {std::int8_t x,y;};
constexpr int outer_x=12,outer_y=10;
static_assert(sizeof(Vec)==2 && outer_x<=INT8_MAX && outer_y<=INT8_MAX);

// Retain the calibrated size estimate used by the frame and tile selectors.
// Only the length is used. The grid stays on the encoder side.
constexpr unsigned edge_code(int x,int y){
    if(x==-12)return 475+y+8;
    if(x==12)return 492+y+8;
    if(x==-11)return 441+y+8;
    if(x==11)return 458+y+8;
    if(y==-10)return 361+x+10;
    if(y==10)return 382+x+10;
    if(x==-10)return 403+y+9;
    if(x==10)return 422+y+9;
    if(y==-9)return 289+x+9;
    if(y==9)return 308+x+9;
    if(x==-9)return 327+y+8;
    if(x==9)return 344+y+8;
    return (y+8)*17+x+8;
}
inline size_t grid_estimate(int w,int h,std::span<const Vec> nodes={}){
    const size_t count=nodes.empty()?size_t((w+pitch-1)/pitch)*((h+pitch-1)/pitch):nodes.size();
    Bytes raw((9*count+7)/8);
    for(size_t i=0;i<count;++i){
        const Vec v=nodes.empty()?Vec{}:nodes[i];
        const unsigned bits=edge_code(v.x,v.y)<<((9*i)%8);
        raw[9*i/8]|=uint8_t(bits);
        raw[9*i/8+1]=uint8_t(bits>>8);
    }
    uLongf n=compressBound(raw.size());
    Bytes packed(n);
    if(compress2(packed.data(),&n,raw.data(),raw.size(),1)!=Z_OK)
        throw std::runtime_error("Cannot estimate motion cost");
    return 1+std::min<size_t>(n,raw.size());
}
struct Grid {
    int nx,ny;
    std::vector<Vec> v;
    Grid(int w,int h):nx((w+pitch-1)/pitch),ny((h+pitch-1)/pitch),v(nx*ny){}
    template<class Sample>
    void search_rows(std::span<const Sample> a,std::span<const Sample> target,int w,int h,int first,int end) noexcept {
        for(int gy=first;gy<end;++gy)for(int gx=0;gx<nx;++gx){
            const int cx=gx*pitch,cy=gy*pitch;
            const bool full_window=cx>=16 && cy>=16 && cx+16<=w && cy+16<=h;
            int best=INT_MAX;
            int best_dx=0,best_dy=0;
            auto visit=[&](int dx,int dy){
                const int penalty=std::abs(dx)+std::abs(dy);
                int sad=0;
                if(full_window){
                    for(int row=0;row<8;++row){
                        const int y=cy-16+4*row;
                        const int ay=std::clamp(y+dy,0,h-1);
                        for(int col=0;col<8;++col){
                            const int x=cx-16+4*col;
                            sad+=std::abs(int(target[y*w+x])-int(a[ay*w+std::clamp(x+dx,0,w-1)]));
                        }
                        if(sad*32+penalty>=best)break;
                    }
                }else{
                    for(int y=std::max(0,cy-16);y<std::min(h,cy+16);y+=4){
                        const int ay=std::clamp(y+dy,0,h-1);
                        for(int x=std::max(0,cx-16);x<std::min(w,cx+16);x+=4)
                            sad+=std::abs(int(target[y*w+x])-int(a[ay*w+std::clamp(x+dx,0,w-1)]));
                        if(sad*32+penalty>=best)break;
                    }
                }
                const int score=sad*32+penalty;
                if(score<best){best=score;best_dx=dx;best_dy=dy;}
            };
            for(int dy=-radius;dy<=radius;++dy)
                for(int dx=-radius;dx<=radius;++dx)visit(dx,dy);
            // Only the winning point on the current edge can extend the
            // search. Keep the usual cost, strict tie order and row early exit.
            for(int r=radius+1;r<=outer_x;++r){
                const int x=best_dx,y=best_dy;
                if(std::max(std::abs(x),std::abs(y))!=r-1)break;
                const bool ex=std::abs(x)==r-1,ey=r<=outer_y && std::abs(y)==r-1;
                if(!ex && !ey)break;
                const int next_x=x>0?r:-r,next_y=y>0?r:-r;
                const int span=r<=outer_y?r-1:radius;
                auto step=[&](int d){
                    if(ey && std::abs(x+d)<=span)visit(x+d,next_y);
                    if(ex && std::abs(y+d)<=span)visit(next_x,y+d);
                };
                step(0);
                if(ex && ey)visit(next_x,next_y);
                for(int d=1;d<=4;++d){step(-d);step(d);}
            }
            v[gy*nx+gx]={static_cast<std::int8_t>(best_dx),static_cast<std::int8_t>(best_dy)};
        }
    }
    template<class Sample>
    void search(const std::vector<Sample>& a,const std::vector<Sample>& target,int w,int h,MotionRows& pool){
        pool.run(ny,1,[&](int first,int end) noexcept {search_rows<Sample>(a,target,w,h,first,end);});
    }
    // Within a motion-grid row segment the weighted displacement is linear in x.
    template<class Sample>
    void warp_unit_row(const std::vector<Sample>& source,std::vector<Sample>& dest,int w,int h,int y,const int16_t* q5) const{
        const int gy=y/pitch,ry=y%pitch;
        for(int first=0;first<w;first+=pitch){
            const int gx=first/pitch,gx1=std::min(gx+1,nx-1),gy1=std::min(gy+1,ny-1);
            auto tl=v[gy*nx+gx],tr=v[gy*nx+gx1],bl=v[gy1*nx+gx],br=v[gy1*nx+gx1];
            int lx=tl.x*(pitch-ry)+bl.x*ry,ly=tl.y*(pitch-ry)+bl.y*ry;
            int dx=tr.x*(pitch-ry)+br.x*ry-lx,dy=tr.y*(pitch-ry)+br.y*ry-ly;
            int sx=pitch*lx,sy=pitch*ly;
            const int end=std::min(w,first+pitch);
            if(!sx && !sy && !dx && !dy){
                std::copy_n(source.data()+y*w+first,end-first,dest.data()+y*w+first);
                continue;
            }
            for(int x=first;x<end;++x,sx+=dx,sy+=dy){
                int ax=std::clamp(x*32+q5[sx],0,(w-1)*32);
                int ay=std::clamp(y*32+q5[sy],0,(h-1)*32);
                int i=ax/32,j=ay/32,i1=std::min(i+1,w-1),j1=std::min(j+1,h-1);
                int u=ax%32,t=ay%32;
                int top=(32-u)*int(source[j*w+i])+u*int(source[j*w+i1]);
                int bot=(32-u)*int(source[j1*w+i])+u*int(source[j1*w+i1]);
                dest[y*w+x]=Sample(((32-t)*top+t*bot+512)/1024);
            }
        }
    }
    template<class Sample>
    std::vector<Sample> warp(MotionRows& pool,const std::vector<Sample>& a,int w,int h) const{
        std::vector<Sample> out(a.size());
        // The reference is always one frame back. Round offsets toward minus infinity
        // before the translated coordinate is clamped at the edge.
        constexpr int bound=outer_x*pitch*pitch;
        static constexpr auto offsets=[]{
            std::array<int16_t,2*bound+1> table{};
            for(int n=-bound;n<=bound;++n)table[n+bound]=int16_t((n+16)>>5);
            return table;
        }();
        pool.run(h,16,[&](int first,int end) noexcept {
            for(int y=first;y<end;++y)warp_unit_row(a,out,w,h,y,offsets.data()+bound);
        });
        return out;
    }
};
unsigned map_size(int w,int h){return (((w+15)/16)*((h+15)/16)+7)/8;}
struct ScoredTiles {
    Bytes map;
    int64_t gain=0;
    std::vector<unsigned> close{};
};

template<unsigned depth> const auto& coarse_cost(){
    static const auto cost=[]{
        std::array<int,1u<<depth> table{};
        for(unsigned i=0;i<table.size();++i)table[i]=int(std::lround(256*std::log2(1+2*i)));
        return table;
    }();
    return cost;
}
template<unsigned depth> std::vector<int> spatial_costs(const Plane<depth>& n,int w,int h){
    const auto& cost=coarse_cost<depth>();
    const int cols=(w+15)/16;
    std::vector<int> sums(cols*((h+15)/16));
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const int p=y*w+x,l=x?n[p-1]:0,t=y?n[p-w]:0;
        const int pred=x&&y?median(l,t,n[p-w-1]):x?l:t;
        sums[(y/16)*cols+x/16]+=cost[std::abs(int(n[p])-pred)];
    }
    return sums;
}
template<unsigned depth,bool collect_close=true> ScoredTiles score_tiles(const Plane<depth>& native,const Plane<depth>& ref,int w,int h,const std::vector<int>& spatial){
    const auto& cost=coarse_cost<depth>();
    ScoredTiles result{Bytes(map_size(w,h))};
    for(int y0=0;y0<h;y0+=16)for(int x0=0;x0<w;x0+=16){
        const unsigned id=(y0/16)*((w+15)/16)+x0/16;
        const int end_x=std::min(x0+16,w),end_y=std::min(y0+16,h);
        const int pixels=(end_x-x0)*(end_y-y0);
        const int minimum=16*pixels;
        int gain=spatial[id];
        int y=y0;
        // Remaining costs can only lower gain; equality is still a close contender.
        for(;y<end_y && gain>=minimum;++y){
            for(int x=x0;x<end_x;++x){
                const int p=y*w+x;
                auto get=[&](int j){return int(native[j])-int(ref[j]);};
                const int l=x?get(p-1):0,t=y?get(p-w):0;
                const int correction=x&&y?median(l,t,get(p-w-1)):x?l:t;
                const int pred=std::clamp(int(ref[p])+correction,0,(1<<depth)-1);
                gain-=cost[std::abs(int(native[p])-pred)];
            }
        }
        if constexpr(collect_close)if(gain>=minimum && gain<=64*pixels)result.close.push_back(id);
        if(gain>32*pixels){
            result.map[id/8]|=1u<<(id%8);
            result.gain+=gain;
        }
    }
    return result;
}

}
