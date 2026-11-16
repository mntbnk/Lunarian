#pragma once
#include "thread-services.hpp"
#include "lwmutex-services.hpp"
#include "memstick-process-checks.hpp"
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
    unsigned entries=0,tail_entries=0,predicate_entries=0,device_entries=0,locks=0,unlocks=0;
    const bool tail=rt.has_function(0x088f70f0);
    const bool predicate=rt.has_function(0x088f6b30);
    const bool memstick=rt.has_function(0x088feb8c);
    check(!memstick || predicate,"complete memory-stick processor profile");
    check(!predicate || (tail && rt.has_function(0x088fe4b4)),"complete predicate/getter profile");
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
    const auto expected_tail_entry=expected_cpu;
    const auto tail_entry_ram=tail?expected_ram:std::vector<std::uint8_t>{};
    if(tail){
        check(rt.memory().load8(object+0x3a)==0,"actual tail flag-clear path");
        write(sp-32,object);write(sp-28,0x08ad0000);write(sp-24,0x088f76a4);
        write(sp-48,0x088f7124);write(sp-64,0);write(sp-60,0x08932018);
        expected_cpu.set_gpr(2,object);expected_cpu.set_gpr(4,object);
        expected_cpu.set_gpr(16,expected_entry.gpr[16]);expected_cpu.set_gpr(17,expected_entry.gpr[17]);
        expected_cpu.set_gpr(29,sp);expected_cpu.set_gpr(31,0x088f0f00);expected_cpu.pc=0x088f6b30;
    }
    const auto expected_predicate_entry=expected_cpu;
    const auto predicate_entry_ram=predicate?expected_ram:std::vector<std::uint8_t>{};
    auto expected_device_entry=expected_cpu;
    if(predicate){
        check(rt.memory().load32(object+16)==0,"actual predicate state-zero path");
        write(sp-16,expected_entry.gpr[16]);write(sp-12,expected_entry.gpr[17]);
        write(sp-8,expected_entry.gpr[18]);write(sp-4,0x088f0f00);
        write(sp-32,0x088f6b74);write(sp-48,0x08ad0000);write(sp-44,0x08932018);
        expected_device_entry.set_gpr(2,1);expected_device_entry.set_gpr(4,0);
        expected_device_entry.set_gpr(31,0x088f0f10);expected_device_entry.pc=0x088fe4b4;
        const auto device=rt.memory().load32(rt.memory().load32(0x08ac9720));
        expected_cpu=expected_device_entry;expected_cpu.set_gpr(2,device);expected_cpu.set_gpr(4,device);
        expected_cpu.set_gpr(31,0x088f0f18);expected_cpu.pc=0x088feb8c;
    }
    std::unique_ptr<MemstickProcessChecks> memstick_checks;
    if(memstick)memstick_checks=std::make_unique<MemstickProcessChecks>(rt,expected_cpu,expected_ram);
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
        if(pc==0x08931f54 && cpu.gpr[4]==sync)++locks;
        if(pc==0x08931fbc && cpu.gpr[4]==sync)++unlocks;
        if(memstick_checks)memstick_checks->observe(runtime,cpu,pc);
        if(tail && pc==0x088f70f0){
            ++tail_entries;check(ThreadServices::same_context(cpu,expected_tail_entry) &&
                std::equal(tail_entry_ram.begin(),tail_entry_ram.end(),runtime.memory().bytes().begin()),"tail entry full CPU/RAM");
        }
        if(predicate && pc==0x088f6b30){
            ++predicate_entries;check(ThreadServices::same_context(cpu,expected_predicate_entry) &&
                std::equal(predicate_entry_ram.begin(),predicate_entry_ram.end(),runtime.memory().bytes().begin()),"predicate entry full CPU/RAM");
        }
        if(predicate && pc==0x088fe4b4){
            ++device_entries;check(ThreadServices::same_context(cpu,expected_device_entry) &&
                std::equal(expected_ram.begin(),expected_ram.end(),runtime.memory().bytes().begin()),"native predicate result and device getter entry");
        }
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_main_process_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_main_process_chain);
    rt.run(rt.cpu().pc,10000);
    std::cout << "MAIN PROCESS STOP: " << rt.stop_reason() << " uid=" << std::hex << threads.current_id().value_or(0xffffffff)
              << " pc=" << rt.cpu().pc << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29]
              << " locks=" << locks << " unlocks=" << unlocks << " counter=" << rt.memory().load32(0x08ac9678)
              << " pending=" << rt.memory().load32(0x08ac967c) << " flags=" << rt.memory().load32(object+20) << '\n';
    check(entries==1 && tail_entries==unsigned(tail) && predicate_entries==unsigned(predicate) && device_entries==unsigned(predicate) &&
          locks==(predicate?3u:(tail?2u:1u)) && unlocks==locks && threads.current_id()==0x100 &&
          (memstick || rt.stop_reason()==(predicate?"No recompiled function registered at 0x088FEB8C":(tail?"No recompiled function registered at 0x088F6B30":"No recompiled function registered at 0x088F70F0"))),
          "exact processing path and next boundary");
    if(memstick_checks)memstick_checks->verify(rt);
    else{
        check(ThreadServices::same_context(rt.cpu(),expected_cpu),"complete predicted CPU");
        check(std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()),"complete predicted RAM writes");
    }
    check(mutexes.locks==host_locks+locks+(memstick_checks?memstick_checks->locks:0) &&
          mutexes.unlocks==host_unlocks+unlocks+(memstick_checks?memstick_checks->unlocks:0) && mutexes.creates==host_creates &&
          rt.memory().load32(sync+8)==0 && rt.memory().load32(sync+24)==0 && rt.memory().load32(sync+28)==0,"released host/guest lightweight mutex");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"saved thread contexts");
    std::cout << "Native main processing copied pending flags, advanced counter and released its mutex; complete predicted CPU/RAM and saved contexts passed\n";
    if(tail)std::cout << "Native tail read its clear flag under a second mutex pair; actual processing epilogue restored caller stack/registers\n";
    if(predicate)std::cout << "Native state-zero predicate returned one under a third mutex pair; main passed the actual memory-stick device to its next untranslated processor\n";
}
}
