#pragma once
#include "ge-state-list-services.hpp"
#include "interrupt-services.hpp"
#include "controller-config-checks.hpp"
#include "gu-completed-sync-checks.hpp"
#include <cstring>
namespace ff4 {
inline void check_native_gu_finish_return(psprecomp::Runtime &rt,ThreadServices &threads,InterruptServices &irq,
    GeStateListServices::State &ge){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU finish return mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto body_sp=before.gpr[29]+16,outer_sp=before.gpr[29]+48;
    constexpr unsigned global=0x08af6180,context=global+0x4c;
    check(rt.stop_reason()=="GE finish interrupt completed; native caller pending" && before.pc==0x08a10070 && !before.gpr[2] &&
        threads.current_id()==0x109 && threads.virtual_us==33367 && irq.enabled && !irq.in_interrupt &&
        rt.memory().load32(global+0xc)==0 && rt.memory().load32(global+0x48)==context &&
        rt.memory().load32(global+0x144)==0xffffffff && rt.memory().load32(context+8)==0x48afe40c &&
        rt.memory().load32(context+4)==0x48afe340 && rt.memory().load32(body_sp+8)==0x08a0f408 &&
        rt.memory().load32(body_sp+16)==0x0891ea64,"actual restored update helper, mode0 and saved frames");
    auto suspend=before;auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes(),entry_ram=ram;
    const auto registers=ge.registers;const auto lists=ge.lists;const auto suspends=irq.suspends,resumes=irq.resumes;
    auto regs=[&](auto &cpu,std::initializer_list<std::pair<unsigned,unsigned>> values){for(auto [r,v]:values)cpu.set_gpr(r,v);};
    regs(suspend,{{2,0},{3,0},{4,0x48afe40c},{5,0},{13,0x48afe340},{16,global},{17,204},{29,body_sp},{31,0x08a0edb4}});suspend.pc=0x08a2f8f8;
    auto resume=suspend;regs(resume,{{2,1},{3,0},{4,1},{5,0xffffffff},{7,0},{9,global},{10,0xffffffff},{11,0},{12,0},{31,0x08a0ee00}});resume.pc=0x08a2f918;
    auto word=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
    word(global+0x144,0xffffffff);word(global+0xc,0xffffffff);word(global+0x48,0);
    auto expected=resume;regs(expected,{{2,204},{4,0},{5,0},{16,rt.memory().load32(body_sp)},{17,rt.memory().load32(body_sp+4)},
        {29,outer_sp},{31,0x0891ea70}});expected.pc=0x08a0f49c;
    std::unique_ptr<GuCompletedSyncChecks> sync;
    if(rt.has_function(0x08a0f49c)){sync=std::make_unique<GuCompletedSyncChecks>(rt,expected,ram,threads,irq,ge);expected=sync->expected;}
    unsigned pre_suspend=0,post_suspend=0,pre_resume=0,post_resume=0;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(sync)sync->observe(runtime,cpu,pc);
        if(pc==0x08a2f8f8){++pre_suspend;check(ThreadServices::same_context(cpu,suspend) && runtime.memory().bytes()==entry_ram && irq.enabled && !irq.in_interrupt,"original suspend entry CPU/RAM/context");}
        if(pc==0x08a2f918){++pre_resume;check(ThreadServices::same_context(cpu,resume) && runtime.memory().bytes()==ram && !irq.enabled && !irq.in_interrupt,"original parent/context restoration and resume entry");}
    };
    controller_config_observer=[&](auto &runtime,auto &cpu){
        if(sync)sync->post_import(runtime,cpu,ge);
        if(cpu.pc==0x08a2f8f8){++post_suspend;auto value=suspend;value.set_gpr(2,1);check(ThreadServices::same_context(cpu,value) && runtime.memory().bytes()==entry_ram && !irq.enabled,"actual interrupt token and preserved CPU/RAM");}
        if(cpu.pc==0x08a2f918){++post_resume;check(ThreadServices::same_context(cpu,resume) && runtime.memory().bytes()==ram && irq.enabled,"actual void resume result and parent stores");}
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);clear_controller_config_observation();
    check(pre_suspend==1 && post_suspend==1 && pre_resume==1 && post_resume==1 && irq.enabled && !irq.in_interrupt &&
        irq.suspends==suspends+1 && irq.resumes==resumes+1 && rt.stop_reason()==(sync?sync->expected_stop():"No recompiled function registered at 0x08A0F49C") &&
        ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==(sync?sync->ram:ram) && rt.memory().vram_bytes()==vram && ge.registers==registers &&
        ge.lists==(sync?sync->retired:lists) && ge.delivered_finish==1 && !ge.pending_finish && threads.virtual_us==33367 && threads.current_id()==0x109 &&
        threads.ready_queue==std::deque<unsigned>{0x100},"complete original finish return, size204, frame/parent state and next sync entry");
    if(sync){sync->verify(rt,ge);return;}
    std::cout<<"Original stall helper/finish return completed with native size204; interrupt pair, parent=-1/current context=null and full CPU/RAM/VRAM passed; next original GU sync08A0F49C reached\n";
}
}
