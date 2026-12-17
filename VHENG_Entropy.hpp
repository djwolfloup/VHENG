#pragma once
#include "IntervalSplit.hpp"
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>

namespace entropy {
struct Probability {
    std::uint16_t zero=1,one=1;
    void update(bool bit){
        (bit?one:zero)++;
        if(unsigned(zero)+unsigned(one)>=1024u){
            zero=std::uint16_t((unsigned(zero)+1)/2);
            one=std::uint16_t((unsigned(one)+1)/2);
        }
    }
};
static_assert(sizeof(Probability)==4);
inline uint32_t subdivision(uint32_t width,const Probability& p){
    return uint32_t(split_quotient(uint64_t(width)*p.zero,p.zero+p.one));
}
// Keep at least 24 significant range bits before every binary decision.
// The first cached byte receives any carry from unresolved 0xff bytes.
// At a total of at most 1023 and width >= 2^24, a decision needs at most two byte shifts.
constexpr uint32_t normalize_at=1u<<24;
class Encoder {
    uint64_t low=0, deferred=0;
    uint32_t width=UINT32_MAX;
    unsigned cached=0;
    std::function<void(unsigned)> sink;
    void advance(){
        const uint32_t bottom=uint32_t(low);
        const unsigned carry=unsigned(low>>32);
        if(bottom<0xff000000u || carry){
            sink(cached+carry);
            while(deferred){
                sink(carry?0:255);
                --deferred;
            }
            cached=bottom>>24;
        }else{
            ++deferred;
        }
        low=bottom<<8;
    }
public:
    explicit Encoder(std::function<void(unsigned)> fn):sink(std::move(fn)){}
    void put(bool bit,Probability& p){
        const uint32_t left=subdivision(width,p);
        low+=bit?left:0u;
        width=bit?width-left:left;
        p.update(bit);
        while(width<normalize_at){
            width<<=8;
            advance();
        }
    }
    void finish(){
        // Resolve the carry cache and write the low endpoint, including its four final bytes.
        for(unsigned i=0;i<5;++i)advance();
    }
};
class Decoder {
    uint32_t width=UINT32_MAX,code=0;
    uint64_t remaining;
    std::function<unsigned()> source;
    unsigned byte(){
        if(!remaining)throw std::runtime_error("Truncated range packet");
        --remaining;
        return source();
    }
public:
    Decoder(uint64_t size,std::function<unsigned()> fn):remaining(size),source(std::move(fn)){
        if(size<5 || byte()!=0)throw std::runtime_error("Invalid range packet prefix");
        for(unsigned i=0;i<4;++i)code=(code<<8)|byte();
        if(code>=width)throw std::runtime_error("Invalid range code");
    }
    bool get(Probability& p){
        const uint32_t left=subdivision(width,p);
        const bool bit=code>=left;
        code-=bit?left:0u;
        width=bit?width-left:left;
        p.update(bit);
        while(width<normalize_at){
            width<<=8;
            code=(code<<8)|byte();
        }
        return bit;
    }
    void finish()const{
        if(remaining || code)throw std::runtime_error("Invalid range packet termination");
    }
};
}
