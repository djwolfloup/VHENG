#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <functional>
#include <future>
#include <mutex>
#include <vector>

namespace reader_spatial70 {
// Shares include the coordinator. Retire only after the queue is empty and the
// retiring team's tasks and helpers have finished. Surviving shares only grow.
using WorkerShare = std::atomic<size_t>;
class DecodeBudget {
    std::mutex mutex;
    std::vector<WorkerShare> shares;
  public:
    DecodeBudget(size_t groups, size_t threads) : shares(groups) {
        for (size_t i=0; i<groups; ++i)
            shares[i].store(threads/groups + (i < threads%groups), std::memory_order_relaxed);
    }
    const WorkerShare& operator[](size_t i) const { return shares[i]; }
    void retire(size_t i) {
        std::lock_guard lock(mutex);
        const auto freed = shares[i].exchange(0, std::memory_order_relaxed);
        for (size_t n=0; n<freed; ++n) {
            WorkerShare* least = nullptr;
            for (auto& slot : shares) {
                const auto count = slot.load(std::memory_order_relaxed);
                if (count && (!least || count < least->load(std::memory_order_relaxed))) least = &slot;
            }
            if (!least) break;
            least->fetch_add(1, std::memory_order_relaxed);
        }
    }
};

// The caller owns lane zero. All assignments stay fixed until the frame ends.
// All borrowed frame data remains alive until every lane has stopped using it.
class DecodeTeam {
    const WorkerShare& share;
    std::mutex mutex;
    std::condition_variable ready, finished;
    std::vector<std::future<void>> helpers;
    std::function<void(size_t)> work;
    std::exception_ptr failure;
    size_t generation = 0, pending = 0;
    bool stopping = false;

    void execute(size_t lane) {
        try {
            work(lane);
        } catch (...) {
            std::lock_guard lock(mutex);
            if (!failure) failure = std::current_exception();
        }
    }

    void serve(size_t lane, size_t seen) {
        std::unique_lock lock(mutex);
        for (;;) {
            ready.wait(lock, [&] { return stopping || seen != generation; });
            if (stopping) return;
            seen = generation;
            lock.unlock();
            execute(lane);
            lock.lock();
            if (--pending == 0) finished.notify_one();
        }
    }

  public:
    explicit DecodeTeam(const WorkerShare& allocation) : share(allocation) {}

    template <class F> void run(size_t tasks, F decode) {
        const size_t stride = std::min(tasks, share.load(std::memory_order_relaxed));
        // New helpers start at the last completed generation, never at a stale job.
        if (stride > helpers.size()+1) {
            helpers.reserve(stride-1);
            for (size_t i=helpers.size()+1; i<stride; ++i)
                helpers.emplace_back(std::async(std::launch::async, &DecodeTeam::serve, this, i, generation));
        }
        auto lane = [&](size_t i) {
            for (; i < tasks; i += stride) decode(i);
        };
        if (helpers.empty()) return lane(0);

        std::unique_lock lock(mutex);
        work = std::ref(lane);
        pending = helpers.size();
        ++generation;
        lock.unlock();
        ready.notify_all();
        execute(0);
        lock.lock();
        finished.wait(lock, [&] { return pending == 0; });
        work = {};
        if (failure) std::rethrow_exception(failure);
    }

    ~DecodeTeam() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        ready.notify_all();
        for (auto& helper : helpers) helper.wait();
    }
};
} // namespace reader_spatial70
