#pragma once
#include "BorrowRoles.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <exception>
#include <type_traits>
namespace spatial50 {
template<class Sample> struct LumaMiss {
    enum : unsigned { code_sign=1, shared_sign=2, negative_label=4, adjusted_odds=8, temporal_tile=16, busy=32 };
    uint16_t context;
    Sample actual, limit;
    uint8_t recent, flags; // recent packs the neighbour bit width below the sign context.
};
static_assert(sizeof(LumaMiss<uint8_t>)==6 && sizeof(LumaMiss<uint16_t>)==8);
template<unsigned depth> class ErrorHelper {
    using Miss=LumaMiss<Pixel<depth>>;
    using Model=ValueModels<depth>;
    struct Batch {
        std::vector<Miss> misses;
        Model *model=nullptr;
        entropy::Encoder* coder=nullptr;
    };
    std::array<Batch,2> slots;
    size_t sent=0,done=0;
    std::mutex lock;
    std::condition_variable changed;
    bool stop=false;
    std::exception_ptr failure;
    std::thread worker;
    void consume(Batch& batch){
        for(auto r:batch.misses){
            auto& model=*batch.model;
            const auto k=r.context;
            auto& b=model.banks[k];
            unsigned e=0;
            const unsigned order=r.recent&15;
            const unsigned recent=std::min(order,3u);
            while((2u<<e)<=r.limit){
                const bool more=r.actual>=(2u<<e);
                auto& p=e<2 && recent?model.density[k][3*e+recent-1]:b.exponent[e];
                if(e==0){
                    const bool temporal=r.flags & Miss::temporal_tile;
                    auto& bank=(r.flags & Miss::busy)?(temporal?model.temporal_busy:model.spatial_busy)
                                                      :(temporal?model.temporal_first:model.spatial_first);
                    auto& selected=bank[k][recent];
                    batch.coder->put(more,selected);
                    shorten(selected);
                    p.update(more); // Advance the pooled history used for tile pricing.
                }else if(e>=2){
                    batch.coder->put(more,model.exponent_band[k*depth+e][magnitude_band(order,e)]);
                    p.update(more);
                }else batch.coder->put(more,p);
                if(e<2)shorten(p);
                if(!more)break;
                ++e;
            }
            int m=1<<e;
            for(unsigned j=e;j--;){
                const int n=1<<j;
                if(m+n>r.limit)continue;
                const bool set=r.actual&n;
                batch.coder->put(set,b.suffix[j]);
                if(set)m+=n;
            }
            if(!(r.flags & Miss::code_sign))continue;
            const bool shared=r.flags & Miss::shared_sign,label=r.flags & Miss::negative_label;
            auto& pool=shared?model.sign[k*depth+e]:b.sign[e];
            pool.update(label);
            auto& output=model.sign_band[k*depth+e][r.recent>>4];
            const unsigned odds=e<8 && (r.flags & Miss::adjusted_odds)?tie_odds[(k*8+e)*2+shared]:65536u;
            if(odds!=65536u){
                const uint64_t zeros=uint64_t(output.zero)*65536u,total=zeros+uint64_t(output.one)*odds;
                const auto z=std::clamp<uint64_t>((1023*zeros+total/2)/total,1,1022);
                Probability priced{uint16_t(z),uint16_t(1023-z)};
                batch.coder->put(label,priced);output.update(label);
            }else batch.coder->put(label,output);
        }
    }
    void run() {
        try {
            std::unique_lock guard(lock);
            for (;;) {
                changed.wait(guard, [&]{ return done != sent || stop; });
                if (done == sent) return;
                auto& batch = slots[done % slots.size()];
                guard.unlock();
                {ActiveRole active;consume(batch);}
                guard.lock();
                ++done;
                changed.notify_all();
            }
        } catch (...) {
            std::lock_guard guard(lock);
            failure = std::current_exception();
            changed.notify_all();
        }
    }

public:
    ErrorHelper() : worker([this]{ run(); }) {}
    ~ErrorHelper() {
        {
            std::lock_guard guard(lock);
            stop = true;
        }
        changed.notify_all();
        worker.join();
    }

    // One producer fills the unpublished slot while the helper consumes in FIFO order.
    std::vector<Miss>& acquire(Model& model, entropy::Encoder& coder) {
        std::unique_lock guard(lock);
        changed.wait(guard, [&]{ return sent - done < slots.size() || failure; });
        if (failure) std::rethrow_exception(failure);
        auto& batch = slots[sent % slots.size()];
        batch.model = &model;
        batch.coder = &coder;
        batch.misses.clear();
        return batch.misses;
    }

    void publish() {
        {
            std::lock_guard guard(lock);
            ++sent;
        }
        changed.notify_all();
    }

    // The caller drains before sealing a packet or releasing its borrowed models.
    void finish() {
        std::unique_lock guard(lock);
        changed.wait(guard, [&]{ return sent == done || failure; });
        if (failure) std::rethrow_exception(failure);
    }
};
}
