#pragma once
#include "callback-dispatch.hpp"
#include <iostream>
namespace ff4 {
inline void check_callback_bodies(psprecomp::Runtime &rt,CallbackServices &callbacks,ThreadServices &threads,bool continue_wait=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native callback body probe mismatch"); };
    check(rt.stop_reason()=="Unsupported vblank callback/deadline state" && threads.current_id()==0x100);
    const auto saved=rt.cpu(); const auto queue=threads.ready_queue;
    const auto contexts=threads.threads;
    std::map<std::uint32_t,std::vector<std::uint8_t>> stacks;
    for (const auto &[id,t]:threads.threads) {
        const auto base=id==0x100?saved.gpr[29]:t.stack_base;
        auto &bytes=stacks[id]; bytes.resize(t.stack_base+t.stack_size-base);
        rt.memory().copy_out(base,bytes);
    }
    const auto handoffs=threads.completed_handoffs,waits=threads.completed_wait_switches;
    check(rt.memory().load32(0x08ac9730)==0);
    CallbackDispatch dispatch; dispatch.bind_return(rt);
    std::string boundary=rt.stop_reason();
    for (const auto id:{0x3000u,0x3002u}) {
        check(dispatch.begin(rt,callbacks,threads,id,boundary));
        check(dispatch.active->count==1 && dispatch.active->common==0 &&
              dispatch.active->argument==(id==0x3000?1u:0x10e4u));
        rt.run(rt.cpu().pc,10000);
        if (rt.stop_reason()!="Callback probe body returned")
            throw std::runtime_error("Native callback body stopped: "+rt.stop_reason());
        check(dispatch.finish(rt,threads) && ThreadServices::same_context(saved,rt.cpu()));
        boundary=rt.stop_reason();
        std::cout << "Recompiled callback returned uid=" << std::hex << id << " owner=100\n";
    }
    check(dispatch.completed==2 && !dispatch.active && !callbacks.pending_for(0x100) &&
          callbacks.objects.size()==3 && callbacks.owned.at(0x100)==std::vector<std::uint32_t>{0x3000,0x3001,0x3002});
    check(rt.memory().load32(0x08ac9730)==1 && rt.memory().load8(0x08ac9724)==1 &&
          rt.memory().load8(0x08ac9725)==1 && rt.memory().load32(0x08ac967c)==0x10e4);
    check(threads.ready_queue==queue && threads.completed_handoffs==handoffs &&
          threads.completed_wait_switches==waits && threads.virtual_us==0 && threads.timer_serial==2 &&
          threads.vblank_waits==1 && !threads.pending_handoff && !threads.threads.at(0x100).delay_until);
    for (const auto &[id,t]:threads.threads) {
        const auto &before=contexts.at(id);
        check(ThreadServices::same_context(t.context,before.context) && t.ready==before.ready &&
              t.running==before.running && t.sleeping==before.sleeping && t.delay_until==before.delay_until &&
              t.waiting_semaphore==before.waiting_semaphore && t.wakeup_count==before.wakeup_count);
        const auto base=id==0x100?saved.gpr[29]:t.stack_base;
        std::vector<std::uint8_t> bytes(stacks.at(id).size()); rt.memory().copy_out(base,bytes);
        check(bytes==stacks.at(id));
    }
    std::cout << "Actual memory-stick/power callback effects, full CPU restoration, live/paused stacks and unchanged scheduling checks passed\n";
    std::cout << (continue_wait?"Callback bodies verified before pending wait continuation\n":
                               "Diagnostic callback execution completed; native vblank continuation remains unimplemented\n");
}
}
