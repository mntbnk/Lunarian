#pragma once
#include "callback-services.hpp"
#include "thread-services.hpp"

namespace ff4 {
// Bounded experiment at an unwound diagnostic stop, not a CB-wait scheduler.
// Never call begin/finish from a generated function or HLE handler.
struct CallbackDispatch {
    struct Call {
        std::uint32_t id,owner,count,argument,common,sp;
        psprecomp::AllegrexContext saved;
        psprecomp::RuntimeExecutionContextToken identity;
    };
    std::optional<Call> active;
    unsigned completed=0;
    static constexpr std::uint32_t return_pc=0x09ff1100;
    void bind_return(psprecomp::Runtime &rt) {
        if (rt.has_function(return_pc)) throw std::runtime_error("Callback return address already bound");
        rt.register_function(return_pc,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &) {
            rt.stop("Callback probe body returned");
        },"callback_probe_return");
    }
    bool begin(psprecomp::Runtime &rt,CallbackServices &callbacks,ThreadServices &threads,
               std::uint32_t id,const std::string &boundary) {
        const auto found=callbacks.objects.find(id); const auto owner=threads.current_id();
        if (active || !rt.stopped() || rt.stop_reason()!=boundary || !owner ||
            threads.has_pending_transition() || !threads.can_handoff || !threads.can_handoff() ||
            found==callbacks.objects.end() || found->second.owner!=*owner ||
            !callbacks.owned.contains(*owner) ||
            std::find(callbacks.owned.at(*owner).begin(),callbacks.owned.at(*owner).end(),id)==callbacks.owned.at(*owner).end() ||
            !callbacks.current_thread || callbacks.current_thread()!=*owner ||
            psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner)) {
            rt.stop("Unsupported callback probe boundary/owner state"); return false;
        }
        const auto &cb=found->second; const auto &t=threads.threads.at(*owner);
        const auto sp=rt.cpu().gpr[29];
        if (!cb.notify_count || !rt.has_function(cb.entry) || cb.entry==return_pc ||
            !rt.has_function(return_pc) || (sp&15) || sp<std::uint64_t(t.stack_base)+512 ||
            std::uint64_t(sp)>std::uint64_t(t.stack_base)+t.stack_size ||
            !rt.memory().contains(sp-512,512)) {
            rt.stop("Unsupported callback probe entry/stack/notification"); return false;
        }
        active=Call{id,*owner,cb.notify_count,cb.notify_argument,cb.common_argument,sp-128,
                    rt.cpu(),psprecomp::capture_runtime_execution_context()};
        // Transfer these notifications into the in-flight record. New ones may
        // queue independently; an unsupported body leaves this record visible.
        auto &pending=callbacks.objects.at(id); pending.notify_count=0; pending.notify_argument=0;
        auto &cpu=rt.cpu(); cpu.pc=cb.entry; cpu.set_gpr(4,active->count);
        cpu.set_gpr(5,active->argument); cpu.set_gpr(6,active->common);
        cpu.set_gpr(29,active->sp); cpu.set_gpr(31,return_pc);
        return true;
    }
    bool finish(psprecomp::Runtime &rt,const ThreadServices &threads) {
        // Preserve the precise original unsupported-body reason and CPU state.
        if (rt.stopped() && rt.stop_reason()!="Callback probe body returned") return false;
        if (!active || !rt.stopped() ||
            rt.cpu().pc!=return_pc || rt.cpu().gpr[29]!=active->sp ||
            threads.current_id()!=active->owner || threads.has_pending_transition() ||
            !psprecomp::runtime_execution_context_matches(active->identity)) {
            rt.stop("Unsupported callback probe return/context state"); return false;
        }
        if (rt.cpu().gpr[2]!=0) {
            rt.stop("Callback nonzero-return deletion lifecycle unimplemented"); return false;
        }
        rt.cpu()=active->saved; active.reset(); ++completed;
        rt.stop("Callback probe completed; wait continuation unimplemented");
        return true;
    }
};
}
