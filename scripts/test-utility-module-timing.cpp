#include "utility-module-services.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct TimingBackend:ff4::UtilityModuleBackend {
    unsigned calls=0;bool ready=true;
    bool initialize()override{++calls;return ready;}
};
static unsigned continuations=0;
static std::uint32_t expected_result=0;
struct Fixture {
    psprecomp::Runtime rt;
    ff4::ThreadServices threads;
    ff4::UtilityModuleServices modules;
    std::shared_ptr<TimingBackend> backend=std::make_shared<TimingBackend>();
    bool interrupts=true,callbacks=false;
    explicit Fixture(bool use_avcodec_load_state=false){
        threads.allow_wait_switches=true;threads.allow_priority_handoff=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return interrupts;};
        threads.has_pending_callbacks=[this](auto){return callbacks;};
        threads.virtual_us=16684;threads.timer_serial=83;
        auto add=[&](unsigned id,const char *name,unsigned entry,unsigned priority){
            ff4::DormantThread t{name,entry,priority,0,0,0x09e00000+(id-0x100)*0x1000,0x1000};
            t.started=true;t.context.pc=entry;t.context.gpr[31]=entry+4;t.context.gpr[29]=t.stack_base+0xf00;
            threads.threads.emplace(id,t);
        };
        add(0x102,"loader",0x08820000,0x10);add(0x100,"root",0x08821000,0x20);
        add(0x109,"background",0x08822000,0x28);add(0x106,"sound",0x08823000,0x18);
        threads.threads.at(0x102).running=true;
        threads.threads.at(0x100).ready=true;threads.threads.at(0x109).ready=true;
        threads.threads.at(0x106).delay_until=16800;threads.threads.at(0x106).timer_order=83;
        threads.ready_queue={0x100,0x109};threads.ready_id=0x100;
        rt.cpu()=threads.threads.at(0x102).context;
        rt.cpu().gpr[4]=0x300;rt.cpu().gpr[5]=0x12345678;rt.cpu().gpr[2]=0xfeed;
        rt.cpu().set_fpr_bits(3,0x7fc01234);rt.cpu().vfpu_ctrl[0]=0x1234;
        if(use_avcodec_load_state)modules.enable_avcodec_load_state();else modules.provide(0x300,backend);
        modules.bind_timed(rt,threads,25000);
        rt.register_function(0x08820000,[](auto &rt,auto &cpu){rt.invoke_import("sceUtility",0x2a2b3de0,cpu);},"timed_module_fixture");
        rt.register_function(0x08820004,[](auto &rt,auto &cpu){
            check(cpu.gpr[2]==expected_result,"wrong delayed module result");
            ++continuations;rt.stop("Timed module fixture resumed");
        },"timed_module_continuation");
        for(auto entry:{0x08821000u,0x08821004u,0x08822000u,0x08822004u,0x08823000u})
            rt.register_function(entry,[](auto &rt,auto &cpu){cpu.pc=cpu.gpr[31];rt.stop("Virtual clock boundary");},"timing_worker_fixture");
    }
    void call(){rt.run(0x08820000,1);}
    void worker_boundary(){rt.run(rt.cpu().pc,1);check(rt.stop_reason()=="Virtual clock boundary","worker boundary");}
    void refusal(){
        const auto cpu=rt.cpu();const auto ram=rt.memory().bytes();const std::vector<std::uint8_t> bytes(ram.begin(),ram.end());
        const auto now=threads.virtual_us,serial=threads.timer_serial;const auto queue=threads.ready_queue;
        const auto delays=threads.delays;const auto pending=threads.pending_handoff;
        call();
        check(rt.stop_reason()=="Utility module timed wait unsupported: 0x00000300" &&
              ff4::ThreadServices::same_context(cpu,rt.cpu()) && std::equal(bytes.begin(),bytes.end(),rt.memory().bytes().begin()),"refusal CPU/RAM");
        check(threads.virtual_us==now && threads.timer_serial==serial && threads.ready_queue==queue &&
              threads.delays==delays && threads.pending_handoff.has_value()==pending.has_value() &&
              threads.current_id()==0x102 && !backend->calls && modules.state->loaded.empty() && !modules.state->loads,
              "refusal changed scheduler or initialized provider");
    }
};
int main(){
    {
        Fixture f(true);continuations=0;expected_result=0;
        auto expected=f.rt.cpu();expected.pc=expected.gpr[31];expected.set_gpr(2,0);
        const auto ram=f.rt.memory().bytes();const std::vector<std::uint8_t> bytes(ram.begin(),ram.end());
        f.call();
        check(f.rt.stop_reason()=="Thread wait switch pending" && !continuations && !f.backend->calls && f.modules.state->backends.empty() &&
              f.modules.state->loaded.contains(0x300) && f.modules.state->loads==1 &&
              ff4::ThreadServices::same_context(expected,f.rt.cpu()) &&
              std::equal(bytes.begin(),bytes.end(),f.rt.memory().bytes().begin()),"load-time publication/parked context");
        check(f.threads.pending_handoff->deadline==41684 && f.threads.virtual_us==16684 &&
              f.threads.timer_serial==83 && f.threads.complete_handoff(f.rt) &&
              f.threads.current_id()==0x100 && f.threads.threads.at(0x102).delay_until==41684 &&
              f.threads.threads.at(0x102).timer_order==84,"exact duration without DelayThread overhead");
        f.worker_boundary();
        check(f.threads.advance_time_at_boundary(f.rt,115) && f.threads.virtual_us==16799 &&
              !f.threads.pending_handoff && !continuations,"timer must not fire early");
        check(f.threads.advance_time_at_boundary(f.rt,1) && f.threads.pending_handoff &&
              f.threads.pending_handoff->to==0x106 && f.threads.complete_handoff(f.rt) &&
              f.threads.current_id()==0x106 && !continuations && f.threads.threads.at(0x102).delay_until==41684,
              "earlier sound timer must run before module completion");
        f.worker_boundary();
        check(f.threads.request_wait(f.rt,f.rt.cpu(),ff4::ThreadServices::WaitKind::sleep) &&
              f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100,"sound sleep/root continuation");
        f.worker_boundary();
        check(f.threads.advance_time_at_boundary(f.rt,24883) && !continuations && !f.threads.pending_handoff,
              "module resumed before its deadline");
        check(f.threads.advance_time_at_boundary(f.rt,1) && f.threads.virtual_us==41684 &&
              f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x102,"module completion scheduling");
        f.rt.run(f.rt.cpu().pc,1);
        check(continuations==1 && f.rt.cpu().gpr[4]==0x300 && f.rt.cpu().gpr[5]==0x12345678 &&
              f.threads.expired_delays==2,"actual continuation and preserved import arguments");
        expected_result=ff4::UtilityModuleServices::already_loaded;
        f.call();
        check(f.threads.pending_handoff && f.threads.pending_handoff->deadline==66684 &&
              !f.backend->calls && f.modules.state->duplicates==1 && continuations==1 &&
              f.threads.complete_handoff(f.rt),"duplicate must wait without reinitializing");
        f.worker_boundary();
        check(f.threads.advance_time_at_boundary(f.rt,24999) && !f.threads.pending_handoff && continuations==1,
              "duplicate early completion");
        check(f.threads.advance_time_at_boundary(f.rt,1) && f.threads.complete_handoff(f.rt),"duplicate deadline");
        f.rt.run(f.rt.cpu().pc,1);
        check(continuations==2 && f.modules.state->loads==1 && f.threads.delays==2 &&
              f.threads.timer_serial==85,"duplicate delayed error result");
        f.rt.cpu().gpr[4]=0x301;const auto unsupported_cpu=f.rt.cpu();
        f.rt.invoke_import("sceUtility",0x2a2b3de0,f.rt.cpu());
        check(f.rt.stop_reason()=="Utility module backend unavailable: 0x00000301" &&
              ff4::ThreadServices::same_context(unsupported_cpu,f.rt.cpu()) &&
              f.modules.state->loaded==std::set<std::uint32_t>{0x300},"AVCODEC load state advertised SAS support");
        // An actual NID from the private main import inventory remains unbound.
        f.rt.invoke_import("sceAtrac3plus",0x0e2a73ab,f.rt.cpu());
        check(f.rt.stop_reason().starts_with("Missing HLE import sceAtrac3plus::") &&
              ff4::ThreadServices::same_context(unsupported_cpu,f.rt.cpu()),"AVCODEC load state advertised decoder support");
    }
    {
        Fixture f;continuations=0;expected_result=0;bool duplicate_resumed=false;
        f.rt.register_function(0x08821000,[](auto &rt,auto &cpu){
            cpu.gpr[4]=0x300;rt.invoke_import("sceUtility",0x2a2b3de0,cpu);
        },"concurrent_module_fixture");
        // Function-pointer registration cannot capture the local flag.
        f.rt.register_function(0x08821004,[](auto &rt,auto &cpu){
            check(cpu.gpr[2]==ff4::UtilityModuleServices::already_loaded,"concurrent duplicate result");
            rt.stop("Concurrent module duplicate resumed");
        },"concurrent_module_continuation");
        f.call();check(f.threads.complete_handoff(f.rt),"first concurrent park");
        f.rt.run(f.rt.cpu().pc,1);
        check(f.threads.pending_handoff && f.threads.pending_handoff->deadline==41684 &&
              f.modules.state->duplicates==1 && f.backend->calls==1 && f.threads.complete_handoff(f.rt) &&
              f.threads.current_id()==0x109,"second caller must wait on duplicate while first is parked");
        f.worker_boundary();
        check(f.threads.advance_time_at_boundary(f.rt,116) && f.threads.complete_handoff(f.rt) &&
              f.threads.current_id()==0x106,"concurrent waits skipped earlier sound timer");
        f.worker_boundary();
        check(f.threads.request_wait(f.rt,f.rt.cpu(),ff4::ThreadServices::WaitKind::sleep) &&
              f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x109,"concurrent sound sleep");
        f.worker_boundary();
        check(f.threads.advance_time_at_boundary(f.rt,24884) && f.threads.complete_handoff(f.rt) &&
              f.threads.current_id()==0x102 && f.threads.threads.at(0x100).ready &&
              f.threads.timer_serial==85,"simultaneous module completions must preserve both callers");
        f.rt.run(f.rt.cpu().pc,1);
        check(continuations==1 && f.threads.request_wait(f.rt,f.rt.cpu(),ff4::ThreadServices::WaitKind::sleep) &&
              f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100,"first caller sleep/second caller selection");
        f.rt.run(f.rt.cpu().pc,1);duplicate_resumed=f.rt.stop_reason()=="Concurrent module duplicate resumed";
        check(duplicate_resumed && f.modules.state->loads==1 && f.backend->calls==1 && f.threads.expired_delays==3,
              "concurrent duplicate did not resume independently");
    }
    for(unsigned refusal=0;refusal<12;++refusal){
        Fixture f;
        switch(refusal){
        case 0:f.interrupts=false;break;
        case 1:f.callbacks=true;break;
        case 2:f.threads.virtual_us=UINT64_MAX-1;break;
        case 3:f.threads.timer_serial=UINT64_MAX;break;
        case 4:f.threads.ready_queue.clear();f.threads.ready_id.reset();f.threads.threads.at(0x100).ready=false;f.threads.threads.at(0x109).ready=false;break;
        case 5:f.threads.allow_multiple_timers=false;break;
        case 6:f.threads.threads.at(0x106).delay_until=16684;break;
        case 7:f.threads.ready_queue.push_back(0x100);break;
        case 8:f.rt.cpu().gpr[31]=3;break;
        case 9:f.threads.ready_id.reset();break;
        case 10:f.threads.threads.at(0x100).sleeping=true;break;
        case 11:f.threads.allow_wait_switches=false;break;
        }
        f.refusal();
    }
    {
        Fixture f;f.backend->ready=false;const auto cpu=f.rt.cpu();f.call();
        check(f.rt.stop_reason()=="Utility module backend initialization failed: 0x00000300" &&
              ff4::ThreadServices::same_context(cpu,f.rt.cpu()) && !f.threads.pending_handoff &&
              !f.threads.delays && f.modules.state->loaded.empty() && f.backend->calls==1,"failed initialization cannot park or load");
        bool rejected=false;try{f.modules.bind_timed(f.rt,f.threads,0);}catch(const std::runtime_error &){rejected=true;}
        check(rejected,"zero duration accepted");
        rejected=false;try{f.modules.enable_avcodec_load_state();}catch(const std::runtime_error &){rejected=true;}
        check(rejected,"load-state/provider conflict accepted");
        Fixture common(true);rejected=false;
        try{common.modules.provide(0x300,common.backend);}catch(const std::runtime_error &){rejected=true;}
        check(rejected,"provider/load-state conflict accepted");
    }
    std::cout << "Timed module load/duplicate continuations and exact 25000us reference-policy waits passed\n";
    std::cout << "Earlier SoundMain-shaped timer ran at16800 before loader41684; 12 refusal guards and initialization failure passed\n";
    std::cout << "Concurrent load/duplicate callers waited independently and both resumed at41684 without reinitialization\n";
    std::cout << "AVCODEC bookkeeping load and duplicate used no backend/guest allocation; worker bodies are fixtures, media APIs remain unbound\n";
}
