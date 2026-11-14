#pragma once
#include "callback-dispatch.hpp"
namespace ff4 {
// Unwound running-owner SleepThreadCB path only: no wake credits or ready
// competitor, no nested wait, elapsed callback, or already-sleeping owner.
struct CallbackSleepContinuation {
    struct Saved {
        std::uint32_t owner;
        std::uint64_t time;
        psprecomp::AllegrexContext cpu;
        psprecomp::RuntimeExecutionContextToken identity;
    };
    std::optional<Saved> saved;
    unsigned resumed=0;
    static bool eligible(const ThreadServices &threads,std::uint32_t owner) {
        const auto found=threads.threads.find(owner);
        if(found==threads.threads.end())return false;
        const auto &t=found->second;
        return t.started && t.running && !t.ready && !t.sleeping && !t.wakeup_count &&
            !t.waiting_umd && !t.waiting_semaphore && !t.delay_until && !t.vblank_wait &&
            threads.allow_idle_sleep && threads.allow_wait_switches &&
            threads.ready_queue.empty() && !threads.ready_id && !threads.pending_handoff &&
            !threads.pending_idle_sleep && !threads.pending_idle_delay &&
            threads.has_pending_callbacks && threads.can_handoff && threads.can_handoff();
    }
    bool arm(psprecomp::Runtime &rt,const ThreadServices &threads,const CallbackServices &callbacks,
             std::uint32_t import_pc) {
        const auto owner=threads.current_id();
        if(saved || !rt.stopped() || rt.stop_reason()!="SleepThreadCB callback delivery unimplemented" ||
            !owner || rt.cpu().pc!=import_pc || !rt.has_function(import_pc) ||
            !eligible(threads,*owner) || !callbacks.pending_for(*owner) ||
            psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner))return false;
        saved=Saved{*owner,threads.virtual_us,rt.cpu(),psprecomp::capture_runtime_execution_context()};
        return true;
    }
    bool resume(psprecomp::Runtime &rt,ThreadServices &threads,const CallbackServices &callbacks) {
        if(!saved || !rt.stopped() || rt.stop_reason()!="Callback probe completed; wait continuation unimplemented" ||
            threads.current_id()!=saved->owner || !eligible(threads,saved->owner) ||
            callbacks.pending_for(saved->owner) || threads.virtual_us!=saved->time ||
            !ThreadServices::same_context(rt.cpu(),saved->cpu) ||
            !psprecomp::runtime_execution_context_matches(saved->identity))return false;
        auto expected=saved->cpu;expected.set_gpr(2,0);expected.pc=expected.gpr[31];
        // Re-enter the real import wrapper. The existing handler stages sleep;
        // it must not return to game code or run another thread here.
        rt.run(saved->cpu.pc,10000);
        if(rt.stop_reason()!="Idle sleep pending" || threads.pending_idle_sleep!=saved->owner ||
            threads.current_id()!=saved->owner || threads.virtual_us!=saved->time ||
            threads.pending_handoff || threads.pending_idle_delay ||
            !ThreadServices::same_context(rt.cpu(),expected) ||
            !ThreadServices::same_context(threads.threads.at(saved->owner).context,expected))return false;
        saved.reset();++resumed;return true;
    }
};
}
