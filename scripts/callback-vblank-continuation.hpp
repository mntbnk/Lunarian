#pragma once
#include "callback-dispatch.hpp"
namespace ff4 {
// Initial running-owner vblank-CB path only. Callback execution must leave time
// unchanged; no already-waiting owner, nested wait or elapsed callback is modeled.
struct CallbackVblankContinuation {
    struct Saved {
        std::uint32_t owner;
        std::uint64_t time,deadline;
        psprecomp::AllegrexContext cpu;
        psprecomp::RuntimeExecutionContextToken identity;
    };
    std::optional<Saved> saved;
    unsigned resumed=0;
    bool arm(psprecomp::Runtime &rt,const ThreadServices &threads,const CallbackServices &callbacks,
             std::uint32_t import_pc) {
        const auto owner=threads.current_id(); const auto deadline=threads.next_vblank_deadline(threads.virtual_us);
        if (saved || !rt.stopped() || rt.stop_reason()!="Unsupported vblank callback/deadline state" ||
            !owner || rt.cpu().pc!=import_pc || !rt.has_function(import_pc) || !deadline ||
            threads.pending_handoff || !threads.can_handoff || !threads.can_handoff() ||
            !callbacks.pending_for(*owner) || threads.threads.at(*owner).delay_until ||
            psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner)) {
            rt.stop("Unsupported callback vblank arm state"); return false;
        }
        saved=Saved{*owner,threads.virtual_us,*deadline,rt.cpu(),psprecomp::capture_runtime_execution_context()};
        return true;
    }
    bool resume(psprecomp::Runtime &rt,ThreadServices &threads,const CallbackServices &callbacks) {
        if (!saved || !rt.stopped() || rt.stop_reason()!="Callback probe completed; wait continuation unimplemented" ||
            threads.current_id()!=saved->owner || threads.pending_handoff ||
            !threads.can_handoff || !threads.can_handoff() || callbacks.pending_for(saved->owner) ||
            threads.virtual_us!=saved->time || threads.next_vblank_deadline(threads.virtual_us)!=saved->deadline ||
            !ThreadServices::same_context(rt.cpu(),saved->cpu) ||
            !psprecomp::runtime_execution_context_matches(saved->identity)) return false;
        // Re-enter the actual AOT import wrapper from the fully restored context.
        // Its HLE handler must enqueue a wait and unwind, never return to caller.
        rt.run(saved->cpu.pc,10000);
        if (!threads.pending_handoff || rt.stop_reason()!="Thread wait switch pending" ||
            threads.pending_handoff->from!=saved->owner ||
            threads.pending_handoff->wait!=ThreadServices::WaitKind::vblank ||
            threads.pending_handoff->deadline!=saved->deadline) return false;
        saved.reset(); ++resumed; return true;
    }
};
}
