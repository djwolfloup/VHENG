#pragma once
#include "Values.hpp"
#include <bit>
namespace spatial50 {
inline constexpr unsigned max_map_rice_k=6;

struct BoundedRice {
    unsigned bound,k;

    // The maximum quotient is inferred without a terminating zero.
    bool has_stop(unsigned q) const {return q<(bound>>k);}
    unsigned suffix_width(unsigned q) const {
        return std::bit_width(std::min((1u<<k)-1,bound-(q<<k)));
    }
    unsigned bits(unsigned value) const {
        const unsigned q=value>>k;
        return q+has_stop(q)+suffix_width(q);
    }
};
inline unsigned run_length_bits(unsigned start,unsigned end,unsigned cols,unsigned k){
    return BoundedRice{cols-start-1,k}.bits(end-start-1);
}

struct MapBits {
    Bytes data;
    size_t position=0;
    void put(unsigned bit){
        if(position%8==0)data.push_back(0);
        data.back()|=(bit&1)<<(position%8);++position;
    }
    unsigned get(){
        if(position/8>=data.size())throw std::runtime_error("Truncated split map");
        unsigned bit=(data[position/8]>>(position%8))&1;++position;return bit;
    }
    void write(unsigned value,BoundedRice code){
        const unsigned q=value>>code.k;
        for(unsigned i=0;i<q;++i)put(1);
        if(code.has_stop(q))put(0);
        const unsigned width=code.suffix_width(q);
        for(unsigned i=0;i<width;++i)put((value>>i)&1);
    }
    unsigned read(BoundedRice code){
        unsigned q=0;
        while(code.has_stop(q)&&get())++q;
        unsigned value=q<<code.k;
        const unsigned width=code.suffix_width(q);
        for(unsigned i=0;i<width;++i)value|=get()<<i;
        if(value>code.bound)throw std::runtime_error("Map code exceeds row");
        return value;
    }
};
inline bool tile_bit(const Bytes& map,unsigned p){return (map[p/8]>>(p%8))&1;}
inline MapBits encode_map(const Bytes& map,unsigned cols,unsigned rows,unsigned k){
    MapBits bits;
    for(unsigned y=0;y<rows;++y){
        const unsigned row=y*cols;
        bool value=tile_bit(map,row);
        bits.put(value);
        for(unsigned x=0;x<cols;){
            unsigned end=x+1;
            while(end<cols && tile_bit(map,row+end)==value)++end;
            bits.write(end-x-1,{cols-x-1,k});
            x=end;
            value=!value;
        }
    }
    return bits;
}
inline Bytes restore_map(Bytes coded,unsigned cols,unsigned rows,unsigned tag){
    const size_t size=(size_t(cols)*rows+7)/8;
    if(!tag){
        if(coded.size()!=size)throw std::runtime_error("Bad literal map");
        return coded;
    }
    if(tag>1+max_map_rice_k)throw std::runtime_error("Bad map selector");
    const unsigned k=tag-1;
    Bytes map(size);
    MapBits bits{std::move(coded)};
    for(unsigned y=0;y<rows;++y){
        const unsigned row=y*cols;
        bool value=bits.get();
        for(unsigned x=0;x<cols;){
            const unsigned end=x+1+bits.read({cols-x-1,k});
            if(value)for(unsigned col=x;col<end;++col)map[(row+col)/8]|=1u<<((row+col)%8);
            x=end;
            value=!value;
        }
    }
    if((bits.position+7)/8!=bits.data.size())throw std::runtime_error("Trailing map bytes");
    while(bits.position%8)if(bits.get())throw std::runtime_error("Nonzero padding");
    return map;
}

}
