#pragma once
#include "Magnitude.hpp"
#include <memory>
namespace spatial70::magnitude_codec {
struct DecodeTables {
    std::vector<uint8_t> ids;
    std::vector<Grid> grid;
    std::unique_ptr<Row> extension;
    unsigned bits=0;
    template<class Reader>void wider(Reader& input,bool gray){
        if (gray) {
            std::array<uint8_t,1+descriptor_bytes(primary_keys)> hdr;
            input.read(hdr.data(),hdr.size());
            load(hdr.data(),true,true);
        } else {
            std::array<uint8_t,2+map_bytes> hdr;
            input.read(hdr.data(),hdr.size());
            load(hdr.data(),true);
        }
        const auto flag=input.number(1);
        if(flag>1)throw std::runtime_error("Extension flag");
        if(flag){
            bits=unsigned(input.number(1));
            unsigned level=unsigned(input.number(1)),index=unsigned(input.number(1));
            if(bits>4||level>=128||index>=128)throw std::runtime_error("Extension model");
            extension=std::make_unique<Row>();
            prepare_row(*extension,level,index,true);
        }
    }
    void load(const uint8_t* p,bool wide=false,bool gray=false){
        const unsigned count=gray?primary_keys:keys;
        grid.resize(gray?1:2);
        for (auto& bank : grid) prepare(bank,*p++,wide);
        ids.resize(count);
        for(unsigned i=0,bits=0,n=0;i<count;i++){
            if(n<7){bits|=unsigned(*p++)<<n; n+=8;}
            // The luma sign orientation exception occupies the spare bit in memory only.
            ids[i]=uint8_t((bits&127) | ((i<contexts*9 && i%9==0) ? 128 : 0));
            bits>>=7;n-=7;
            if(i+1==count && bits) throw std::runtime_error(gray ? "Gray model padding" : "Invalid magnitude map padding");
        }
    }
};
struct Decoder {
    const uint8_t* ids;
    const Row* rows;
    uint64_t state[4];
    const uint8_t *start,*cur;
    unsigned index=0;

    template<class Packet>
    Decoder(const DecodeTables& tables,unsigned plane,const Packet& bytes,size_t signs):
        ids(tables.ids.data()+key(plane,0,0)),rows(tables.grid[plane!=0].data()){
        start=bytes.data()+4+signs+sizeof(state);
        cur=bytes.data()+bytes.size();
        std::memcpy(state,start-sizeof(state),sizeof(state));
        for(auto s:state) if(s<lower || s>=lower<<32) throw std::runtime_error("Invalid magnitude state");
    }
    [[gnu::always_inline]] unsigned next(unsigned descriptor){
        const auto& r=rows[descriptor&127];
        auto& slot=state[index++&3];
        uint64_t x=slot;
        unsigned f=unsigned(x)&(scale-1),m=r.first[f>>12];
        while(r.end[m]<=f)++m;
        x=(r.end[m]-r.end[m-1])*(x>>precision)+f-r.end[m-1];
        if(x<lower){
            if(cur==start)throw std::runtime_error("Truncated Magnitude packet");
            cur-=4;x=(x<<32)|word(cur);
        }
        slot=x;
        return m;
    }
    void finish()const{
        if(cur!=start)throw std::runtime_error("Excess magnitude words");
        for(auto s:state)if(s!=lower)throw std::runtime_error("Invalid magnitude termination");
    }
};
}
