#pragma once
#include "storage-metadata-services.hpp"
#include "worker-constructor-checks.hpp"
#include <cstdlib>
#include <functional>
#include <iostream>
namespace ff4 {
inline std::function<void(psprecomp::Runtime &,psprecomp::AllegrexContext &,std::uint32_t)> worker_init_observer;
inline void observe_worker_init_dispatch(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::int32_t){if(worker_init_observer)worker_init_observer(rt,cpu,pc);}
inline void observe_worker_init_chain(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::uint32_t){if(worker_init_observer)worker_init_observer(rt,cpu,pc);}
struct WorkerInitObservationScope {
    ~WorkerInitObservationScope(){psprecomp::set_runtime_pre_dispatch_hook(nullptr);psprecomp::set_runtime_pre_chained_call_hook(nullptr);worker_init_observer={};}
};
inline void check_native_storage_metadata(psprecomp::Runtime &rt,ThreadServices &threads){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("Native metadata mismatch: ")+why+": "+rt.stop_reason());};
    const auto root=std::getenv("FF4_MEMSTICK_ROOT");check(root && *root,"storage root");
    check(rt.stop_reason()=="Missing HLE import IoFileMgrForUser::sceIoGetstat" && rt.cpu().pc==0x08a2f990 &&
          threads.current_id()==0x100 && threads.virtual_us==16684,"actual Getstat entry");
    const auto before=rt.cpu();const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> expected_ram(bytes.begin(),bytes.end());
    const auto serial=threads.timer_serial;const auto queue=threads.ready_queue;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    StorageMetadataServices metadata(root);metadata.bind(rt,threads,1000);
    rt.run(before.pc,10000);
    check(metadata.state->queries==1 && metadata.state->last.has_value(),"host query recorded");
    const auto &record=*metadata.state->last;
    check(record.path=="ms0:/PSP/SAVEDATA/ULUS10560Install/PARAM.SFO" && record.output==before.gpr[5] &&
          (record.value.result==0 || record.value.result==StorageMetadata::missing),"real query identity/result");
    if(!record.value.result){
        const auto offset=record.output-psprecomp::GuestMemory::kPhysicalBase;
        std::copy(record.value.fields.begin(),record.value.fields.end(),expected_ram.begin()+offset);
    }
    auto expected=before;expected.set_gpr(2,record.value.result);expected.pc=before.gpr[31];
    check(rt.stop_reason()=="Thread wait switch pending" && threads.pending_handoff && threads.pending_handoff->from==0x100 &&
          threads.pending_handoff->deadline==17684 && threads.ready_queue==queue && threads.timer_serial==serial &&
          ThreadServices::same_context(rt.cpu(),expected) && std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()),"exact staged metadata CPU/RAM/wait");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x100?expected:contexts.at(id)),"saved contexts before switch");
    const auto selected=threads.pending_handoff->to;
    check(selected==0x109 && contexts.at(selected).pc==0x0893294c,"actual ready main-worker selection");
    check(threads.complete_handoff(rt) && threads.current_id()==selected && threads.virtual_us==16684 &&
          threads.timer_serial==serial+1 && threads.threads.at(0x100).delay_until==17684 &&
          threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x102).delay_until==41684,"metadata wait/earlier timers");
    std::cout<<"Actual host Getstat result="<<std::hex<<record.value.result<<"; caller parked until17684; selected uid="<<selected
             <<" entry="<<rt.cpu().pc<<" sp="<<rt.cpu().gpr[29]<<'\n';
    auto worker_expected=rt.cpu();worker_expected.set_gpr(2,1);worker_expected.set_gpr(4,1);
    worker_expected.set_gpr(31,0x0893297c);worker_expected.pc=0x0892b02c;
    check(rt.memory().load32(0x08ac96c8)!=0 && rt.memory().load32(0x08ac96d8)!=0,"actual device/decode readiness globals");
    const bool initialize=rt.has_function(0x0892b02c);
    unsigned flag_entries=0;
    std::unique_ptr<WorkerConstructorChecks> constructor_checks;
    WorkerInitObservationScope observation_scope;
    if(initialize){
        const auto entry=worker_expected;
        worker_init_observer=[&,entry](auto &runtime,auto &cpu,unsigned pc){
            if(constructor_checks)constructor_checks->observe(runtime,cpu,pc);
            if(pc==0x0892b02c){
                ++flag_entries;check(ThreadServices::same_context(cpu,entry) &&
                    std::equal(expected_ram.begin(),expected_ram.end(),runtime.memory().bytes().begin()),"flag-set entry full CPU/RAM");
            }
        };
        check(worker_expected.vfpu_ctrl[0]==0xe4 && worker_expected.vfpu_ctrl[1]==0xe4 && worker_expected.vfpu_ctrl[2]==0 &&
              rt.memory().load8(0x08aca0b4)==0,"actual initial prefix/flag state");
        worker_expected.set_gpr(1,0x40c90fdb);worker_expected.set_gpr(5,0x08ad0000);worker_expected.set_gpr(31,0x089329a8);
        worker_expected.pc=0x0891e60c;
        // Physical lanes in matrix7: scalar constants and zero/identity groups.
        // Do not call the generated instruction's runtime helpers.
        worker_expected.vfpu[112]=std::bit_cast<float>(0x40c90fdbu);
        worker_expected.vfpu[113]=std::bit_cast<float>(0x437f0000u);
        worker_expected.vfpu[114]=std::bit_cast<float>(0x40490fdbu);
        worker_expected.vfpu[115]=std::bit_cast<float>(0x3f22f983u);
        worker_expected.vfpu[119]=0;
        for(unsigned lane=120;lane<=126;++lane)worker_expected.vfpu[lane]=0;
        worker_expected.vfpu[127]=1;
        if(rt.has_function(0x0891e60c)){
            auto ram=expected_ram;ram.at(0x08aca0b4-psprecomp::GuestMemory::kPhysicalBase)=1;
            constructor_checks=std::make_unique<WorkerConstructorChecks>(rt,threads,worker_expected,ram);
        }
        psprecomp::set_runtime_pre_dispatch_hook(&observe_worker_init_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_worker_init_chain);
    }
    rt.run(rt.cpu().pc,10000);
    std::cout<<"METADATA WAIT WORKER STOP: "<<rt.stop_reason()<<" uid="<<std::hex<<threads.current_id().value_or(0xffffffff)
             <<" pc="<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
    if(initialize)expected_ram.at(0x08aca0b4-psprecomp::GuestMemory::kPhysicalBase)=1;
    if(constructor_checks){check(flag_entries==1,"flag setter observed before constructor");constructor_checks->verify(rt);}
    else{
    check(flag_entries==unsigned(initialize) &&
          rt.stop_reason()==(initialize?"No recompiled function registered at 0x0891E60C":"No recompiled function registered at 0x0892B02C") && threads.current_id()==0x109 &&
          ThreadServices::same_context(rt.cpu(),worker_expected) && std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()),"exact native worker CPU/RAM prefix");
    }
    check(threads.virtual_us==16684 && threads.threads.at(0x100).delay_until==17684 && threads.threads.at(0x106).delay_until==16800 &&
          threads.threads.at(0x102).delay_until==41684,"earlier timers remain pending");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x100?expected:contexts.at(id)),"saved contexts after worker execution");
    std::cout<<"Native main worker passed its real readiness getters while metadata caller waited; exact CPU/RAM and pending timer checks passed\n";
    if(initialize && !constructor_checks)std::cout<<"Original flag setter and native VFPU initialization matched all128 lanes/control bits; only the expected global byte changed\n";
}
}
