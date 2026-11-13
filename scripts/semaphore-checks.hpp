#pragma once
#include "semaphore-services.hpp"
#include "manager-checks.hpp"
namespace ff4 {
inline void check_semaphore_checkpoint(psprecomp::Runtime &rt,const ThreadServices &threads,
    const SemaphoreServices &semaphores,std::uint32_t manager,std::uint32_t size,
    const std::vector<ThreadServices::Handoff> &history,bool kernel_mutexes=false,bool thread_args=false,bool wakeups=false,bool timed_waits=false,bool vblank_waits=false,bool vfpu_threads=false,bool exit_status=false,bool main_translated=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native semaphore/sleep checkpoint mismatch"); };
    const auto &cpu=rt.cpu();
    if (exit_status) {
        check(rt.stop_reason()=="Unsupported vblank callback/deadline state" && cpu.pc==0x08a2f6b8 &&
              cpu.gpr[29]==0x09fdfa00 && cpu.gpr[31]==0x088f0ee0 && cpu.gpr[26]==0x09fdff00 &&
              psprecomp::runtime_thread_uid()==0x100 && rt.has_function(cpu.pc));
        check(threads.exit_status_queries==std::vector<std::uint32_t>{0x101,0x102,0x103,0x104,0x105,0x106,0x109} &&
              threads.has_pending_callbacks && threads.has_pending_callbacks(0x100) &&
              threads.vblank_waits==1 && !threads.threads.at(0x100).delay_until);
        for (const auto id:threads.exit_status_queries) check(threads.threads.at(id).started);
        std::cout << "Native seven live-thread status queries and preserved pending-callback vblank guard checks passed\n";
    } else if (vfpu_threads) {
        check(rt.stop_reason()=="Missing HLE import ThreadManForUser::0x3B183E26" && cpu.pc==0x08a2f7b8 &&
              cpu.gpr[29]==0x09fdf9e0 && cpu.gpr[31]==0x08932584 && cpu.gpr[26]==0x09fdff00 &&
              cpu.gpr[4]==0x101 && psprecomp::runtime_thread_uid()==0x100 && rt.has_function(cpu.pc));
    } else if (vblank_waits) {
        check(rt.stop_reason()=="Unsupported thread creation attributes/options" && cpu.pc==0x08a2f7d0 &&
              cpu.gpr[29]==0x09fdf9d0 && cpu.gpr[31]==0x08932488 && cpu.gpr[26]==0x09fdff00 &&
              cpu.gpr[4]==0x08a703d0 && cpu.gpr[5]==0x08932904 && cpu.gpr[6]==0x20 &&
              cpu.gpr[7]==0x8000 && cpu.gpr[8]==0x4000 && cpu.gpr[9]==0 &&
              psprecomp::runtime_thread_uid()==0x100 && rt.has_function(cpu.pc));
    } else if (timed_waits) {
        check(rt.stop_reason()=="Missing HLE import sceDisplay::0x46F186C3" && cpu.pc==0x08a2f6b8 &&
              cpu.gpr[29]==0x09fd36b0 && cpu.gpr[31]==0x08932cfc && cpu.gpr[26]==0x09fd3700 &&
              psprecomp::runtime_thread_uid()==0x102 && rt.has_function(cpu.pc));
    } else if (wakeups) {
        check(rt.stop_reason()=="Missing HLE import ThreadManForUser::sceKernelDelayThreadCB" && cpu.pc==0x08a2f7f8 &&
              cpu.gpr[29]==0x09fc3ea0 && cpu.gpr[31]==0x0892d978 && cpu.gpr[26]==0x09fc3f00 &&
              cpu.gpr[4]==100 && psprecomp::runtime_thread_uid()==0x106 && rt.has_function(cpu.pc));
    } else if (thread_args) {
        check(rt.stop_reason()=="Missing HLE import ThreadManForUser::0xD59EAD2F" && cpu.pc==0x08a2f760 &&
              cpu.gpr[29]==0x09fc3e70 && cpu.gpr[31]==0x0891d58c && cpu.gpr[26]==0x09fc3f00 &&
              cpu.gpr[4]==0x102 && psprecomp::runtime_thread_uid()==0x106 && rt.has_function(cpu.pc));
    } else if (kernel_mutexes) {
        check(rt.stop_reason()=="Unsupported worker start arguments" && cpu.pc==0x08a2f798 &&
              cpu.gpr[29]==0x09fc3e60 && cpu.gpr[31]==0x089324a0 && cpu.gpr[26]==0x09fc3f00 &&
              psprecomp::runtime_thread_uid()==0x106 && rt.has_function(cpu.pc));
    } else check(rt.stop_reason()=="Missing HLE import ThreadManForUser::0xB7D098C6" && cpu.pc==0x08a2f850 &&
          cpu.gpr[29]==0x09fc3e40 && cpu.gpr[31]==0x08932050 && cpu.gpr[26]==0x09fc3f00 &&
          psprecomp::runtime_thread_uid()==0x106 && rt.has_function(cpu.pc));
    check(threads.completed_handoffs==(vblank_waits?5u:(timed_waits?4u:3u)) &&
          threads.completed_wait_switches==(vblank_waits?3u:(timed_waits?2u:1u)) && !threads.pending_handoff &&
          history.size()==(vblank_waits?5u:(timed_waits?4u:3u)) && history[0].from==0x100 && history[0].to==0x102 &&
          history[0].wait==ThreadServices::WaitKind::none && history[1].from==0x102 && history[1].to==0x100 &&
          history[1].wait==ThreadServices::WaitKind::sleep && history[2].from==0x100 && history[2].to==0x106 &&
          history[2].wait==ThreadServices::WaitKind::none);
    if (timed_waits) check(history[3].from==0x106 && history[3].to==0x102 &&
                          history[3].wait==ThreadServices::WaitKind::delay && history[3].deadline==210);
    if (vblank_waits) check(history[4].from==0x102 && history[4].to==0x100 &&
                           history[4].wait==ThreadServices::WaitKind::vblank && history[4].deadline==16684);
    auto ready=std::deque<std::uint32_t>{0x101,0x103,0x104,0x105,0x100};
    if (thread_args) { ready.push_back(0x107); ready.push_back(0x108); }
    if (wakeups && !timed_waits) ready.push_back(0x102);
    if (vblank_waits) ready.erase(std::find(ready.begin(),ready.end(),0x100));
    if (vfpu_threads) ready.push_back(0x109);
    check(threads.threads.size()==(vfpu_threads?10u:(thread_args?9u:(kernel_mutexes?8u:7u))) &&
          threads.next_id==(vfpu_threads?0x10au:(thread_args?0x109u:(kernel_mutexes?0x108u:0x107u))) &&
          threads.memory.blocks.size()==(vfpu_threads?13u:(thread_args?12u:(kernel_mutexes?11u:10u))) &&
          threads.stack_top==(vfpu_threads?0x09fa4000u:(thread_args?0x09fac000u:(kernel_mutexes?0x09fb4000u:0x09fbc000u))) &&
          threads.ready_queue==ready);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==(vblank_waits?0x100u:(timed_waits?0x102u:0x106u))) && t.sleeping==(id==0x102 && !wakeups) &&
              t.ready==((id!=0x102 || (wakeups && !timed_waits)) && id!=0x106 &&
                        (id!=0x100 || !vblank_waits) && (id!=0x107 || thread_args)) &&
              !t.waiting_semaphore && t.wakeup_count==(wakeups && id==0x102?2u:0u) &&
              t.delay_until.has_value()==((timed_waits && id==0x106) || (vblank_waits && id==0x102)) &&
              t.vblank_wait==(vblank_waits && id==0x102));
        const auto block=threads.memory.blocks.find(t.stack_base);
        check(block!=threads.memory.blocks.end() && block->second.size==t.stack_size &&
              block->second.owner=="thread/"+t.name);
        if (id==0x107 && !thread_args) continue; // dormant context checked at the old frontier
        check(rt.memory().load32(t.context.gpr[26]+0xc0)==id &&
              t.context.gpr[29]>=t.stack_base && t.context.gpr[29]<t.stack_base+t.stack_size);
    }
    check(threads.threads.at(0x102).context.pc==(vblank_waits?0x08932cfcu:0x089327c8u) &&
          rt.has_function(threads.threads.at(0x102).context.pc) && threads.threads.at(0x106).priority==0x12);
    // These ID commits require actual user_main resumption after the device sleeps.
    for (unsigned index=1;index<=4;++index)
        check(rt.memory().load32(0x08aca290+32*index)==0x101+index);
    check(rt.memory().load32(0x08aca4b0)==0x101 && rt.memory().load32(0x08aca330)==(vblank_waits?0x106u:0xffffffffu));
    check(semaphores.objects.size()==1 && semaphores.objects.contains(0x4000) && semaphores.creates==1 &&
          semaphores.acquires==(wakeups?4u:(thread_args?2u:1u)) && semaphores.signals==(wakeups?4u:1u) &&
          semaphores.blocks==0 && semaphores.wakes==0);
    const auto &semaphore=semaphores.objects.at(0x4000);
    check(semaphore.count==(thread_args && !wakeups?0u:1u) && semaphore.waiters.empty());
    const auto heap=inspect_manager(rt,manager,size);
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length<=b.size;
        });
    };
    auto &mem=rt.memory(); const auto device=mem.load32(0x08ac9cd0),slots=mem.load32(0x08ac9cd4);
    check(heap.blocks.size()==(thread_args?101u:58u) && heap.used==(thread_args?57872u:40800u) && allocated(device,8) && allocated(slots,64));
    const auto sync=mem.load32(device+4); check(allocated(sync,56));
    check(mem.load32(device)==(wakeups?3u:0u) && mem.load32(sync)==3 && mem.load32(sync+4)==0x4000 &&
          mem.load32(sync+8)==(thread_args && !wakeups?1u:0u) &&
          mem.load32(sync+16)==0x08a6eb78 && semaphore.name==mem.read_c_string(0x08a6eb78,128).substr(0,31));
    for (unsigned i=0;i<8;++i)
        check(mem.load32(slots+8*i)==0xffffffff &&
              mem.load32(slots+8*i+4)==((wakeups && i<3) || (thread_args && !wakeups && i==0)?1u:0u));
    if (wakeups) {
        const auto &sound_cpu=timed_waits?threads.threads.at(0x106).context:cpu;
        const auto sp=sound_cpu.gpr[29],sound=mem.load32(0x08aca178);
        check(threads.wake_calls==3 && threads.resumed_sleepers==1 && threads.credited_wakes==2 &&
              threads.consumed_wakes==0 && mem.load32(sound+8)==2 && sound_cpu.gpr[16]==sound &&
              mem.load32(sp+4)==0x08932e28 && mem.load32(sp+24)==0x09fc3ec0);
        if (timed_waits) {
            check(threads.virtual_us==0 && threads.delays==1 && threads.expired_delays==0 &&
                  threads.threads.at(0x106).delay_until==210 && sound_cpu.pc==0x0892d978 && sound_cpu.gpr[2]==0);
            std::cout << "Native pending sound deadline and actual device-context resumption checks passed\n";
        } else std::cout << "Native three device requests, ready sleeper, two retained credits and missing 100us delay checks passed\n";
    } else if (thread_args) {
        const auto sp=cpu.gpr[29],sound=mem.load32(0x08aca178);
        // The request is still live: no wake result, counter increment or unlock occurred.
        check(cpu.gpr[16]==device && cpu.gpr[17]==0 && cpu.gpr[18]==0x102 &&
              mem.load32(sound+8)==1 && mem.load32(sp+12)==0x0892c42c &&
              mem.load32(sp+32)==0x0892d900 && mem.load32(sp+52)==0x08932e28 &&
              mem.load32(sp+72)==0x09fc3ec0);
        std::cout << "Native first sound state, pending slot 0, held semaphore and missing device wakeup checks passed\n";
    }
    if (!wakeups) check(threads.wake_calls==0 && threads.resumed_sleepers==0 &&
                        threads.credited_wakes==0 && threads.consumed_wakes==0);
    if (!timed_waits) check(threads.virtual_us==0 && threads.delays==0 && threads.expired_delays==0);
    if (vblank_waits) {
        check(threads.vblank_waits==1 && threads.expired_vblank_waits==0 && threads.timer_serial==2 &&
              threads.threads.at(0x102).delay_until==16684 && threads.threads.at(0x102).timer_order==2 &&
              threads.threads.at(0x106).timer_order==1 && mem.load32(0x08aca330)==0x106 &&
              mem.load32(0x08aca290)==(vfpu_threads?0x109u:0xffffffffu));
        std::cout << "Native simultaneous delay/vblank waits, real parent resumption and sound ID commit checks passed\n";
    } else check(threads.vblank_waits==0 && threads.expired_vblank_waits==0);
    if (!exit_status) check(threads.exit_status_queries.empty());
    if (vfpu_threads) {
        const auto &main=threads.threads.at(0x109); const auto &ctx=main.context;
        const std::array<std::uint32_t,16> controls{0xe4,0xe4,0,0x3f,0,0,0,0x7772ceab,
            0x3f800001,0x3f800002,0x3f800004,0x3f800008,0x3f800000,0x3f800000,0x3f800000,0x3f800000};
        check(main.name=="MyThread-Main" && main.entry==0x08932904 && main.priority==0x20 && main.attributes==0x4000 &&
              main.stack_base==0x09fa4000 && main.stack_size==0x8000 && main.ready && !main.running &&
              ctx.pc==main.entry && ctx.gpr[4]==0 && ctx.gpr[5]==0 && ctx.gpr[26]==0x09fabf00 &&
              ctx.gpr[29]==0x09fabec0 && ctx.gpr[30]==ctx.gpr[29] && ctx.gpr[31]==ctx.gpr[29] &&
              ctx.gpr[28]==threads.threads.at(0x100).gp && ctx.fcr31==0xe00 && ctx.vfpu_ctrl==controls &&
              rt.has_function(main.entry)==main_translated && rt.has_function(ctx.gpr[31]));
        for (const auto value:ctx.vfpu) check(std::bit_cast<std::uint32_t>(value)==0x7f800001);
        std::cout << "Native VFPU main-thread creation/start commit, independent control profile and unexecuted ready context checks passed\n";
    }
    std::cout << "Native semaphore/sleep, parent commits and sound-thread selection checks passed\n";
}
}
