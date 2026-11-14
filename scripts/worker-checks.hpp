#pragma once
#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
namespace ff4 {
inline void check_worker_checkpoint(psprecomp::Runtime &rt,const ThreadServices &threads,bool background_translated=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Worker checkpoint state mismatch"); };
    check(threads.threads.size()==3 && threads.ready_queue==std::deque<std::uint32_t>{0x101} &&
          threads.ready_id==0x101 && threads.next_id==0x103);
    const auto &current=threads.threads.at(0x100),&background=threads.threads.at(0x101),&device=threads.threads.at(0x102);
    check(current.running && !current.ready && background.ready && !background.running && !device.ready && !device.running);
    check(background.entry==0x08932b1c && background.priority==0x6f && background.attributes==0 &&
          background.stack_base==0x09fd3800 && background.stack_size==0x2800 &&
          device.entry==0x08932cd4 && device.priority==0x18 && device.attributes==0 &&
          device.stack_base==0x09fcb800 && device.stack_size==0x8000 && device.context.pc==0);
    for (const auto id:{0x101u,0x102u}) {
        const auto &t=threads.threads.at(id);
        const auto found=threads.memory.blocks.find(t.stack_base);
        check(found!=threads.memory.blocks.end() && found->second.size==t.stack_size &&
              found->second.owner=="thread/"+t.name && t.gp==current.gp);
        const auto k0=t.stack_base+t.stack_size-0x100;
        check(rt.memory().load32(t.stack_base)==id && rt.memory().load32(t.stack_base+4)==0xffffffff &&
              rt.memory().load32(k0+0xc0)==id && rt.memory().load32(k0+0xc8)==t.stack_base);
    }
    const auto &ctx=background.context;
    check(ctx.pc==background.entry && ctx.gpr[26]==0x09fd5f00 && ctx.gpr[29]==0x09fd5ec0 &&
          ctx.gpr[30]==ctx.gpr[29] && ctx.gpr[31]==ctx.gpr[29] && ctx.gpr[28]==current.gp &&
          ctx.gpr[4]==0 && ctx.gpr[5]==0 && ctx.fcr31==0xe00 && rt.has_function(ctx.gpr[31]) &&
          rt.has_function(background.entry)==background_translated);
    // The first start returned to native code, which committed its thread ID.
    // The priority-refused start has not returned; its table ID is still -1.
    check(rt.memory().load32(0x08aca4b0)==0x101 && rt.memory().load32(0x08aca2b0)==0xffffffff);
    std::cout << "Worker queue, dormant priority target, stack separation, metadata and game ID table checks passed\n";
}
}
