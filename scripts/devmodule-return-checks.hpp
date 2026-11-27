#pragma once
#include "display-framebuffer-services.hpp"
#include "controller-config-checks.hpp"
#include "utility-module-services.hpp"
namespace ff4 {
inline void check_native_devmodule_return(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
    std::shared_ptr<UtilityModuleServices::State> modules){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("DevModule return mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();
    const auto display=framebuffer.state->pending;const auto serial=threads.timer_serial;
    const auto delays=threads.delays,expired=threads.expired_delays,waits=threads.vblank_waits,vblank_expired=threads.expired_vblank_waits;
    const auto handoffs=threads.completed_handoffs,switches=threads.completed_wait_switches,idle=threads.idle_resumes;
    std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    check(modules && modules->loaded==std::set<unsigned>{0x300} && modules->loads==1 && modules->attempts==1 && !modules->unavailable &&
        !modules->sascore_load_state_enabled && modules->backends.empty() && before.pc==0x0891d848 && before.gpr[2]==0 && before.gpr[4]==0x300 &&
        before.gpr[16]==0 && before.gpr[18]==0 && before.gpr[20]==0x08ac9cc8 && threads.current_id()==0x102 && threads.virtual_us==41684 &&
        display==DisplayFramebufferServices::Pending{{0x04088000,512,3},{0,480,272},50050} && !framebuffer.state->current &&
        !threads.pending_idle_delay && !threads.pending_handoff && !threads.best_ready(),"actual AVCODEC return and retained load/display state");
    const auto table=rt.memory().load32(0x08ac9cd4);
    check(rt.memory().load32(table+12)==1 && rt.memory().load32(0x08a6eb60)==0x301,"actual next request flag and original module mapping");
    // Original delayed return follows the success branch, advances one slot,
    // then calls the original module-ID mapper for index1. There are no stores.
    auto helper=before;helper.set_gpr(4,1);helper.set_gpr(5,1);helper.set_gpr(6,1);helper.set_gpr(16,8);
    helper.set_gpr(18,1);helper.set_gpr(20,before.gpr[20]+4);helper.set_gpr(31,0x0891d840);helper.pc=0x0891d32c;
    auto expected=helper;expected.set_gpr(2,0x301);expected.set_gpr(4,0x301);expected.set_gpr(5,0x08a6eb5c);
    expected.set_gpr(31,0x0891d848);expected.pc=0x08a2f420;
    unsigned helpers=0,requests=0;ControllerConfigObservationScope scope;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc==0x0891d32c){++helpers;check(ThreadServices::same_context(cpu,helper),"original mapper entry full CPU");}
        if(pc==0x08a2f420){++requests;check(ThreadServices::same_context(cpu,expected),"next module import full CPU");}
        check(runtime.memory().bytes()==ram && runtime.memory().vram_bytes()==vram && threads.virtual_us==41684,"native continuation has no RAM/VRAM/time changes");
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    rt.run(before.pc,10000);clear_controller_config_observation();
    check(helpers==1 && requests==1 && rt.stop_reason()=="Utility module backend unavailable: 0x00000301" &&
        ThreadServices::same_context(rt.cpu(),expected) && modules->attempts==2 && modules->unavailable==1 && modules->last_module==0x301 &&
        modules->loads==1 && modules->loaded==std::set<unsigned>{0x300} && !modules->failures && !modules->duplicates,
        "actual SASCORE request refuses missing load contract without a fabricated return");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"all saved contexts before load support");
    std::cout<<"Original DevModule AVCODEC return advanced to index1 and requested SASCORE301; full CPU/RAM/VRAM passed; unavailable load did not return or change time\n";
#ifdef FF4_SAS_MODULE_LOAD_PROBE
    UtilityModuleServices service;service.state=modules;service.enable_sascore_load_state();service.bind_timed(rt,threads,25000);
    auto returned=expected;returned.set_gpr(2,0);returned.pc=returned.gpr[31];
    rt.run(expected.pc,10000);
    check(rt.stop_reason()=="Idle delay pending" && ThreadServices::same_context(rt.cpu(),returned) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && modules->loaded==std::set<unsigned>{0x300,0x301} &&
        modules->loads==2 && modules->attempts==3 && modules->unavailable==1 && !modules->duplicates && !modules->failures && modules->backends.empty() &&
        threads.pending_idle_delay && threads.pending_idle_delay->from==0x102 && threads.pending_idle_delay->deadline==66684 &&
        !threads.pending_idle_delay->vblank && threads.pending_idle_delay->order==serial+1 &&
        threads.current_id()==0x102 && threads.virtual_us==41684 && threads.timer_serial==serial && threads.delays==delays &&
        threads.expired_delays==expired && threads.vblank_waits==waits && threads.expired_vblank_waits==vblank_expired &&
        threads.completed_handoffs==handoffs && threads.completed_wait_switches==switches && threads.idle_resumes==idle &&
        !threads.pending_handoff && !threads.best_ready(),"real SASCORE load-state ownership and exact-duration idle wait staged");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x102?returned:contexts.at(id)),"all saved contexts after load staging");
    std::cout<<"SASCORE301 bounded load-state ownership retained; actual loader staged until66684 at41684 with no core/audio APIs enabled; earlier framebuffer/vblank50050 preserved\n";
#ifdef FF4_FRAMEBUFFER_LATCH_PROBE
    check(!threads.resume_idle_at_next_timer(rt,display->deadline) && threads.virtual_us==41684 && threads.pending_idle_delay &&
        framebuffer.state->pending==display && !framebuffer.state->current,"unhandled framebuffer event prevents ordinary timer jump");
    const auto &main=threads.threads.at(0x100);const auto &graphics=threads.threads.at(0x109);
    const auto selected=main.priority<graphics.priority || (main.priority==graphics.priority && main.timer_order<graphics.timer_order)?0x100u:0x109u;
    const auto other=selected==0x100?0x109u:0x100u;const auto selected_cpu=contexts.at(selected);
    const auto event=framebuffer.resume_idle_at_latch(rt,threads,50868);
    check(event && event->from==0x102 && event->to==selected && event->wait==ThreadServices::WaitKind::delay && event->deadline==66684 &&
        threads.current_id()==selected && threads.virtual_us==50050 && ThreadServices::same_context(rt.cpu(),selected_cpu) &&
        threads.ready_queue==std::deque<unsigned>{other} && threads.ready_id==other && threads.threads.at(other).ready &&
        !threads.pending_idle_delay && !threads.pending_handoff && threads.threads.at(0x102).delay_until==66684 &&
        !threads.threads.at(0x102).vblank_wait && threads.timer_serial==serial+1 && threads.delays==delays+1 &&
        threads.expired_delays==expired && threads.vblank_waits==waits && threads.expired_vblank_waits==vblank_expired+2 &&
        threads.idle_resumes==idle+1 && threads.completed_handoffs==handoffs+1 && threads.completed_wait_switches==switches+1 &&
        !main.delay_until && !graphics.delay_until && !main.vblank_wait && !graphics.vblank_wait &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && !framebuffer.state->pending &&
        framebuffer.state->current==display->buffer && framebuffer.state->latches==1 && framebuffer.state->requests==1 && !framebuffer.state->refused,
        "framebuffer latch precedes actual same-vblank waiter release; full CPU/RAM/VRAM and timer prediction");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x102?returned:contexts.at(id)),"all saved contexts after joint latch");
    check(!framebuffer.resume_idle_at_latch(rt,threads,50868) && threads.virtual_us==50050 && framebuffer.state->latches==1,
        "no repeated latch or extra time advance");
    std::cout<<"Actual deferred framebuffer04088000 latched at50050 before both vblank waiters released; selected UID="<<std::hex<<selected
        <<" pc="<<rt.cpu().pc<<"; original loader parked66684, input50868 next; full CPU/RAM/VRAM passed, no host presentation\n";
#endif
#else
    (void)serial;(void)delays;(void)expired;(void)waits;(void)vblank_expired;(void)handoffs;(void)switches;(void)idle;
#endif
#ifndef FF4_FRAMEBUFFER_LATCH_PROBE
    check(framebuffer.state->pending==display && !framebuffer.state->current && !framebuffer.state->latches &&
        !framebuffer.latch_at_boundary(rt,threads) && threads.threads.at(0x100).delay_until==50050 && threads.threads.at(0x100).vblank_wait &&
        threads.threads.at(0x109).delay_until==50050 && threads.threads.at(0x109).vblank_wait &&
        threads.threads.at(0x106).waiting_semaphore==0x4000,"all earlier display waits, buffer and SoundMain contention preserved");
#endif
}
}
