#pragma once
#include "ge-finish-dispatch.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
inline void check_native_ge_finish_callback(psprecomp::Runtime &rt,ThreadServices &threads,InterruptServices &irq,
    std::shared_ptr<GeStateListServices::State> ge,std::shared_ptr<GeCallbackServices::State> callbacks){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GE finish callback mismatch: ")+why+": "+rt.stop_reason());};
    check(rt.stop_reason()=="GE finish interrupt pending" && ge->pending_finish && !ge->delivered_finish && rt.has_function(0x08a0fee8) &&
        irq.enabled && !irq.in_interrupt && rt.memory().load32(0x08af6154)==0,"actual finish event and empty user-handler route");
    const auto saved=rt.cpu();auto ram=rt.memory().bytes();const auto original_ram=ram,vram=rt.memory().vram_bytes();
    const auto registers=ge->registers;const auto lists=ge->lists;const auto event=*ge->pending_finish;const auto queue=threads.ready_queue;
    const auto blocks=threads.memory.blocks;const auto contexts=threads.threads;
    const auto suspends=irq.suspends,resumes=irq.resumes;
    GeFinishDispatch dispatch;dispatch.bind_return(rt);
    check(dispatch.begin(rt,threads,irq,*ge,*callbacks,0x06030510) && dispatch.active && threads.memory.blocks.size()==blocks.size()+1,
        "bounded actual interrupt begin and reserved stack");
    auto entry=saved;entry.pc=0x08a0fee8;entry.set_gpr(4,event.token);entry.set_gpr(5,event.descriptor.finish_argument);
    entry.set_gpr(6,event.end_pc+4);entry.set_gpr(29,dispatch.active->sp);entry.set_gpr(31,GeFinishDispatch::return_pc);
    check(ThreadServices::same_context(rt.cpu(),entry) && rt.memory().bytes()==original_ram && rt.memory().vram_bytes()==vram &&
        !irq.enabled && irq.in_interrupt && !threads.can_handoff(),"actual callback ABI/IRQ context and untouched memory at entry");
    const auto frame=entry.gpr[29]-16,value=GeFinishDispatch::return_pc;
    std::memcpy(ram.data()+frame-psprecomp::GuestMemory::kPhysicalBase,&value,4);
    auto returned=entry;returned.set_gpr(2,0);returned.set_gpr(4,event.token&0xffff);returned.set_gpr(5,event.end_pc+4);returned.pc=GeFinishDispatch::return_pc;
    rt.run(entry.pc,100);
    check(rt.stop_reason()=="GE finish interrupt body returned" && ThreadServices::same_context(rt.cpu(),returned) && rt.memory().bytes()==ram &&
        rt.memory().vram_bytes()==vram && ge->registers==registers && ge->lists==lists && ge->pending_finish==event,
        "original callback prologue/empty-handler branch/return exact CPU/RAM/VRAM");
    check(dispatch.finish(rt,threads,irq,*ge) && !dispatch.active && ThreadServices::same_context(rt.cpu(),saved) &&
        rt.memory().bytes()==original_ram && rt.memory().vram_bytes()==vram && irq.enabled && !irq.in_interrupt &&
        irq.suspends==suspends && irq.resumes==resumes && threads.memory.blocks.size()==blocks.size(),"full interrupted CPU and kernel scratch restoration");
    for(const auto &[base,block]:blocks)check(threads.memory.blocks.contains(base) && threads.memory.blocks.at(base).size==block.size &&
        threads.memory.blocks.at(base).owner==block.owner,"all original allocator reservations preserved");
    auto completed_lists=lists;completed_lists.at(event.list_id).completed=true;
    check(!ge->pending_finish && ge->delivered_finish==1 && ge->lists==completed_lists && ge->registers==registers && ge->stall_updates==1 &&
        threads.current_id()==0x109 && threads.virtual_us==33367 && threads.ready_queue==queue,"verified finish event completion and unchanged scheduling");
    for(const auto &[uid,thread]:threads.threads)check(ThreadServices::same_context(thread.context,contexts.at(uid).context),"saved worker contexts preserved");
    std::cout<<"Original GE finish callback08A0FEE8 executed its actual empty-user-handler path in bounded IRQ context; full CPU/RAM/VRAM/allocator restoration passed; list complete after callback, native caller still pending\n";
}
}
