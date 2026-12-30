#pragma once
#include "WorkerBudget.hpp"
#include "EncoderModel.hpp"
#include "Stripes.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <optional>
#include <exception>
#include <type_traits>
namespace spatial70 {
template <class Sample> struct LumaMiss {
    enum : unsigned {
        code_sign = 1,
        shared_sign = 2,
        negative_label = 4,
        adjusted_odds = 8
    };
    static constexpr unsigned stride = sizeof(Sample) == 1 ? 9 : 17;
    uint16_t context;
    Sample actual;
    uint8_t recent, flags; // One byte holds nine sign contexts and up to 17 neighbour widths.
};
static_assert(sizeof(LumaMiss<uint8_t>) <= 6 && sizeof(LumaMiss<uint16_t>) == 6);
template <unsigned depth, bool scan = false> class ErrorHelper {
    static_assert(!scan || depth == 16);
    using Miss = LumaMiss<Pixel<depth>>;
    using Model = ValueModels<depth>;
    struct Batch {
        std::vector<Miss> misses;
        bool price_next = false;
        Model* model = nullptr;
        entropy::Encoder* coder = nullptr;Stripes* stripe=nullptr;
    };
    std::array<Batch, 2> slots;
    size_t sent = 0, done = 0;
    std::mutex lock;
    std::condition_variable changed;
    bool stop = false;
    std::exception_ptr failure;
    WorkerBudget& budget;
    std::thread worker;
    std::optional<WorkerBudget::Slot> slot;
    template <bool priced> static void consume(Batch& batch) {
        auto& model = *batch.model;
        auto& coder = *batch.coder;
        if constexpr(depth<16)if(batch.stripe){
            for(const auto&r:batch.misses){
                unsigned o=r.recent/Miss::stride;
                if constexpr(depth==8)model.collection.add(r.context,o,r.actual);
                else model.collection.wide(r.context,r.recent%Miss::stride,r.actual);
                if(r.flags&Miss::code_sign)batch.stripe->next().code(model.transmitted[9*r.context+o],r.flags&Miss::negative_label,depth==8?1024:256);
            }
            return;
        }
        for (const auto& r : batch.misses) {
            const unsigned ctx = r.context, orientation = r.recent / Miss::stride;
            const bool label = r.flags & Miss::negative_label;
            if constexpr (depth == 8) {
                model.collection.add(ctx, orientation, r.actual);
                if (r.flags & Miss::code_sign)
                    coder.code(model.sign_probabilities[9 * ctx + orientation], label);
            } else {
                const unsigned order=r.recent%Miss::stride;
                model.collection.wide(ctx,order,r.actual);
                if (!(r.flags & Miss::code_sign)) continue;
                if constexpr (depth == 10 || scan) {
                    coder.code(model.sign_probabilities[9*ctx+orientation],label,256);
                } else {
                    const unsigned e=std::bit_width(unsigned(r.actual))-1;
                    const bool shared = r.flags & Miss::shared_sign;
                    if constexpr (priced) {
                        auto& pool = model.pricing[ctx];
                        (shared ? pool.shared_sign : pool.sign)[e].update(label);
                    }
                    code_label(coder, model.banks[ctx].sign[e][orientation], label, ctx, e, shared, r.flags & Miss::adjusted_odds);
                }
            }
        }
    }
    static void encode(Batch& batch) {
        if constexpr (depth == 16 && !scan) {
            if (batch.price_next) return consume<true>(batch);
        }
        consume<false>(batch);
    }
    void run() {
        try {
            std::unique_lock guard(lock);
            for (;;) {
                changed.wait(guard, [&] { return done != sent || stop; });
                if (done == sent) return;
                auto& batch = slots[done % slots.size()];
                guard.unlock();
                encode(batch);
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
    explicit ErrorHelper(WorkerBudget& workers) : budget(workers) {}
    ~ErrorHelper() {
        if (!worker.joinable()) return;
        {
            std::lock_guard guard(lock);
            stop = true;
        }
        changed.notify_all();
        worker.join();
    }

    // One producer fills the unpublished slot while the helper consumes in FIFO order.
    std::vector<Miss>& acquire(Model& model, entropy::Encoder& coder, bool price_next,Stripes* stripe=nullptr) {
        std::unique_lock guard(lock);
        changed.wait(guard, [&] { return sent - done < slots.size() || failure; });
        if (failure) std::rethrow_exception(failure);
        auto& batch = slots[sent % slots.size()];
        if constexpr (depth == 16 && !scan) batch.price_next = price_next;
        batch.model = &model;
        batch.coder = &coder;batch.stripe=stripe;
        batch.misses.clear();
        return batch.misses;
    }

    template<class OnStart> void publish(const OnStart& on_start) {
        // The first nonempty batch can borrow a worker. Once queued, keep
        // that worker through the drain so later batches cannot overtake it.
        const bool starting = !slot;
        if (starting) {
            auto available = budget.try_take();
            if (!available) return encode(slots[sent % slots.size()]);
            if (!worker.joinable()) worker = std::thread([this] { run(); });
            slot.emplace(std::move(available));
        }
        {
            std::lock_guard guard(lock);
            ++sent;
        }
        changed.notify_all();
        if (starting) on_start();
    }

    // The caller drains before sealing a packet or releasing its borrowed models.
    void finish() {
        if (!slot) return;
        std::unique_lock guard(lock);
        changed.wait(guard, [&] { return sent == done || failure; });
        slot.reset();
        if (failure) std::rethrow_exception(failure);
    }
};
}
