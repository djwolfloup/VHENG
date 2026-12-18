#pragma once
#include "BorrowRoles.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <exception>
#include <type_traits>
namespace spatial50 {
template <class Sample> struct LumaMiss {
    enum : unsigned {
        code_sign = 1,
        shared_sign = 2,
        negative_label = 4,
        adjusted_odds = 8,
        temporal_tile = 16,
        busy = 32
    };
    static constexpr unsigned stride = sizeof(Sample) == 1 ? 9 : 17;
    uint16_t context;
    Sample actual, limit;
    uint8_t recent, flags; // One byte holds nine sign contexts and up to 17 neighbour widths.
};
static_assert(sizeof(LumaMiss<uint8_t>) == 6 && sizeof(LumaMiss<uint16_t>) == 8);
template <unsigned depth> class ErrorHelper {
    using Miss = LumaMiss<Pixel<depth>>;
    using Model = ValueModels<depth>;
    struct Batch {
        std::vector<Miss> misses;
        Model* model = nullptr;
        entropy::Encoder* coder = nullptr;
    };
    std::array<Batch, 2> slots;
    size_t sent = 0, done = 0;
    std::mutex lock;
    std::condition_variable changed;
    bool stop = false;
    std::exception_ptr failure;
    std::thread worker;
    void consume(Batch& batch) {
        auto& model = *batch.model;
        auto& coder = *batch.coder;
        for (const auto& r : batch.misses) {
            const unsigned ctx = r.context, order = r.recent % Miss::stride;
            unsigned e;
            magnitude<true, true>(coder, model, ctx, order, r.limit, r.actual, r.flags & Miss::temporal_tile,
                                  r.flags & Miss::busy, e);
            if (!(r.flags & Miss::code_sign)) continue;
            const bool shared = r.flags & Miss::shared_sign, label = r.flags & Miss::negative_label;
            auto& pool = model.pricing[ctx];
            (shared ? pool.shared_sign : pool.sign)[e].update(label);
            auto& p = model.banks[ctx].sign[e][r.recent / Miss::stride];
            code_label(coder, p, label, ctx, e, shared, r.flags & Miss::adjusted_odds);
        }
    }
    void run() {
        try {
            std::unique_lock guard(lock);
            for (;;) {
                changed.wait(guard, [&] { return done != sent || stop; });
                if (done == sent) return;
                auto& batch = slots[done % slots.size()];
                guard.unlock();
                {
                    ActiveRole active;
                    consume(batch);
                }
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
    ErrorHelper() : worker([this] { run(); }) {}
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
        changed.wait(guard, [&] { return sent - done < slots.size() || failure; });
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
        changed.wait(guard, [&] { return sent == done || failure; });
        if (failure) std::rethrow_exception(failure);
    }
};
}
