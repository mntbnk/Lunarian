#pragma once
#include "semaphore-services.hpp"
#include "manager-checks.hpp"
namespace ff4 {
inline void check_semaphore_checkpoint(psprecomp::Runtime &rt,const ThreadServices &threads,
    const SemaphoreServices &semaphores,std::uint32_t manager,std::uint32_t size,
    const std::vector<ThreadServices::Handoff> &history,bool kernel_mutexes=false,bool thread_args=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native semaphore/sleep checkpoint mismatch"); };
    const auto &cpu=rt.cpu();
    if (thread_args) {
        check(rt.stop_reason()=="No recompiled function registered at 0x0892D8BC" && cpu.pc==0x0892d8bc &&
              cpu.gpr[29]==0x09fc3eb0 && cpu.gpr[31]==0x08932e28 && cpu.gpr[26]==0x09fc3f00 &&
              cpu.gpr[4]==rt.memory().load32(0x08aca178) && cpu.gpr[17]==1 &&
              psprecomp::runtime_thread_uid()==0x106 && !rt.has_function(cpu.pc));
    } else if (kernel_mutexes) {
        check(rt.stop_reason()=="Unsupported worker start arguments" && cpu.pc==0x08a2f798 &&
              cpu.gpr[29]==0x09fc3e60 && cpu.gpr[31]==0x089324a0 && cpu.gpr[26]==0x09fc3f00 &&
              psprecomp::runtime_thread_uid()==0x106 && rt.has_function(cpu.pc));
    } else check(rt.stop_reason()=="Missing HLE import ThreadManForUser::0xB7D098C6" && cpu.pc==0x08a2f850 &&
          cpu.gpr[29]==0x09fc3e40 && cpu.gpr[31]==0x08932050 && cpu.gpr[26]==0x09fc3f00 &&
          psprecomp::runtime_thread_uid()==0x106 && rt.has_function(cpu.pc));
    check(threads.completed_handoffs==3 && threads.completed_wait_switches==1 && !threads.pending_handoff &&
          history.size()==3 && history[0].from==0x100 && history[0].to==0x102 &&
          history[0].wait==ThreadServices::WaitKind::none && history[1].from==0x102 && history[1].to==0x100 &&
          history[1].wait==ThreadServices::WaitKind::sleep && history[2].from==0x100 && history[2].to==0x106 &&
          history[2].wait==ThreadServices::WaitKind::none);
    auto ready=std::deque<std::uint32_t>{0x101,0x103,0x104,0x105,0x100};
    if (thread_args) { ready.push_back(0x107); ready.push_back(0x108); }
    check(threads.threads.size()==(thread_args?9u:(kernel_mutexes?8u:7u)) &&
          threads.next_id==(thread_args?0x109u:(kernel_mutexes?0x108u:0x107u)) &&
          threads.memory.blocks.size()==(thread_args?12u:(kernel_mutexes?11u:10u)) &&
          threads.stack_top==(thread_args?0x09fac000u:(kernel_mutexes?0x09fb4000u:0x09fbc000u)) &&
          threads.ready_queue==ready);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x106) && t.sleeping==(id==0x102) &&
              t.ready==(id!=0x102 && id!=0x106 && (id!=0x107 || thread_args)) && !t.waiting_semaphore);
        const auto block=threads.memory.blocks.find(t.stack_base);
        check(block!=threads.memory.blocks.end() && block->second.size==t.stack_size &&
              block->second.owner=="thread/"+t.name);
        if (id==0x107 && !thread_args) continue; // dormant context checked at the old frontier
        check(rt.memory().load32(t.context.gpr[26]+0xc0)==id &&
              t.context.gpr[29]>=t.stack_base && t.context.gpr[29]<t.stack_base+t.stack_size);
    }
    check(threads.threads.at(0x102).context.pc==0x089327c8 &&
          rt.has_function(threads.threads.at(0x102).context.pc) && threads.threads.at(0x106).priority==0x12);
    // These ID commits require actual user_main resumption after the device sleeps.
    for (unsigned index=1;index<=4;++index)
        check(rt.memory().load32(0x08aca290+32*index)==0x101+index);
    check(rt.memory().load32(0x08aca4b0)==0x101 && rt.memory().load32(0x08aca330)==0xffffffff);
    check(semaphores.objects.size()==1 && semaphores.objects.contains(0x4000) && semaphores.creates==1 &&
          semaphores.acquires==1 && semaphores.signals==1 && semaphores.blocks==0 && semaphores.wakes==0);
    const auto &semaphore=semaphores.objects.at(0x4000);
    check(semaphore.count==1 && semaphore.waiters.empty());
    const auto heap=inspect_manager(rt,manager,size);
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length<=b.size;
        });
    };
    auto &mem=rt.memory(); const auto device=mem.load32(0x08ac9cd0),slots=mem.load32(0x08ac9cd4);
    check(heap.blocks.size()==(thread_args?101u:58u) && heap.used==(thread_args?57872u:40800u) && allocated(device,8) && allocated(slots,64));
    const auto sync=mem.load32(device+4); check(allocated(sync,56));
    check(mem.load32(device)==0 && mem.load32(sync)==3 && mem.load32(sync+4)==0x4000 && mem.load32(sync+8)==0 &&
          mem.load32(sync+16)==0x08a6eb78 && semaphore.name==mem.read_c_string(0x08a6eb78,128).substr(0,31));
    for (unsigned i=0;i<8;++i) check(mem.load32(slots+8*i)==0xffffffff && mem.load32(slots+8*i+4)==0);
    std::cout << "Native semaphore/sleep, parent commits and sound-thread selection checks passed\n";
}
}
