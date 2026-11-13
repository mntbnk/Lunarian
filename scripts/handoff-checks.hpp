#pragma once
#include "thread-services.hpp"
#include "manager-checks.hpp"
namespace ff4 {
inline void check_handoff_checkpoint(psprecomp::Runtime &rt,const ThreadServices &threads,
                                     std::uint32_t manager,std::uint32_t size) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native priority handoff checkpoint mismatch"); };
    const auto &cpu=rt.cpu();
    check(rt.stop_reason()=="Missing HLE import ThreadManForUser::sceKernelCreateSema" &&
          cpu.pc==0x08a2f768 && cpu.gpr[31]==0x08932164 && cpu.gpr[29]==0x09fd3660 &&
          psprecomp::runtime_thread_uid()==0x102 && threads.completed_handoffs==1 && !threads.pending_handoff);
    check(threads.threads.size()==3 && threads.next_id==0x103 && threads.memory.blocks.size()==6 &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101,0x100} && threads.ready_id==0x101);
    const auto &parent=threads.threads.at(0x100),&background=threads.threads.at(0x101),&device=threads.threads.at(0x102);
    check(parent.ready && !parent.running && background.ready && !background.running && device.running && !device.ready);
    check(parent.context.pc==0x089324a0 && parent.context.gpr[2]==0 && parent.context.gpr[29]==0x09fdf9d0 &&
          rt.has_function(parent.context.pc) &&
          background.context.pc==0x08932b1c && device.entry==0x08932cd4 && device.priority==0x18 &&
          device.stack_base==0x09fcb800 && device.stack_size==0x8000 && cpu.gpr[26]==0x09fd3700 &&
          cpu.gpr[28]==parent.gp && rt.memory().load32(cpu.gpr[26]+0xc0)==0x102 &&
          rt.memory().load32(0x08aca4b0)==0x101 && rt.memory().load32(0x08aca2b0)==0xffffffff);
    check(cpu.gpr[4]==0x08a6eb78 && cpu.gpr[5]==0 && cpu.gpr[6]==1 && cpu.gpr[7]==1 && cpu.gpr[8]==0);
    const auto heap=inspect_manager(rt,manager,size);
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length<=b.size;
        });
    };
    auto &mem=rt.memory(); const auto slots=mem.load32(0x08ac9cd4),semaphore=cpu.gpr[16];
    check(heap.blocks.size()==19 && heap.used==1200 && allocated(slots,64) && allocated(semaphore,56) && slots!=semaphore &&
          mem.load32(0x08ac9cd0)==0 && mem.load32(semaphore)==3 && mem.load32(semaphore+4)==0xffffffff &&
          mem.load32(semaphore+8)==0 && mem.load32(semaphore+16)==cpu.gpr[4]);
    for (unsigned i=0;i<8;++i)
        check(mem.load32(slots+8*i)==0xffffffff && mem.load32(slots+8*i+4)==0);
    std::cout << "Native worker execution, paused parent, TLS, device slots and semaphore-request checks passed\n";
}
}
