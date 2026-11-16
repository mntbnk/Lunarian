#pragma once
#include "system-preferences-services.hpp"
#include "controller-config-checks.hpp"
#include "controller-input-checks.hpp"
namespace ff4 {
inline void check_native_system_preferences(psprecomp::Runtime &rt,ThreadServices &threads){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("Native preferences mismatch: ")+why+": "+rt.stop_reason());};
    check(rt.stop_reason()=="Missing HLE import sceImpose::0x24FD7BCF" && rt.cpu().pc==0x08a2f640 && threads.current_id()==0x109,"actual query entry");
    const auto before=rt.cpu();const auto object=before.gpr[16],sp=before.gpr[29],saved_s1=rt.memory().load32(sp+12);
    const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> expected_ram(bytes.begin(),bytes.end());
    auto word=[&](std::uint32_t p,std::uint32_t value){const auto offset=p-psprecomp::GuestMemory::kPhysicalBase;check(offset<=expected_ram.size()-4,"word range");std::memcpy(expected_ram.data()+offset,&value,4);};
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    SystemPreferencesServices prefs; prefs.bind(rt);unsigned calls=0;
    word(sp,1);word(sp+4,1);
    auto completed_ram=expected_ram;
    for(const auto offset:{0x58u,0x5cu,0x60u}){
        const std::uint32_t one=1;std::memcpy(completed_ram.data()+(object+offset-psprecomp::GuestMemory::kPhysicalBase),&one,4);
    }
    completed_ram.at(object+0x64-psprecomp::GuestMemory::kPhysicalBase)=1;
    auto expected=before;expected.set_gpr(2,1);expected.set_gpr(4,object);expected.set_gpr(5,1);
    expected.set_gpr(17,saved_s1);expected.set_gpr(29,sp+32);expected.set_gpr(31,0x0891e39c);expected.pc=0x0891dcfc;
    const bool input=rt.has_function(0x0891dcfc);unsigned input_entries=0;
    ControllerConfigObservationScope scope;
    if(input){
        controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
            if(pc==0x0891dcfc){++input_entries;check(ThreadServices::same_context(cpu,expected) &&
                std::equal(completed_ram.begin(),completed_ram.end(),runtime.memory().bytes().begin()),"input update entry CPU/RAM");}
        };
        psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);
        psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    }
    controller_config_observer=[&](auto &runtime,auto &cpu){
        ++calls;auto expected=before;expected.set_gpr(2,0);
        if(calls==2){
            word(object+0x58,1);word(object+0x5c,1);word(object+0x60,1);
            expected.set_gpr(4,1);expected.set_gpr(5,1);expected.set_gpr(31,0x0891e324);expected.pc=0x08a2f648;
        }
        check(calls<=2 && ThreadServices::same_context(cpu,expected),"get/set order and exact CPU");
        check(std::equal(expected_ram.begin(),expected_ram.end(),runtime.memory().bytes().begin()),"get/set exact RAM");
    };
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);
    check(calls==2 && prefs.state->gets==1 && prefs.state->sets==1 && !prefs.state->refused && prefs.state->language==1 && prefs.state->button==1,"retained profile and native echo");
    check(input_entries==unsigned(input),"input entry observation count");
    if(input)check_native_controller_read(rt,expected,completed_ram);
    else check(rt.stop_reason()=="No recompiled function registered at 0x0891DCFC" && ThreadServices::same_context(rt.cpu(),expected) &&
          std::equal(completed_ram.begin(),completed_ram.end(),rt.memory().bytes().begin()),"native update CPU/RAM");
    check(rt.memory().load32(0x08ac9cd8)==0 && threads.current_id()==0x109 && threads.virtual_us==16684 &&
          threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x100).delay_until==17684 && threads.threads.at(0x102).delay_until==41684,"object publication and timers");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"saved contexts");
    std::cout<<"Native language1/Cross1 query, stored fields and echo setter passed exact CPU/RAM; saved contexts and timers preserved\n";
}
}
