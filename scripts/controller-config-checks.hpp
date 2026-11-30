#pragma once
#include "controller-config-services.hpp"
#include "thread-services.hpp"
#include <functional>
#include <iostream>
namespace psprecomp {void set_runtime_post_import_hook(void (*)(Runtime &,AllegrexContext &)) noexcept;}
namespace ff4 {
inline std::function<void(psprecomp::Runtime &,psprecomp::AllegrexContext &)> controller_config_observer;
inline void observe_controller_config(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){if(controller_config_observer)controller_config_observer(rt,cpu);}
inline std::function<void(psprecomp::Runtime &,psprecomp::AllegrexContext &,std::uint32_t)> controller_update_observer;
inline void observe_controller_update_dispatch(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::int32_t){if(controller_update_observer)controller_update_observer(rt,cpu,pc);}
inline void observe_controller_update_chain(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::uint32_t){if(controller_update_observer)controller_update_observer(rt,cpu,pc);}
inline void clear_controller_config_observation(){
    psprecomp::set_runtime_post_import_hook(nullptr);controller_config_observer={};
    psprecomp::set_runtime_pre_dispatch_hook(nullptr);psprecomp::set_runtime_pre_chained_call_hook(nullptr);controller_update_observer={};
}
struct ControllerConfigObservationScope {~ControllerConfigObservationScope(){clear_controller_config_observation();}};
inline std::shared_ptr<ControllerConfigServices::State> check_native_controller_config(psprecomp::Runtime &rt,ThreadServices &threads){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("Native controller config mismatch: ")+why+": "+rt.stop_reason());};
    check(rt.stop_reason()=="Missing HLE import sceCtrl::sceCtrlSetSamplingMode" && rt.cpu().pc==0x08a2f6d0 &&
          threads.current_id()==0x109 && rt.cpu().gpr[4]==1,"actual mode entry");
    const auto before=rt.cpu();const auto object=before.gpr[16],sp=before.gpr[29];
    const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end()),defaults=ram;
    auto byte=[&](std::uint32_t p,std::uint8_t value){defaults.at(p-psprecomp::GuestMemory::kPhysicalBase)=value;};
    auto half=[&](std::uint32_t p,std::uint16_t value){
        const auto offset=p-psprecomp::GuestMemory::kPhysicalBase;check(offset<=defaults.size()-2,"expected halfword range");std::memcpy(defaults.data()+offset,&value,2);
    };
    for(unsigned i=0;i<14;++i)byte(object+i,0);
    for(unsigned i=0x10;i<=0x33;++i)byte(object+i,0);
    half(object+0x34,16);half(object+0x36,1);
    for(unsigned i=0x38;i<0x40;++i)byte(object+i,0);
    byte(object+0x41,1);byte(object+0x44,0);
    auto final_cpu=before;final_cpu.set_gpr(2,0);final_cpu.set_gpr(4,object);final_cpu.set_gpr(5,0xffffffff);
    final_cpu.set_gpr(6,0xffffffff);final_cpu.set_gpr(7,0xffffffff);final_cpu.set_gpr(8,object+0x32);final_cpu.set_gpr(9,0);
    final_cpu.set_fpr_bits(12,0);final_cpu.set_gpr(17,rt.memory().load32(sp+4));final_cpu.set_gpr(29,sp+16);
    final_cpu.set_gpr(31,0x0891e520);final_cpu.pc=0x0891e348;
    const bool update=rt.has_function(0x0891e348);
    auto update_ram=defaults;const std::uint16_t mask=0x3f0;
    const auto mask_offset=object+14-psprecomp::GuestMemory::kPhysicalBase;
    std::memcpy(update_ram.data()+mask_offset,&mask,2);
    unsigned update_entries=0;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    ControllerConfigServices config;config.bind(rt);unsigned calls=0;
    ControllerConfigObservationScope scope;
    if(update){
        controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
            if(pc==0x0891e348){
                ++update_entries;check(ThreadServices::same_context(cpu,final_cpu) &&
                    std::equal(update_ram.begin(),update_ram.end(),runtime.memory().bytes().begin()),"native update entry CPU/RAM");
            }
        };
        psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    }
    controller_config_observer=[&](auto &runtime,auto &cpu){
        ++calls;
        auto expected=before;expected.set_gpr(2,0);
        if(calls==2){expected.set_gpr(4,0);expected.set_gpr(31,0x0891dbf8);expected.pc=0x08a2f6e8;}
        if(calls==3){
            expected=final_cpu;expected.set_gpr(4,100);expected.set_gpr(17,1);expected.set_gpr(29,sp);
            expected.set_gpr(31,0x0891dc78);expected.pc=0x08a2f6f0;
        }
        check(calls<=3 && ThreadServices::same_context(cpu,expected),"exact setter result CPU/order");
        const auto &image=calls==3?defaults:ram;
        check(std::equal(image.begin(),image.end(),runtime.memory().bytes().begin()),"setter publication/caller RAM");
    };
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);
    std::cout<<"CONTROLLER CONFIG STOP: "<<rt.stop_reason()<<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
    check(calls==3 && config.state->mode==1 && config.state->cycle==0 && config.state->idle_reset==100 && config.state->idle_back==-1 &&
          config.state->modes==1 && config.state->cycles==1 && config.state->thresholds==1 && !config.state->invalid && !config.state->unavailable,"retained real configuration");
    half(object+0xe,0x3f0);
    for(unsigned i=0x48;i<0x50;++i)byte(object+i,0);
    if(update){
        const auto s=final_cpu.gpr[29];
        auto word=[&](std::uint32_t p,std::uint32_t value){
            const auto offset=p-psprecomp::GuestMemory::kPhysicalBase;check(offset<=defaults.size()-4,"expected update stack range");std::memcpy(defaults.data()+offset,&value,4);
        };
        word(s-16,final_cpu.gpr[16]);word(s-12,final_cpu.gpr[17]);word(s-8,final_cpu.gpr[31]);
        word(s-40,object);word(s-36,final_cpu.gpr[17]);word(s-32,0x0891e36c);
        final_cpu.set_gpr(4,s-48);final_cpu.set_gpr(5,s-44);final_cpu.set_gpr(17,0);final_cpu.set_gpr(29,s-48);
        final_cpu.set_gpr(31,0x0891e2e4);final_cpu.pc=0x08a2f640;
    }
    check(update_entries==unsigned(update) &&
          rt.stop_reason()==(update?"Missing HLE import sceImpose::0x24FD7BCF":"No recompiled function registered at 0x0891E348") && ThreadServices::same_context(rt.cpu(),final_cpu) &&
          std::equal(defaults.begin(),defaults.end(),rt.memory().bytes().begin()),"native field/reset CPU/RAM");
    check(rt.memory().load32(0x08ac9cd8)==0 && threads.current_id()==0x109 && threads.virtual_us==16684 &&
          threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x100).delay_until==17684 && threads.threads.at(0x102).delay_until==41684,"unpublished object and retained timers");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"saved contexts");
    std::cout<<"Native analog/cycle-zero/idle100,-1 requests retained; original field setters/reset completed with exact CPU/RAM; no polling samples supplied\n";
    if(update)std::cout<<"Original update queried PSP language/button preferences; query buffers untouched at the unsupported service\n";
    return config.state;
}
}
