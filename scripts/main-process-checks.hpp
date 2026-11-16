#pragma once
#include "thread-services.hpp"
#include "lwmutex-services.hpp"
#include <cstring>
#include <functional>
#include <iostream>
namespace ff4 {
inline std::function<void(psprecomp::Runtime &,psprecomp::AllegrexContext &,std::uint32_t)> main_process_observer;
inline void observe_main_process_dispatch(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::int32_t){
    if(main_process_observer)main_process_observer(rt,cpu,pc);
}
inline void observe_main_process_chain(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::uint32_t){
    if(main_process_observer)main_process_observer(rt,cpu,pc);
}
struct MainProcessObservationScope {
    ~MainProcessObservationScope(){
        psprecomp::set_runtime_pre_dispatch_hook(nullptr);psprecomp::set_runtime_pre_chained_call_hook(nullptr);main_process_observer={};
    }
};
inline void check_native_main_process(psprecomp::Runtime &rt,ThreadServices &threads,
    const LwMutexServices &mutexes,const psprecomp::AllegrexContext &expected_entry,const std::vector<std::uint8_t> &ram_before){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("Main process mismatch: ")+why+": "+rt.stop_reason());};
    unsigned entries=0,locks=0,unlocks=0;
    const auto root=rt.memory().load32(0x08ac9670),object=rt.memory().load32(root),sync=rt.memory().load32(root+4);
    const auto host_locks=mutexes.locks,host_unlocks=mutexes.unlocks,host_creates=mutexes.creates;
    const auto pending=rt.memory().load32(0x08ac967c),counter=rt.memory().load32(0x08ac9678),sp=expected_entry.gpr[29];
    check(pending==0x10e4 && rt.memory().load32(object)==0 && rt.memory().load32(object+20)==0 &&
          rt.memory().load8(object+4)==0 && rt.memory().load32(sync)==2 && rt.memory().load32(sync+8)==0 &&
          rt.memory().load32(sync+24)==0 && rt.memory().load32(sync+28)==0,"observed initial processing path");
    auto expected_ram=ram_before;
    auto write=[&](std::uint32_t address,std::uint32_t value){
        const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;
        check(offset<=expected_ram.size()-4,"expected write range");std::memcpy(expected_ram.data()+offset,&value,4);
    };
    write(0x08ac9678,counter+1);write(object,pending);
    write(sp-16,pending);write(sp-12,expected_entry.gpr[16]);write(sp-8,expected_entry.gpr[17]);write(sp-4,expected_entry.gpr[31]);
    write(sp-32,0x088f769c);write(sp-48,object);write(sp-44,0x08932018);
    auto expected_cpu=expected_entry;
    for(const auto [reg,value]:{std::pair{2u,0u},{4u,object},{5u,1u},{6u,sync},{7u,0x08aca278u},
                               {16u,object},{17u,0x08ad0000u},{29u,sp-16},{31u,0x088f76a4u}})expected_cpu.set_gpr(reg,value);
    expected_cpu.pc=0x088f70f0;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    std::cout << "MAIN PROCESS BEFORE object=" << std::hex << object << " sync=" << sync << " counter=" << rt.memory().load32(0x08ac9678)
              << " pending=" << rt.memory().load32(0x08ac967c) << " flags=" << rt.memory().load32(object+20) << '\n';
    MainProcessObservationScope scope;
    main_process_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc==0x088f74cc){
            ++entries;check(ThreadServices::same_context(cpu,expected_entry) &&
                std::equal(ram_before.begin(),ram_before.end(),runtime.memory().bytes().begin()),"getter entry full CPU/RAM");
        }
        if(pc==0x08931f54)++locks;
        if(pc==0x08931fbc)++unlocks;
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_main_process_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_main_process_chain);
    rt.run(rt.cpu().pc,10000);
    std::cout << "MAIN PROCESS STOP: " << rt.stop_reason() << " uid=" << std::hex << threads.current_id().value_or(0xffffffff)
              << " pc=" << rt.cpu().pc << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29]
              << " locks=" << locks << " unlocks=" << unlocks << " counter=" << rt.memory().load32(0x08ac9678)
              << " pending=" << rt.memory().load32(0x08ac967c) << " flags=" << rt.memory().load32(object+20) << '\n';
    check(entries==1 && locks==1 && unlocks==1 && threads.current_id()==0x100 &&
          rt.stop_reason()=="No recompiled function registered at 0x088F70F0","exact processing path and tail boundary");
    check(ThreadServices::same_context(rt.cpu(),expected_cpu),"complete predicted CPU");
    check(std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()),"complete predicted RAM writes");
    check(mutexes.locks==host_locks+1 && mutexes.unlocks==host_unlocks+1 && mutexes.creates==host_creates &&
          rt.memory().load32(sync+8)==0 && rt.memory().load32(sync+24)==0 && rt.memory().load32(sync+28)==0,"released host/guest lightweight mutex");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"saved thread contexts");
    std::cout << "Native main processing copied pending flags, advanced counter and released its mutex; complete predicted CPU/RAM and saved contexts passed\n";
}
}
