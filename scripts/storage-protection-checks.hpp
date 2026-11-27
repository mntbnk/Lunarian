#pragma once
#include "memstick-services.hpp"
#include "controller-config-checks.hpp"
#include "main-loop-wait-checks.hpp"
namespace ff4 {
inline void check_native_storage_protection(psprecomp::Runtime &rt,ThreadServices &threads,MemoryStickServices &storage){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native storage protection mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto sp=before.gpr[29],device=before.gpr[16];
    const auto root=rt.memory().load32(0x08ac9720),sync=rt.memory().load32(root+32),work=rt.memory().load32(sync+20);
    check(rt.stop_reason()=="Unsupported devctl device" && before.pc==0x08a2f948 && before.gpr[31]==0x088fed10 &&
        before.gpr[5]==0x02425824 && before.gpr[8]==sp && before.gpr[9]==4 && !storage.write_protected &&
        !storage.protection_queries && threads.current_id()==0x100 && threads.virtual_us==18684,"real query and unconfigured policy");
    check(rt.memory().load32(sync)==2 && rt.memory().load32(sync+8)==1 && rt.memory().load32(work)==1 &&
        rt.memory().load32(work+4)==0x100 && rt.memory().load32(0x08aca27c)==0x08932338 &&
        rt.memory().load32(0x08aca278)==0,"actual direct lightweight-mutex unlock route");
    // Explicit writable virtual-card scenario; no host ACL or save-write claim.
    storage.write_protected=false;
    auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes();
    auto word=[&](unsigned address,unsigned value){const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;
        check(offset<=ram.size()-4,"predicted RAM write range");std::memcpy(ram.data()+offset,&value,4);};
    word(sp,0);auto query_cpu=before;query_cpu.set_gpr(2,0);const auto query_ram=ram;
    word(device+0x114,0);ram.at(device+0x118-psprecomp::GuestMemory::kPhysicalBase)=0;
    auto unlock_cpu=query_cpu;unlock_cpu.set_gpr(4,sync);unlock_cpu.set_gpr(5,root);
    unlock_cpu.set_gpr(31,0x088fed4c);unlock_cpu.pc=0x08931fbc;const auto unlock_ram=ram;
    word(sp-16,0x088fed4c);word(sp-32,before.gpr[16]);word(sp-28,0x08932018);
    auto hle_cpu=unlock_cpu;hle_cpu.set_gpr(4,work);hle_cpu.set_gpr(5,1);hle_cpu.set_gpr(6,sync);hle_cpu.set_gpr(7,0x08aca278);
    hle_cpu.set_gpr(16,sync);hle_cpu.set_gpr(29,sp-32);hle_cpu.set_gpr(31,0x0893235c);hle_cpu.pc=0x08a2f900;
    const auto hle_ram=ram;word(work,0);word(work+4,0);const auto released_ram=ram;
    word(sync+8,0);auto final_cpu=hle_cpu;final_cpu.set_gpr(4,0);
    for(unsigned reg=16;reg<=19;++reg)final_cpu.set_gpr(reg,rt.memory().load32(sp+4+4*(reg-16)));
    check(rt.memory().load32(sp+20)==0x088f0f18,"actual storage processor caller");
    final_cpu.set_gpr(29,sp+32);final_cpu.set_gpr(31,0x088f0f20);final_cpu.pc=0x088f0cd8;
    std::unique_ptr<MainLoopWaitChecks> loop;
    if(rt.has_function(0x088f0cd8))loop=std::make_unique<MainLoopWaitChecks>(rt,threads,final_cpu,ram);
    unsigned query_results=0,unlock_entries=0,hle_entries=0,unlock_results=0;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(loop)loop->observe(runtime,cpu,pc);
        if(pc==0x08931fbc && cpu.gpr[4]==sync){++unlock_entries;check(ThreadServices::same_context(cpu,unlock_cpu) && runtime.memory().bytes()==unlock_ram && runtime.memory().vram_bytes()==vram,"original storage unlock entry CPU/RAM/VRAM");}
        if(pc==0x08a2f900 && cpu.gpr[4]==work){++hle_entries;check(ThreadServices::same_context(cpu,hle_cpu) && runtime.memory().bytes()==hle_ram && runtime.memory().vram_bytes()==vram,"original unlock methods and real HLE entry CPU/RAM/VRAM");}
    };
    controller_config_observer=[&](auto &runtime,auto &cpu){
        if(loop)loop->post_import(runtime,cpu);
        if(cpu.pc==0x08a2f948){++query_results;check(ThreadServices::same_context(cpu,query_cpu) && runtime.memory().bytes()==query_ram && runtime.memory().vram_bytes()==vram &&
            storage.protection_queries==1 && storage.last_protection && storage.last_protection->output==sp && storage.last_protection->value==0,"configured switch publication exact CPU/RAM/VRAM");}
        if(cpu.pc==0x08a2f900 && cpu.gpr[4]==work){++unlock_results;check(ThreadServices::same_context(cpu,hle_cpu) && runtime.memory().bytes()==released_ram && runtime.memory().vram_bytes()==vram,"actual lightweight mutex release exact CPU/RAM/VRAM");}
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);
    psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);clear_controller_config_observation();
    check(query_results==1 && unlock_entries==1 && hle_entries==1 && unlock_results==1 &&
        rt.memory().load32(sync+8)==0 && rt.memory().load32(work)==0 && rt.memory().load32(work+4)==0,"one original unlock and released real workarea");
    if(loop)loop->verify(rt,threads);
    else check(rt.stop_reason()=="No recompiled function registered at 0x088F0CD8" && ThreadServices::same_context(rt.cpu(),final_cpu) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.virtual_us==18684 && threads.current_id()==0x100 &&
        threads.threads.at(0x106).waiting_semaphore==0x4000 && threads.threads.at(0x109).delay_until==33367 &&
        threads.threads.at(0x102).delay_until==41684,"complete original storage return and next getter CPU/RAM/VRAM");
    std::cout<<"Explicit writable virtual-card query and original storage unlock passed; subsequent diagnostic stop="<<rt.stop_reason()
        <<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
}
}
