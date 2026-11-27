#pragma once
#include "thread-services.hpp"
#include "controller-config-checks.hpp"
#include "gu-state-disable-checks.hpp"
#include <iostream>
namespace ff4 {
inline void check_native_display_mode_return(psprecomp::Runtime &rt,ThreadServices &threads){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native display return mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto sp=before.gpr[29],global=before.gpr[16];
    check(threads.current_id()==0x109 && threads.virtual_us==33367 && before.pc==0x08a0efc4 && before.gpr[31]==0x08a0efc4 &&
        !before.gpr[2] && global==0x08af6180 && rt.memory().load32(global+8)==0,"actual completed mode wait and disabled framebuffer publication route");
    auto expected=before;auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes();
    // Native configuration restores its frame; display-buffer's five context
    // writes repeat already-established values, so all RAM must remain identical.
    for(unsigned reg=16;reg<=21;++reg)expected.set_gpr(reg,rt.memory().load32(sp+4*(reg-16)));
    check(expected.gpr[16]==global && rt.memory().load32(sp+24)==0x08a0f5b0 && rt.memory().load32(sp+36)==0x0891e814,
        "actual two saved return frames");
    const auto format=rt.memory().load32(global+0x24),width=rt.memory().load32(global+0x3c),height=rt.memory().load32(global+0x40);
    for(unsigned i=0;i<5;++i){const auto context=global+0x4c+i*0xfc;
        check(rt.memory().load32(context+0x9c)==format && rt.memory().load32(context+0xa0)==width &&
            rt.memory().load32(context+0xa4)==height,"native repeated context stores preserve actual values");}
    expected.set_gpr(16,rt.memory().load32(sp+32));
    expected.set_gpr(2,0);expected.set_gpr(4,0x00110000);expected.set_gpr(5,512);expected.set_gpr(6,0xffffffff);
    expected.set_gpr(7,height);expected.set_gpr(8,1);expected.set_gpr(9,format);
    expected.set_gpr(29,sp+48);expected.set_gpr(31,0x0891e820);expected.pc=0x08a0f5ec;
    const bool depth=rt.has_function(0x08a0f5ec);unsigned depth_entries=0;
    if(depth){
        const auto depth_cpu=expected;const auto depth_ram=ram;
        controller_update_observer=[&,depth_cpu,depth_ram](auto &runtime,auto &cpu,unsigned pc){
            if(pc!=0x08a0f5ec)return;
            ++depth_entries;
            check(ThreadServices::same_context(cpu,depth_cpu) && runtime.memory().bytes()==depth_ram &&
                runtime.memory().vram_bytes()==vram,"actual original depth-buffer entry CPU/RAM/VRAM");
        };
        psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);
        psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
        const auto context=rt.memory().load32(global+0x48),command=rt.memory().load32(context+8);
        check(context==global+0x4c && command==0x48afe37c && rt.memory().load32(global+0x34)==0x88000 &&
            rt.memory().load32(global+0x38)==512,"actual stalled list pointer and prior automatic depth buffer");
        auto word=[&](unsigned address,unsigned value){const auto offset=psprecomp::GuestMemory::canonical(address)-psprecomp::GuestMemory::kPhysicalBase;
            check(offset<=ram.size()-4,"predicted depth write range");std::memcpy(ram.data()+offset,&value,4);};
        word(command,0x9f000200);word(command+4,0x9e110000);word(context+8,command+8);
        word(global+0x34,0x110000);word(global+0x38,512);
        for(auto [reg,value]:{std::pair{2u,command+8},{3u,0x110000u},{4u,6u},{6u,0x9e000000u},{7u,0x9f000200u},
            {9u,command},{10u,global},{11u,command+4},{12u,0x9e110000u},{13u,context},{14u,0x9f000000u},
            {15u,0u},{24u,0x9f000000u},{25u,0u},{31u,0x0891e828u}})expected.set_gpr(reg,value);
        expected.pc=0x08a0f698;
    }
    std::unique_ptr<GuStateDisableChecks> disable;
    if(rt.has_function(0x08a0f698)){
        check(depth && rt.has_function(0x08a0f9d8),"state-disable profile contains original depth and dispatcher");
        disable=std::make_unique<GuStateDisableChecks>(rt,expected,ram);
        auto depth_observer=controller_update_observer;
        controller_update_observer=[&,depth_observer](auto &runtime,auto &cpu,unsigned pc){depth_observer(runtime,cpu,pc);disable->observe(runtime,cpu,pc);};
        expected=disable->expected;ram=disable->ram;
    }
    rt.run(before.pc,10000);
    clear_controller_config_observation();
    check(depth_entries==unsigned(depth) && rt.stop_reason()==(disable?"No recompiled function registered at 0x08A0F7E4":(depth?"No recompiled function registered at 0x08A0F698":"No recompiled function registered at 0x08A0F5EC")) && ThreadServices::same_context(rt.cpu(),expected) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.virtual_us==33367 && threads.current_id()==0x109 &&
        threads.ready_queue==std::deque<std::uint32_t>{0x100} && threads.ready_id==0x100 &&
        threads.threads.at(0x106).waiting_semaphore==0x4000 && threads.threads.at(0x102).delay_until==41684,
        "complete original mode/display-buffer return to depth-buffer helper CPU/RAM/VRAM");
    if(disable){disable->verify(rt);return;}
    std::cout<<(depth?"Original depth-buffer helper emitted two words, advanced list to48AFE384 and replaced automatic depth base with110000/stride512; next original state-disable helper08A0F698 reached; exact CPU/RAM/VRAM passed\n":
        "Original display-mode and display-buffer returns passed; five context updates preserved values; next native depth-buffer helper08A0F5EC reached with base110000 stride512; exact CPU/RAM/VRAM passed\n");
}
}
