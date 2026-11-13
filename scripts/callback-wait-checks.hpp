#pragma once
#include "callback-vblank-continuation.hpp"
#include "manager-checks.hpp"
#include <iostream>
namespace ff4 {
inline void check_callback_wait_frontier(psprecomp::Runtime &rt,const ThreadServices &threads,
    const CallbackServices &callbacks,const std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,
    const psprecomp::AllegrexContext &main_initial,std::uint32_t manager,std::uint32_t size) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native callback vblank continuation mismatch"); };
    const auto &cpu=rt.cpu();
    check(rt.stop_reason()=="Missing HLE import ThreadManForUser::sceKernelChangeCurrentThreadAttr" &&
          cpu.pc==0x08a2f780 && cpu.gpr[31]==0x08932928 && cpu.gpr[29]==0x09fabea0 &&
          cpu.gpr[26]==0x09fabf00 && cpu.gpr[4]==0 && cpu.gpr[5]==0x4000 &&
          psprecomp::runtime_thread_uid()==0x109 && threads.current_id()==0x109);
    auto expected=main_initial;
    expected.pc=0x08a2f780; expected.gpr[29]-=32; expected.gpr[31]=0x08932928;
    expected.gpr[4]=0; expected.gpr[5]=0x4000;
    check(ThreadServices::same_context(expected,cpu));
    for (unsigned i=0;i<4;++i) check(rt.memory().load32(cpu.gpr[29]+4*i)==main_initial.gpr[16+i]);
    check(rt.memory().load32(cpu.gpr[29]+16)==main_initial.gpr[31]);
    check(history.size()==6 && history.back().from==0x100 && history.back().to==0x109 &&
          history.back().wait==ThreadServices::WaitKind::vblank && history.back().deadline==16684 &&
          threads.completed_handoffs==6 && threads.completed_wait_switches==4 && !threads.pending_handoff &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101,0x103,0x104,0x105,0x107,0x108});
    check(threads.virtual_us==0 && threads.timer_serial==3 && threads.vblank_waits==2 &&
          threads.expired_vblank_waits==0 && threads.delays==1 && threads.expired_delays==0 &&
          threads.threads.at(0x100).delay_until==16684 && threads.threads.at(0x100).timer_order==3 &&
          threads.threads.at(0x102).delay_until==16684 && threads.threads.at(0x102).timer_order==2 &&
          threads.threads.at(0x106).delay_until==210 && threads.threads.at(0x106).timer_order==1);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x109) && t.ready==(id!=0x100 && id!=0x102 && id!=0x106 && id!=0x109) &&
              !t.sleeping && !t.waiting_semaphore && t.vblank_wait==(id==0x100 || id==0x102));
    }
    const auto &parent=threads.threads.at(0x100).context;
    check(parent.pc==0x088f0ee0 && parent.gpr[29]==0x09fdfa00 && parent.gpr[2]==0 &&
          parent.gpr[26]==0x09fdff00 && paused.size()==3 && stacks.size()==3);
    for (const auto &[id,saved]:paused) {
        check(id==0x100 || id==0x102 || id==0x106);
        const auto &t=threads.threads.at(id); const auto &bytes=stacks.at(id);
        std::vector<std::uint8_t> actual(bytes.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,saved) && actual==bytes);
    }
    check(!callbacks.pending_for(0x100) && callbacks.objects.size()==3 &&
          rt.memory().load32(0x08ac9730)==1 && rt.memory().load8(0x08ac9724)==1 &&
          rt.memory().load8(0x08ac9725)==1 && rt.memory().load32(0x08ac967c)==0x10e4 &&
          rt.memory().load32(0x08aca290)==0x109 && threads.threads.at(0x109).attributes==0x4000);
    for (const auto &[id,cb]:callbacks.objects) check(cb.notify_count==0 && cb.notify_argument==0 && cb.owner==0x100);
    check_startup_objects(rt,manager,size,101,57872);
    std::cout << "Native callback delivery, blocked user_main, sixth switch to actual Main prologue, exact missing attribute service and three paused-stack/context checks passed\n";
}
}
