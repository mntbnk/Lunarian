#pragma once
#include "ge-state-list-services.hpp"
#include "interrupt-services.hpp"
#include "thread-services.hpp"
namespace ff4 {
// Unwound normal-thread boundary, dedicated allocator-reserved diagnostic IRQ
// stack, no user finish handler, no nested interrupt/general PSP IRQ scheduler.
struct GeFinishDispatch {
    static constexpr unsigned return_pc=0x09ff1140,stack_size=1024;
    struct Call {
        GeStateListServices::State::FinishInterrupt event;
        GeStateListServices::List list;
        unsigned owner,base,sp,third;
        std::uint64_t time;
        psprecomp::AllegrexContext saved;
        psprecomp::RuntimeExecutionContextToken identity;
        std::vector<std::uint8_t> scratch;
    };
    std::optional<Call> active;
    void bind_return(psprecomp::Runtime &rt){
        if(rt.has_function(return_pc))throw std::runtime_error("GE interrupt return address already bound");
        rt.register_function(return_pc,[](auto &runtime,auto &){runtime.stop("GE finish interrupt body returned");},"ge_finish_interrupt_return");
    }
    bool begin(psprecomp::Runtime &rt,ThreadServices &threads,InterruptServices &irq,GeStateListServices::State &ge,
               const GeCallbackServices::State &callbacks,unsigned sdk_version){
        const auto owner=threads.current_id();
        if(active || !rt.stopped() || rt.stop_reason()!="GE finish interrupt pending" || !owner || !ge.pending_finish ||
            !irq.enabled || irq.in_interrupt || !threads.can_handoff || !threads.can_handoff() || threads.has_pending_transition() ||
            !rt.has_function(return_pc) || psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner))return false;
        const auto event=*ge.pending_finish;const auto found=ge.lists.find(event.list_id);
        if(found==ge.lists.end() || found->second.completed || found->second.retired || !found->second.finish || found->second.next_pc!=event.end_pc+4 ||
            event.token>0xffff || event.end_pc!=event.finish_pc+4 || event.callback_id>=callbacks.slots.size() ||
            callbacks.slots[event.callback_id]!=event.descriptor || event.descriptor.finish!=0x08a0fee8 || !rt.has_function(event.descriptor.finish) ||
            event.descriptor.finish==return_pc || !event.descriptor.finish_argument ||
            !rt.memory().contains(event.descriptor.finish_argument,8) || rt.memory().load32(event.descriptor.finish_argument+4)!=0 ||
            threads.memory.begin<psprecomp::GuestMemory::kPhysicalBase || !rt.memory().contains(threads.memory.begin,threads.memory.end-threads.memory.begin))return false;
        const auto base=threads.memory.allocate(stack_size,256,true,"ge/finish-interrupt");if(!base)return false;
        const auto sp=*base+stack_size-16,third=sdk_version<=0x02000010?0:event.end_pc+4;
        std::vector<std::uint8_t> scratch(stack_size);rt.memory().copy_out(*base,scratch);
        active=Call{event,found->second,*owner,*base,sp,third,threads.virtual_us,rt.cpu(),psprecomp::capture_runtime_execution_context(),std::move(scratch)};
        irq.enabled=false;irq.in_interrupt=true;
        auto &cpu=rt.cpu();cpu.pc=event.descriptor.finish;cpu.set_gpr(4,event.token);cpu.set_gpr(5,event.descriptor.finish_argument);
        cpu.set_gpr(6,third);cpu.set_gpr(28,event.descriptor.gp);cpu.set_gpr(29,sp);cpu.set_gpr(31,return_pc);return true;
    }
    bool abort(psprecomp::Runtime &rt,ThreadServices &threads,InterruptServices &irq){
        if(!active || !threads.memory.blocks.contains(active->base) ||
            threads.memory.blocks.at(active->base).owner!="ge/finish-interrupt" ||
            threads.memory.blocks.at(active->base).size!=stack_size)return false;
        rt.memory().copy_in(active->base,active->scratch);threads.memory.release(active->base);
        rt.cpu()=active->saved;irq.in_interrupt=false;irq.enabled=true;active.reset();return true;
    }
    bool finish(psprecomp::Runtime &rt,ThreadServices &threads,InterruptServices &irq,GeStateListServices::State &ge){
        if(!active || !rt.stopped() || rt.stop_reason()!="GE finish interrupt body returned" || rt.cpu().pc!=return_pc || rt.cpu().gpr[29]!=active->sp ||
            threads.current_id()!=active->owner || threads.virtual_us!=active->time || threads.has_pending_transition() || irq.enabled || !irq.in_interrupt ||
            !psprecomp::runtime_execution_context_matches(active->identity) || ge.pending_finish!=active->event || !ge.lists.contains(active->event.list_id) ||
            ge.lists.at(active->event.list_id)!=active->list || !threads.memory.blocks.contains(active->base) ||
            threads.memory.blocks.at(active->base).owner!="ge/finish-interrupt" || threads.memory.blocks.at(active->base).size!=stack_size)return false;
        // Kernel scratch is isolated from game-owned allocations and returned
        // to its prior contents; any unexpected guest writes are checked by
        // native verification before publishing this completed event.
        rt.memory().copy_in(active->base,active->scratch);threads.memory.release(active->base);
        rt.cpu()=active->saved;irq.in_interrupt=false;irq.enabled=true;
        ge.lists.at(active->event.list_id).completed=true;ge.pending_finish.reset();++ge.delivered_finish;active.reset();
        rt.stop("GE finish interrupt completed; native caller pending");return true;
    }
};
}
