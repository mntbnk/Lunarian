#pragma once
#include "utility-module-services.hpp"
#include "main-process-checks.hpp"
#include <iostream>
namespace ff4 {
inline std::shared_ptr<UtilityModuleServices::State> check_avcodec_load(psprecomp::Runtime &rt,ThreadServices &threads,const LwMutexServices &mutexes){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("AVCODEC load mismatch: ")+why+": "+rt.stop_reason());};
    check(rt.stop_reason()=="Utility module backend unavailable: 0x00000300" && threads.current_id()==0x102 &&
          threads.virtual_us==16684 && rt.cpu().pc==0x08a2f420 && rt.cpu().gpr[4]==0x300,"initial boundary");
    const auto before=rt.cpu();auto expected=before;expected.set_gpr(2,0);expected.pc=before.gpr[31];
    const auto ram=rt.memory().bytes();const std::vector<std::uint8_t> bytes(ram.begin(),ram.end());
    const auto queue=threads.ready_queue;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    UtilityModuleServices modules;modules.enable_avcodec_load_state();modules.bind_timed(rt,threads,25000);
    rt.run(before.pc,10000);
    check(rt.stop_reason()=="Thread wait switch pending" && threads.pending_handoff &&
          threads.pending_handoff->from==0x102 && threads.pending_handoff->deadline==41684 &&
          ThreadServices::same_context(rt.cpu(),expected) && threads.ready_queue==queue &&
          threads.virtual_us==16684 && threads.timer_serial==83 &&
          std::equal(bytes.begin(),bytes.end(),rt.memory().bytes().begin()),"load-time state/wait staging");
    check(modules.state->loaded==std::set<std::uint32_t>{0x300} && modules.state->loads==1 &&
          modules.state->backends.empty() && modules.state->attempts==1 && !modules.state->duplicates &&
          !modules.state->failures && threads.threads.at(0x106).delay_until==16800,"module and earlier timer state");
    for(const auto &[id,t]:threads.threads)
        check(ThreadServices::same_context(t.context,id==0x102?expected:contexts.at(id)),"saved contexts");
    const auto selected=threads.pending_handoff->to;
    check(threads.complete_handoff(rt) && threads.current_id()==selected && threads.virtual_us==16684 &&
          threads.timer_serial==84 && threads.threads.at(0x102).delay_until==41684 &&
          !threads.threads.at(0x102).running && threads.threads.at(0x106).delay_until==16800,"deferred scheduler commit");
    std::cout << "AVCODEC load state committed; DevModule parked until41684; selected uid=" << std::hex << selected
              << " pc=" << rt.cpu().pc << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << '\n';
    check(selected==0x100 && rt.cpu().pc==0x088f0ee0,"main continuation selection");
    auto main_expected=rt.cpu();const auto object=rt.memory().load32(rt.memory().load32(0x08ac9670));
    main_expected.set_gpr(2,object);main_expected.set_gpr(4,object);main_expected.set_gpr(31,0x088f0ef0);main_expected.pc=0x088f74cc;
    if(rt.has_function(0x088f74cc)){
        check_native_main_process(rt,threads,mutexes,main_expected,bytes);
    }else{
        rt.run(rt.cpu().pc,10000);
        std::cout << "AVCODEC WAIT WORKER STOP: " << rt.stop_reason() << " uid=" << std::hex << threads.current_id().value_or(0xffffffff)
                  << " pc=" << rt.cpu().pc << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29]
                  << " time=" << std::dec << threads.virtual_us << '\n';
        check(rt.stop_reason()=="No recompiled function registered at 0x088F74CC" && threads.current_id()==0x100 &&
              ThreadServices::same_context(rt.cpu(),main_expected) && std::equal(bytes.begin(),bytes.end(),rt.memory().bytes().begin()),
              "native getter and next untranslated processing boundary");
    }
    check(threads.virtual_us==16684 && threads.timer_serial==84 && !threads.pending_handoff &&
          threads.threads.at(0x102).delay_until==41684 && threads.threads.at(0x106).delay_until==16800 &&
          modules.state->loads==1 && modules.state->loaded==std::set<std::uint32_t>{0x300},"preserved pending timers/module state");
    std::cout << "Actual main continuation matched predicted CPU/RAM; loader remains parked and no timer skipped\n";
    return modules.state;
}
}
