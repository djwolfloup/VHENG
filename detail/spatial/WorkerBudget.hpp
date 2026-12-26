#pragma once
#include <atomic>
#include <utility>

namespace spatial50 {
// One budget per encoding operation. Only group coordinators wait for entry.
// Nested work always has an inline path, including on a single logical CPU.
class WorkerBudget {
    std::atomic<unsigned> free;

  public:
    explicit WorkerBudget(unsigned threads) : free(threads) {}
    unsigned available() const noexcept { return free.load(std::memory_order_relaxed); }

    class Slot {
        WorkerBudget* owner;
        friend class WorkerBudget;
        explicit Slot(WorkerBudget* budget) : owner(budget) {}
      public:
        Slot(Slot&& other) noexcept : owner(std::exchange(other.owner, nullptr)) {}
        explicit operator bool() const noexcept { return owner != nullptr; }
        ~Slot() {
            if (owner && !owner->free.fetch_add(1)) owner->free.notify_all();
        }
    };

    Slot try_take() noexcept {
        auto n = available();
        while (n && !free.compare_exchange_weak(n, n - 1)) {}
        return Slot(n ? this : nullptr);
    }
    Slot enter() noexcept {
        for (;;) {
            if (auto slot = try_take()) return slot;
            free.wait(0);
        }
    }
};
}
