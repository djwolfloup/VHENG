#pragma once
namespace spatial70 {
struct Stripes {
    std::array<Bytes,8> packets;
    std::vector<entropy::Encoder> engines;
    size_t pos=0;
    Stripes(){
        engines.reserve(8);
        for(auto& p:packets)engines.emplace_back(p);
    }
    entropy::Encoder& next(){return engines[pos++&7];}
    Bytes seal(){
        size_t n=28;
        for(auto& e:engines)e.finish();
        for(auto& p:packets)n+=p.size();
        Bytes result(28);result.reserve(n);
        for(unsigned j=0;j<8;++j){
            const auto& p=packets[j];
            if(p.size()>UINT32_MAX)throw std::runtime_error("Range stream length");
            if(j<7){
                uint32_t size=uint32_t(p.size());
                std::memcpy(result.data()+4*j,&size,4);
            }
            result.insert(result.end(),p.begin(),p.end());
        }
        return result;
    }
};
}
