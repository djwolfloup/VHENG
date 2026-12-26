#pragma once
#include <windows.h>
#include <algorithm>
#include <future>
#include <type_traits>
#include "WorkerBudget.hpp"

namespace spatial50 {
class MotionRows {
    PTP_POOL workers = nullptr;
    TP_CALLBACK_ENVIRON environment{};

  public:
    WorkerBudget budget;
    explicit MotionRows(unsigned threads) : budget(threads) {
        if (threads <= 1) return;
        workers = CreateThreadpool(nullptr);
        if (!workers) return;
        // The calling coordinator also processes bands.
        SetThreadpoolThreadMaximum(workers, threads - 1);
        InitializeThreadpoolEnvironment(&environment);
        SetThreadpoolCallbackPool(&environment, workers);
    }
    MotionRows(const MotionRows&) = delete;
    ~MotionRows() {
        if (workers) {
            DestroyThreadpoolEnvironment(&environment);
            CloseThreadpool(workers);
        }
    }

    // Retry a deferred future on an existing worker. Never wait for capacity.
    template<class T> class Retry {
        PTP_WORK work = nullptr;
        WorkerBudget* budget = nullptr;
        std::future<T>* job = nullptr;
        static void CALLBACK start(PTP_CALLBACK_INSTANCE, void* ptr, PTP_WORK) noexcept {
            auto& retry = *static_cast<Retry*>(ptr);
            if (auto slot = retry.budget->try_take()) retry.job->wait();
        }
      public:
        Retry() = default;
        Retry(const Retry&) = delete;
        Retry& operator=(const Retry&) = delete;
        void offer(MotionRows& pool, std::future<T>& pending) {
            if (!pool.workers || !pool.budget.available() ||
                pending.wait_for(std::chrono::seconds(0)) != std::future_status::deferred) return;
            budget = &pool.budget;
            job = &pending;
            work = CreateThreadpoolWork(start, this, &pool.environment);
            if (work) SubmitThreadpoolWork(work);
        }
        void join() noexcept {
            if (!work) return;
            WaitForThreadpoolWorkCallbacks(work, TRUE);
            CloseThreadpoolWork(work);
            work = nullptr;
        }
        ~Retry() { join(); }
    };

    template<class F> void run(int rows, int minimum, F fn) {
        static_assert(std::is_nothrow_invocable_v<F, int, int>);
        const auto spare = budget.available();
        if (!workers || !spare || rows <= minimum) {
            fn(0, rows);
            return;
        }
        struct Job {
            WorkerBudget& budget;
            F& body;
            int rows, band;
            std::atomic<int> next{};
            void consume() noexcept {
                for (;;) {
                    const int first = next.fetch_add(band, std::memory_order_relaxed);
                    if (first >= rows) return;
                    body(first, std::min(rows, first + band));
                }
            }
            static void CALLBACK start(PTP_CALLBACK_INSTANCE, void* ptr, PTP_WORK) noexcept {
                auto& job = *static_cast<Job*>(ptr);
                if (auto slot = job.budget.try_take()) job.consume();
            }
        };
        // Size work from the rows and currently free processors. Recheck
        // capacity when callbacks actually start, since other groups share it.
        const int band = std::max(minimum, rows / int(spare + 1));
        Job job{budget, fn, rows, band};
        auto work = CreateThreadpoolWork(Job::start, &job, &environment);
        if (!work) {
            fn(0, rows);
            return;
        }
        const unsigned helpers = std::min(spare, unsigned((rows - 1) / band));
        for (unsigned i = 0; i < helpers; ++i) SubmitThreadpoolWork(work);
        job.consume();
        WaitForThreadpoolWorkCallbacks(work, TRUE);
        CloseThreadpoolWork(work);
    }
};
}
