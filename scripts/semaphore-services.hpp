#pragma once
#include "thread-services.hpp"
#include "callback-services.hpp"
namespace ff4 {
// Observed FIFO binary-semaphore contract only. No timeouts, cancellation,
// deletion, priority-ordered semaphores or callback execution are implemented.
struct SemaphoreServices {
    struct Semaphore { std::string name; std::uint32_t count; std::deque<std::uint32_t> waiters; };
    ThreadServices &threads;
    CallbackServices &callbacks;
    std::map<std::uint32_t,Semaphore> objects;
    std::uint32_t next_id=0x4000;
    unsigned creates=0,acquires=0,signals=0,blocks=0,wakes=0;
    void wait(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx,bool process_callbacks) {
        const auto wanted=ctx.gpr[5];
        if (!wanted || wanted>0x7fffffff) { ctx.set_gpr(2,0x800201bd); return; }
        const auto found=objects.find(ctx.gpr[4]);
        if (found==objects.end()) { ctx.set_gpr(2,0x80020199); return; }
        if (wanted>1) { ctx.set_gpr(2,0x800201bd); return; }
        if (ctx.gpr[6]) { rt.stop("Semaphore timeout contract unimplemented"); return; }
        const auto id=threads.current_id();
        if (!id) { rt.stop("Semaphore wait requires one running thread"); return; }
        if (process_callbacks && callbacks.pending_for(*id)) {
            rt.stop("Semaphore callback delivery unimplemented"); return;
        }
        auto &semaphore=found->second;
        if (semaphore.count==1 && semaphore.waiters.empty()) {
            semaphore.count=0; ++acquires; ctx.set_gpr(2,0); return;
        }
        if (std::find(semaphore.waiters.begin(),semaphore.waiters.end(),*id)!=semaphore.waiters.end()) {
            rt.stop("Duplicate semaphore wait state"); return;
        }
        if (!threads.request_wait(rt,ctx,ThreadServices::WaitKind::semaphore,found->first)) return;
        semaphore.waiters.push_back(*id); ++blocks;
    }
    bool cancel_pending_wait(std::uint32_t semaphore_id,std::uint32_t waiter_id) {
        const auto found=objects.find(semaphore_id);
        if (found==objects.end()) return false;
        auto &waiters=found->second.waiters;
        const auto it=std::find(waiters.begin(),waiters.end(),waiter_id);
        if (it==waiters.end()) return false;
        waiters.erase(it);
        if (blocks) --blocks;
        return true;
    }
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("ThreadManForUser",0xd6da4ba1,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto name=ctx.gpr[4],attr=ctx.gpr[5],initial=ctx.gpr[6],maximum=ctx.gpr[7];
                if (!name) { ctx.set_gpr(2,0x80020001); return; }
                if (attr>=0x200) { ctx.set_gpr(2,0x80020191); return; }
                if (attr!=0 || initial>1 || maximum!=1 || ctx.gpr[8]) {
                    rt.stop("Unsupported semaphore creation attributes/counts/options"); return;
                }
                std::string text;
                for (unsigned i=0;i<31;++i) {
                    const auto address=static_cast<std::uint64_t>(name)+i;
                    if (address>0xffffffff || !rt.memory().contains(static_cast<std::uint32_t>(address))) {
                        rt.stop("Unsupported semaphore name address"); return;
                    }
                    const auto c=rt.memory().load8(static_cast<std::uint32_t>(address));
                    if (!c) break;
                    text.push_back(static_cast<char>(c));
                }
                if (next_id>=0x5000) { rt.stop("Diagnostic semaphore ID capacity exhausted"); return; }
                const auto id=next_id++; objects.emplace(id,Semaphore{text,initial,{}});
                ++creates; ctx.set_gpr(2,id);
            });
        rt.register_hle("ThreadManForUser",0x4e3a1105,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx){wait(rt,ctx,false);});
        rt.register_hle("ThreadManForUser",0x6d212bac,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx){wait(rt,ctx,true);});
        rt.register_hle("ThreadManForUser",0x3f53e640,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto found=objects.find(ctx.gpr[4]);
                if (found==objects.end()) { ctx.set_gpr(2,0x80020199); return; }
                if (ctx.gpr[5]!=1) { rt.stop("Unsupported semaphore signal count"); return; }
                auto &semaphore=found->second;
                if (semaphore.waiters.empty()) {
                    if (semaphore.count==1) { ctx.set_gpr(2,0x800201ae); return; }
                    semaphore.count=1;
                } else {
                    if (semaphore.count!=0) { rt.stop("Inconsistent binary semaphore wait count"); return; }
                    if (!threads.wake_semaphore_waiter(rt,ctx,semaphore.waiters.front(),found->first)) return;
                    semaphore.waiters.pop_front(); ++wakes; // token directly granted to waiter
                }
                ++signals; ctx.set_gpr(2,0);
            });
    }
};
}
