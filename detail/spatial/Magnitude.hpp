#pragma once
#include "ValueContext.hpp"
#include <cstring>
#include <type_traits>

// One fixed library shared by every group. The executable embeds all 128
// integer concentration grids so decoding has no floating point dependency.
extern "C" const unsigned char _binary_universal_bin_start[];
extern "C" const unsigned char _binary_wider_bin_start[];
namespace spatial70::magnitude_codec {
constexpr unsigned keys = 3*contexts*9, rows = 128, precision = 20, scale = 1u<<precision;
constexpr uint64_t lower = 1ull<<31;
constexpr unsigned primary_keys = keys / 3;
constexpr size_t descriptor_bytes(unsigned count) { return (count * 7 + 7) / 8; }
constexpr size_t map_bytes = descriptor_bytes(keys);
static_assert(keys==9963 && keys%8==3);
inline unsigned key(unsigned plane,unsigned context,unsigned orientation){
    return (std::min(plane,2u)*contexts+context)*9+orientation;
}
struct EncodingRow { uint32_t end[256]{}; };
struct Row {
    uint32_t end[256]{};
    uint8_t first[256];
};
using Grid = std::array<Row,rows>;
inline const uint8_t* weights(unsigned level,unsigned row,bool wide=false){
    return (wide?_binary_wider_bin_start:_binary_universal_bin_start)+keys+1024*(level*rows+row);
}
// A tail has one declared row. Only readers need its inverse lookup.
template<class R>
inline void prepare_row(R& r, unsigned level, unsigned index, bool wide) {
    std::memcpy(r.end, weights(level,index,wide), sizeof(r.end));
    for (unsigned m=1; m<=255; ++m) r.end[m]+=r.end[m-1];
    if constexpr (std::is_same_v<R, Row>) {
        for (unsigned i=0, m=1; i<256; ++i) {
            while (r.end[m] <= (i << 12)) ++m;
            r.first[i]=uint8_t(m);
        }
    }
}
template<class R>
inline void prepare(std::array<R, rows>& grid, unsigned level, bool wide=false) {
    if (level>=128) throw std::runtime_error("Invalid magnitude concentration");
    for (unsigned j=0; j<rows; ++j) prepare_row(grid[j],level,j,wide);
}
inline uint32_t word(const uint8_t* p){
    uint32_t x;
    std::memcpy(&x,p,4);
    return x;
}
struct Record {uint8_t lo,hi,m;};
static_assert(sizeof(Record)==3);
using Histogram=std::array<uint64_t,256>;
struct Collector {
    Histogram* hist;
    std::vector<Record>* out;
    unsigned plane;
    void wide(unsigned context,unsigned order,unsigned actual){
        unsigned i=key(plane,context,std::min(8u,order));
        out->push_back({uint8_t(i),uint8_t(i>>8),uint8_t(std::min(actual,255u))});
        if(actual>=255)out->push_back({uint8_t(actual),255,uint8_t(actual>>8)});
    }
    void add(unsigned context,unsigned orientation,unsigned actual){
        auto i=key(plane,context,orientation);
        ++hist[i][actual];
        out->push_back({uint8_t(i),uint8_t(i>>8),uint8_t(actual)});
    }
};
}
