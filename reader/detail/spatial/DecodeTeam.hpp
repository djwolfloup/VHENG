#pragma once
#include <condition_variable>
#include <exception>
#include <functional>
#include <future>
#include <mutex>
#include <vector>

namespace reader_spatial50 {
// The calling thread owns lane zero. Each helper keeps the same stride for the group.
// All borrowed frame data remains alive until every lane has stopped using it.
class DecodeTeam {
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

    void serve(size_t lane) {
        size_t seen = 0;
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
    // Start only after construction, so a partial launch is also joined on failure.
    void start(size_t count) {
        helpers.reserve(count);
        for (size_t i = 1; i <= count; ++i)
            helpers.emplace_back(std::async(std::launch::async, &DecodeTeam::serve, this, i));
    }

    template <class F> void run(size_t tasks, F decode) {
        const size_t stride = helpers.size() + 1;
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
} // namespace reader_spatial50
