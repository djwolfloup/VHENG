#pragma once
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <vector>
#include "BorrowRoles.hpp"
#include <thread>
#include <type_traits>

namespace spatial50 {
class MotionRows {
    PTP_POOL workers=nullptr;
    TP_CALLBACK_ENVIRON normal{};
    unsigned helpers=0;
public:
    explicit MotionRows(bool enabled){
        if(!enabled)return;
        const auto cpus=std::thread::hardware_concurrency();
        if(cpus>6)workers=CreateThreadpool(nullptr);
        if(workers){
            helpers=cpus-6;
            SetThreadpoolThreadMaximum(workers,helpers);
            InitializeThreadpoolEnvironment(&normal);
            SetThreadpoolCallbackPool(&normal,workers);
        }
    }
    MotionRows(const MotionRows&)=delete;
    ~MotionRows(){
        if(workers){DestroyThreadpoolEnvironment(&normal);CloseThreadpool(workers);}
    }
    class Job {
        PTP_WORK work=nullptr,loan=nullptr;
        static constexpr int reserve=6;
        static void CALLBACK borrow_callback(PTP_CALLBACK_INSTANCE,void* ptr,PTP_WORK) noexcept {
            auto& job=*static_cast<Job*>(ptr);
            int used=charged_roles.load();
            do { if(used>=reserve)return; } while(!charged_roles.compare_exchange_weak(used,used+1));
            while(charged_roles.load()<=reserve){
                const int i=job.next.fetch_add(1,std::memory_order_relaxed);
                if(i>=job.count)break;
                job.body(job.context,i*job.band,std::min(job.rows,(i+1)*job.band));
            }
            --charged_roles;
        }
        void drain_loan() noexcept {
            if(loan){WaitForThreadpoolWorkCallbacks(loan,TRUE);CloseThreadpoolWork(loan);loan=nullptr;}
        }
        void* context;
        void (*body)(void*,int,int) noexcept;
        const int rows,band,count;
        std::atomic<int> next{};
        void consume() noexcept {
            for(int i=next.fetch_add(1,std::memory_order_relaxed);i<count;i=next.fetch_add(1,std::memory_order_relaxed)){
                body(context,i*band,std::min(rows,(i+1)*band));
            }
        }
        static void CALLBACK callback(PTP_CALLBACK_INSTANCE,void* ptr,PTP_WORK) noexcept {
            auto& j=*static_cast<Job*>(ptr);
            j.consume();
        }
    public:
        Job(MotionRows& p,int n,int minimum,void* ctx,void (*fn)(void*,int,int) noexcept)
        :context(ctx),body(fn),rows(n),band(std::max(minimum,n/int(4*(p.helpers+1)))),
         count((n+band-1)/band){
            work=CreateThreadpoolWork(callback,this,&p.normal);
            if(work){
                const auto lanes=std::min<unsigned>(p.helpers,count-1);
                for(unsigned i=0;i<lanes;++i)SubmitThreadpoolWork(work);
                const int available=std::min(reserve-charged_roles.load(),count-next.load()-1);
                if(available>0){
                    loan=CreateThreadpoolWork(borrow_callback,this,nullptr);
                    if(loan)for(int i=0;i<available;++i)SubmitThreadpoolWork(loan);
                }
            }
        }
        Job(const Job&)=delete;
        void finish() noexcept {
            consume();
            drain_loan();
            if(work){WaitForThreadpoolWorkCallbacks(work,TRUE);CloseThreadpoolWork(work);work=nullptr;}
        }
        ~Job(){
            drain_loan();
            if(work){WaitForThreadpoolWorkCallbacks(work,TRUE);CloseThreadpoolWork(work);}
        }
    };
    template<class F>void run(int rows,int minimum,F fn){
        static_assert(std::is_nothrow_invocable_v<F,int,int>);
        if(!workers || rows<=minimum){fn(0,rows);return;}
        Job job(*this,rows,minimum,&fn,[](void* f,int a,int b) noexcept {(*static_cast<F*>(f))(a,b);});
        job.finish();
    }
};
}
