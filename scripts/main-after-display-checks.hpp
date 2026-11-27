#pragma once
#include "display-framebuffer-services.hpp"
#include "controller-config-checks.hpp"
#include "controller-sampling-clock.hpp"
#include <cstring>
namespace ff4 {
inline void check_native_main_after_display(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
    ControllerSamplingClock &clock,ControllerSamples &samples){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Main after display mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes();
    const auto root=rt.memory().load32(0x08ac9670),object=rt.memory().load32(root),sync=rt.memory().load32(root+4);
    const auto card_root=rt.memory().load32(0x08ac9720),device=rt.memory().load32(card_root),card_sync=rt.memory().load32(card_root+32);
    const auto pending=rt.memory().load32(0x08ac967c),counter=rt.memory().load32(0x08ac9678);
    const auto serial=threads.timer_serial;const auto delays=threads.delays,expired_delays=threads.expired_delays;
    const auto waits=threads.vblank_waits,expired_waits=threads.expired_vblank_waits;
    const auto idle=threads.idle_resumes,handoffs=threads.completed_handoffs,switches=threads.completed_wait_switches;
    const auto display=framebuffer.state->pending;const auto requests=framebuffer.state->requests;
    std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    check(before.pc==0x088f0ee0 && threads.current_id()==0x100 && threads.virtual_us==33367 && !threads.pending_idle_delay &&
        threads.ready_queue.empty() && !threads.ready_id && display==DisplayFramebufferServices::Pending{{0x04088000,512,3},{0,480,272},50050} &&
        !framebuffer.state->current && counter==1 && pending==0x10e4 && rt.memory().load32(object)==pending &&
        !rt.memory().load8(object+4) && !rt.memory().load8(object+0x14) && !rt.memory().load8(object+0x16) && !rt.memory().load8(object+0x3a) &&
        !rt.memory().load32(object+0x10) && rt.memory().load32(0x08ac9724)==1 && rt.memory().load8(card_root+4)==1 &&
        !rt.memory().load8(device+4) && !rt.memory().load8(device+0x106) && !rt.memory().load8(device+0x108),"actual second-loop clear-flag path");
    // On this source-inspected path the masked pending bits do not change root
    // state. Tail/predicate/storage leave their objects unchanged. The seven
    // status queries restore the same caller and residual stack words; only
    // the increment at088F74F8 has a net RAM effect across the complete loop.
    const unsigned next_counter=counter+1;std::memcpy(ram.data()+0x08ac9678-psprecomp::GuestMemory::kPhysicalBase,&next_counter,4);
    auto root_cpu=before;root_cpu.set_gpr(2,object);root_cpu.set_gpr(4,object);root_cpu.set_gpr(31,0x088f0ef0);root_cpu.pc=0x088f74cc;
    auto tail_cpu=root_cpu;
    for(const auto [reg,value]:{std::pair{2u,0u},{5u,1u},{6u,sync},{7u,0x08aca278u},{16u,object},{17u,0x08ad0000u},
        {29u,before.gpr[29]-16},{31u,0x088f76a4u}})tail_cpu.set_gpr(reg,value);tail_cpu.pc=0x088f70f0;
    auto expected=before;expected.set_gpr(2,0);expected.set_gpr(4,0);expected.set_gpr(5,0x08aca290);expected.set_gpr(6,card_sync);
    expected.set_gpr(7,0x08aca278);expected.set_gpr(31,0x088f0ee0);expected.pc=0x088f0ee0;
    auto queries=threads.exit_status_queries;std::vector<unsigned> query_ids;
    for(unsigned i=0;i<7;++i){const auto index=rt.memory().load32(0x08aca4d0+4*i);check(index<18,"status slot range");
        const auto uid=rt.memory().load32(0x08aca290+32*index);check(threads.threads.contains(uid),"actual query UID");query_ids.push_back(uid);queries.push_back(uid);}
    const std::vector<unsigned> route{0x088f74cc,0x088f70f0,0x088f6b30,0x088fe4b4,0x088feb8c,0x088f0cd8,0x089325b0,
        0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f6b8};
    std::vector<unsigned> seen;unsigned locks=0,unlocks=0,status=0,lock_results=0,unlock_results=0;ControllerConfigObservationScope scope;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(std::find(route.begin(),route.end(),pc)!=route.end()){seen.push_back(pc);check(seen.size()<=route.size() && seen.back()==route[seen.size()-1],"original route order");}
        if(pc==0x088f74cc)check(ThreadServices::same_context(cpu,root_cpu),"full original root entry CPU");
        if(pc==0x088f70f0)check(ThreadServices::same_context(cpu,tail_cpu),"full original tail entry CPU");
        if(pc==0x08931f54){++locks;check(cpu.gpr[4]==(locks<=3?sync:card_sync),"actual lock owner object");}
        if(pc==0x08931fbc){++unlocks;check(cpu.gpr[4]==(unlocks<=3?sync:card_sync),"actual unlock owner object");}
        if(pc==0x088feb8c)check(cpu.gpr[4]==device,"actual idle storage device");
        if(pc==0x08a2f7b8)check(status<query_ids.size() && cpu.gpr[4]==query_ids[status],"seven actual status query entries");
        check(threads.virtual_us==33367 && runtime.memory().vram_bytes()==vram,"no implicit time or pixel writes");
    };
    controller_config_observer=[&](auto &,auto &cpu){
        if(cpu.pc==0x08a2f7b8){check(cpu.gpr[2]==0x800201a4,"actual live worker result");++status;}
        if(cpu.pc==0x08a2f908){check(cpu.gpr[2]==0,"real uncontended mutex acquisition");++lock_results;}
        if(cpu.pc==0x08a2f900){check(cpu.gpr[2]==0,"real mutex release");++unlock_results;}
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);clear_controller_config_observation();
    check(seen==route && locks==4 && unlocks==4 && lock_results==4 && unlock_results==4 && status==7 && threads.exit_status_queries==queries &&
        rt.stop_reason()=="Idle vblank wait pending" && ThreadServices::same_context(rt.cpu(),expected) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"complete original loop CPU/RAM/VRAM prediction");
    check(threads.pending_idle_delay && threads.pending_idle_delay->from==0x100 && threads.pending_idle_delay->vblank &&
        threads.pending_idle_delay->deadline==50050 && threads.pending_idle_delay->order==serial+1 && threads.current_id()==0x100 &&
        threads.virtual_us==33367 && threads.timer_serial==serial && threads.delays==delays && threads.expired_delays==expired_delays &&
        threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits && threads.idle_resumes==idle &&
        threads.completed_handoffs==handoffs && threads.completed_wait_switches==switches && !threads.pending_handoff &&
        !threads.pending_idle_semaphore && !threads.pending_idle_sleep && threads.ready_queue.empty() && !threads.ready_id,
        "original Main vblank staged without committing its wait or skipping earlier events");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x100?expected:contexts.at(id)),"all saved contexts");
    for(const auto address:{sync,card_sync})check(!rt.memory().load32(address+8) && !rt.memory().load32(address+24) && !rt.memory().load32(address+28),"released native mutex objects");
    check(framebuffer.state->pending==display && framebuffer.state->requests==requests && !framebuffer.state->current &&
        !framebuffer.state->latches && !framebuffer.latch_at_boundary(rt,threads),"deferred framebuffer unchanged before its deadline");
    std::cout<<"Original Main second loop advanced counter1->2, completed four real lock pairs and seven worker queries, and staged vblank50050 at33367; full CPU/RAM/VRAM passed; earlier input34185 remains next\n";
#ifdef FF4_MAIN_VBLANK_INPUT_PROBE
    check(samples.unread()==1 && clock.next_deadline()==34185 &&
        !threads.resume_idle_at_next_timer(rt,clock.next_deadline()) && threads.virtual_us==33367 && threads.pending_idle_delay,
        "actual earlier input blocks jumping to module or display timers");
    // Explicit neutral diagnostic input, matching the earlier declared scenario.
    // This is an event at its own deadline, not a guessed historical host key.
    check(clock.sample_idle_at_boundary(rt,threads,{0,128,128},display->deadline) && threads.virtual_us==34185 &&
        clock.next_deadline()==50868 && samples.unread()==2 && ThreadServices::same_context(rt.cpu(),expected) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.pending_idle_delay &&
        threads.pending_idle_delay->vblank && threads.pending_idle_delay->deadline==50050 && threads.pending_idle_delay->order==serial+1 &&
        threads.timer_serial==serial && threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits &&
        threads.expired_delays==expired_delays && threads.idle_resumes==idle,"earlier sample preserves real staged vblank and accounting");
    const auto records=samples.prepare(8,false);
    check(records && records->samples().size()==2 && records->samples()[0].timestamp==17502 && records->samples()[1].timestamp==34185 &&
        records->samples()[1].buttons==0 && records->samples()[1].x==128 && records->samples()[1].y==128,"two actual declared neutral event records retained");
    const auto module_cpu=threads.threads.at(0x102).context;
    const auto event=clock.resume_idle_before_sample(rt,threads,display->deadline);
    check(event && event->from==0x100 && event->to==0x102 && event->wait==ThreadServices::WaitKind::vblank && event->deadline==50050 &&
        threads.virtual_us==41684 && threads.current_id()==0x102 && ThreadServices::same_context(rt.cpu(),module_cpu) &&
        !threads.pending_idle_delay && !threads.pending_handoff && threads.ready_queue.empty() && !threads.ready_id &&
        threads.threads.at(0x100).delay_until==50050 && threads.threads.at(0x100).vblank_wait &&
        threads.threads.at(0x109).delay_until==50050 && threads.threads.at(0x109).vblank_wait &&
        threads.threads.at(0x106).waiting_semaphore==0x4000 && threads.timer_serial==serial+1 && threads.vblank_waits==waits+1 &&
        threads.expired_vblank_waits==expired_waits && threads.delays==delays && threads.expired_delays==expired_delays+1 &&
        threads.idle_resumes==idle+1 && threads.completed_handoffs==handoffs+1 && threads.completed_wait_switches==switches+1 &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && samples.unread()==2 && clock.next_deadline()==50868 &&
        framebuffer.state->pending==display && !framebuffer.state->current && !framebuffer.state->latches &&
        !framebuffer.latch_at_boundary(rt,threads),"actual module timer wins after input; both real vblank waits and pending framebuffer remain intact");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x100?expected:contexts.at(id)),"all contexts after input and timer arbitration");
    std::cout<<"Explicit neutral input34185 delivered during original Main vblank wait; real DevModule selected at41684 pc="<<std::hex<<rt.cpu().pc
        <<"; Main/display worker and framebuffer still pending50050; full CPU/RAM/VRAM passed\n";
#else
    (void)clock;(void)samples;
#endif
}
}
