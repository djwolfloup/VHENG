#pragma once
#include "ErrorHelper.hpp"
#include <immintrin.h>
#include "Raster.hpp"

namespace spatial70 {

struct ValuePacket {
    Bytes zeros, errors;
    size_t trial=0;
    size_t size() const { return trial?trial:zeros.size()+errors.size(); }
};

// Each thread writes only its own arithmetic state and vector header.
// Packet payloads remain in their original allocations after the handoff.
struct Streams {
    struct alignas(64) Stream {
        Bytes bytes;
        entropy::Encoder coder{bytes};
    };
    Stream zeros, errors;
    Stripes stripe;
    size_t open_size=0;
    ValuePacket wave_seal(){
        auto signs=stripe.seal();
        return {std::move(zeros.bytes),std::move(signs),open_size};
    }
    entropy::Encoder& zero() { return zeros.coder; }
    entropy::Encoder& error() { return errors.coder; }
    ValuePacket seal() {
        zero().finish();error().finish();
        return {std::move(zeros.bytes),std::move(errors.bytes)};
    }
    template<unsigned depth> ValuePacket seal(ValueModels<depth>& model,bool primary) {
        size_t trial=0;
        if constexpr(depth<16){
            auto& w=model.direct.front();
            if(depth==10 && primary && w.opening){zero().finish();trial=zeros.bytes.size();}
            zeros.bytes=w.finish();
        } else zero().finish();
        error().finish();
        if(trial)trial+=errors.bytes.size();
        return {std::move(zeros.bytes), std::move(errors.bytes),trial};
    }
};

template <bool first, bool indexed = false, bool priced = false, bool scan = false, bool direct = first, unsigned depth, class Errors>
void raster_row(const Plane<depth>& native, Shape shape, ValueModels<depth>& model, const Plane<depth>& ref, const Bytes& tiles,
                entropy::Encoder& zero, Errors& errors, int row, int ceiling, Region region) {
    RasterRow<first, indexed, depth, false, true, scan> raster(native, shape, region, row, model);
    unsigned address=0,high=0;
    auto publish=[&](unsigned a){
        if constexpr(depth<16 && direct){
            auto& w=model.direct.front();
            w.record((first?direct153::maps[depth==10][0]:model.secondary_map)[address],a);
            if constexpr(first){
                if(depth==10 && w.opening)zero.pair(model.pairs[address],a);
                else model.pairs[address].update(a);
            }
        } else zero.pair(model.pairs[address],a);
    };
    for (int x = 0; x < raster.w; ++x) {
        const size_t i = raster.start + x;
        const auto context = raster.predict(x, ref, tiles);
        const int pred = context.value(ref, i, ceiling);
        const int error = int(native[i]) - pred;
        const bool nz = error != 0;
        if constexpr (depth == 8 && !indexed) {
            if (!(x & 1)) {
                address = 9*std::abs(context.key) + sign_context(raster.previous_sign, model.signs[x], context.key);
                high = unsigned(nz) << 1;
                if (x+1 == raster.w) publish(high);
            } else publish(high | unsigned(nz));
        } else {
            if (!(x & 1)) {
                address = raster.pair_address(x, context, pred, scan);
                high = unsigned(nz) << 1;
                if (x+1 == raster.w) publish( high);
            } else publish( high | unsigned(nz));
            if constexpr (depth == 16 && priced) {
                const auto info = raster.template lookup<true>(i,x,context,indexed && pred == 0);
                model.zero[info.index].update(nz,256);
                raster.advance(raster.state[x],nz);
            }
        }
        if (nz) {
            const auto miss = raster.nonzero(x, pred, ceiling, context.key);
            const unsigned actual = std::abs(error);
            const bool label = (error < 0) != miss.invert;
            if constexpr (first) {
                using Miss = typename Errors::value_type;
                unsigned flags = miss.needs_sign(actual) * Miss::code_sign + label * Miss::negative_label;
                if constexpr (depth == 16 && !scan)
                    flags += miss.shared() * Miss::shared_sign + context.tie * Miss::adjusted_odds;
                errors.push_back({uint16_t(miss.context), Pixel<depth>(actual),
                                  uint8_t(miss.order + Miss::stride * miss.orientation), uint8_t(flags)});
            } else if constexpr (depth == 8) {
                model.collection.add(miss.context, miss.orientation, actual);
                if (miss.needs_sign(actual))
                    errors.code(model.sign_probabilities[9 * miss.context + miss.orientation], label);
            } else {
                model.collection.wide(miss.context,miss.order,actual);
                if (miss.needs_sign(actual)) {
                    if constexpr (depth == 10)
                        errors.code(model.sign_probabilities[9*miss.context+miss.orientation],label,256);
                    else {
                        unsigned e=std::bit_width(actual)-1;
                        code_label(errors,model.banks[miss.context].sign[e][miss.orientation],label,miss.context,e,miss.shared(),context.tie);
                    }
                }
            }
        }
        if constexpr (scan) {
            raster.previous_sign = (error > 0) - (error < 0);
            model.signs[x] = raster.pack(std::min<unsigned>(8u, std::bit_width(unsigned(std::abs(error)))), raster.previous_sign);
        } else if constexpr(depth==8) model.signs[x]=raster.previous_sign=(error>0)-(error<0);
        else raster.record(raster.state[x], error);
    }
}

#include "Order167.hpp"
template<bool primary,bool direct,unsigned depth,class Publish>
void wave_region(const Plane<depth>& native,Shape shape,Region region,ValueModels<depth>& model,
                 const Plane<depth>& ref,const Bytes& tiles,Streams& streams,int ceiling,Publish publish,bool price_next=false){
    if(!__builtin_cpu_supports("avx2")||!__builtin_cpu_supports("bmi2"))throw std::runtime_error("Staggered encoding needs AVX2 and BMI2");

    const int w=region.width;
    if constexpr(direct)if(model.direct.empty()){
        model.direct.resize(1);
        model.direct.front().data.reserve(region.samples()/2);
    }
    const bool trial=primary&&depth==10&&model.direct.front().opening;
    if(model.transmitted.empty())model.transmitted=model.sign_probabilities;

    using T=Pixel<depth>;
    const int s=w+32;
    order167::Data<T> b{w,0,s,ceiling,!primary,model.relative_steps,model.shifted_bytes,model.odd_row_offset,
       std::vector<T>(size_t(9)*s),std::vector<T>(size_t(9)*s),std::vector<int16_t>(s+32),tiles};
    std::vector<uint16_t> pairs(primary?4*s:0),signs(primary?8*s:0);
    Stripes adaptive;
    for(int y=region.y;y<region.end_row;y+=8){
        b.first=y==region.y;b.h=std::min(8,region.end_row-y);
        b.tile=(y/16)*shape.cols+region.x/16;
        bool temporal=false;
        for(int x=0;x<w;x+=16)if(b.temporal(0,x)){temporal=true;break;}
        for(int j=b.first?0:-1;j<b.h;j++){
            size_t src=size_t(y+j)*shape.w+region.x;
            std::copy_n(native.data()+src,w,b.out.data()+b.at(j));
            if(temporal)std::copy_n(ref.data()+src,w,b.ref.data()+b.at(j));
        }
        publish([&](auto emit){
            if(temporal)order167::band<true,primary,direct,depth>(b,model,adaptive,emit,pairs.data(),signs.data());
            else order167::band<false,primary,direct,depth>(b,model,adaptive,emit,pairs.data(),signs.data());
        });
        if constexpr(primary){
            if(trial)order167::price_rows<depth,true>(b,model,streams,pairs.data(),signs.data());
            else if(price_next)order167::price_rows<depth,false>(b,model,streams,pairs.data(),signs.data());
        }
    }
    if(trial){streams.zero().finish();streams.error().finish();streams.open_size=streams.zeros.bytes.size()+streams.errors.bytes.size();}
    if constexpr(direct)streams.zeros.bytes=model.direct.front().finish(true);
    else streams.zeros.bytes=adaptive.seal();
}


// Each published slot retains its own model and error coder until consumed.
template <bool indexed, bool priced, unsigned depth, class OnStart, bool scan>
void submit_region(const Plane<depth>& native, Shape shape, Region region, ValueModels<depth>& model,
                 const Plane<depth>& ref, const Bytes& tiles, ErrorHelper<depth, scan>& helper,
                 entropy::Encoder& zeros, entropy::Encoder& errors, int ceiling, const OnStart& on_start) {
    if constexpr(depth<16)if(model.direct.empty()){
        model.direct.resize(1);
        model.direct.front().data.reserve(size_t(region.end_row-region.y)*((region.width+1)/2));
    }
    if (depth == 8 || scan) model.signs.assign(region.width, 0);
    else model.history.assign(region.width, {});
    for (int row = region.y; row < region.end_row;) {
        const int last = std::min(region.end_row, row + 8);
        auto& batch = helper.acquire(model, errors, priced);
        batch.reserve(size_t(last - row) * region.width);
        for (int y = row; y < last; ++y)
            raster_row<true, indexed, priced, scan>(native, shape, model, ref, tiles, zeros, batch, y, ceiling, region);
        if (!batch.empty()) helper.publish(on_start);
        row = last;
    }
}

// Keep every arithmetic stream alive until the single ordered helper has drained.
struct NoRetry { void operator()() const {} };
template <bool indexed = false, unsigned depth, bool scan, class OnStart = NoRetry>
void encode_primary(const Plane<depth>& native, Shape shape, std::span<const Region> regions,
                    std::span<ValueModels<depth>> models, const Plane<depth>& ref, const Bytes& tiles,
                    ErrorHelper<depth, scan>& helper, ValuePacket* dest, bool price_next, int ceiling = (1 << depth) - 1, const OnStart& on_start = {}) {
    std::array<Streams, quadrants> streams;
    auto submit = submit_region<indexed, false, depth, OnStart, scan>;
    if constexpr (!scan && depth == 16)
        if (price_next) submit = submit_region<indexed, true, depth, OnStart, scan>;
    try {
        for (size_t r = 0; r < regions.size(); ++r){
            if constexpr(depth<16)if(regions[r].width%16==0){
                auto& s=streams[r];
                wave_region<true,true>(native,shape,regions[r],models[r],ref,tiles,s,ceiling,[&](auto visit){
                    auto& batch=helper.acquire(models[r],s.error(),false,&s.stripe);
                    batch.reserve(size_t(regions[r].width)*8);
                    visit([&](auto& miss){batch.push_back(miss);});
                    if(!batch.empty())helper.publish(on_start);
                },price_next);
                continue;
            }
            submit(native, shape, regions[r], models[r], ref, tiles, helper, streams[r].zero(), streams[r].error(),
                   ceiling, on_start);
        }
    } catch (...) {
        helper.finish();
        throw;
    }
    helper.finish();
    for (size_t r = 0; r < regions.size(); ++r) dest[r] = depth<16 && regions[r].width%16==0 ? streams[r].wave_seal() : streams[r].seal(models[r],true);
}

// Keep the growing vectors local to the worker until both packets are sealed.
template <bool direct=false,unsigned depth>
ValuePacket encode_secondary(const Plane<depth>& plane, Shape shape, ValueModels<depth>& model,
                             const Plane<depth>& ref, const Bytes& tiles, Region region) {
    Streams streams;
    if constexpr(depth<16)if(region.width%16==0){
        wave_region<false,direct>(plane,shape,region,model,ref,tiles,streams,(1<<depth)-1,[&](auto visit){
            visit([&](auto& r){
                using M=LumaMiss<Pixel<depth>>;
                unsigned o=r.recent/M::stride;
                if constexpr(depth==8)model.collection.add(r.context,o,r.actual);
                else model.collection.wide(r.context,r.recent%M::stride,r.actual);
                if(r.flags&M::code_sign)streams.stripe.next().code(model.transmitted[9*r.context+o],r.flags&M::negative_label,depth==8?1024:256);
            });
        });
        return streams.wave_seal();
    }
    if constexpr(direct)if(model.direct.empty()){
        model.direct.resize(1);
        model.direct.front().data.reserve(size_t(shape.h)*((shape.w+1)/2));
    }
    if constexpr (depth == 8) model.signs.assign(shape.w, 0);
    else model.history.assign(shape.w, {});
    for (int y = region.y; y < region.end_row; ++y)
        raster_row<false,false,false,false,direct>(plane, shape, model, ref, tiles, streams.zero(), streams.error(), y,
                          (1 << depth) - 1, region);
    if constexpr(direct)return streams.seal(model,false);
    else return streams.seal();
}

} // namespace spatial70
