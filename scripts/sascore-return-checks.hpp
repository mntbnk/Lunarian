#pragma once
#include "controller-config-checks.hpp"
#include "controller-sampling-clock.hpp"
#include "display-framebuffer-services.hpp"
#include "utility-module-services.hpp"
namespace ff4 {
inline void check_native_sascore_return(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
    ControllerSamplingClock &clock,ControllerSamples &samples,std::shared_ptr<UtilityModuleServices::State> modules){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("SASCORE return mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();
    const auto serial=threads.timer_serial;const auto delays=threads.delays,expired=threads.expired_delays,waits=threads.vblank_waits,expired_waits=threads.expired_vblank_waits;
    const auto idle=threads.idle_resumes,handoffs=threads.completed_handoffs,switches=threads.completed_wait_switches;
    std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:threads.threads)contexts.emplace(id,t.context);
    const auto display=framebuffer.mode->pending;const auto requests=framebuffer.mode->requests,completions=framebuffer.mode->completions;
    check(rt.stop_reason()=="Idle vblank wait pending" && threads.current_id()==0x100 && threads.virtual_us==50050 &&
        threads.pending_idle_delay && threads.pending_idle_delay->from==0x100 && threads.pending_idle_delay->deadline==66734 &&
        threads.pending_idle_delay->vblank && threads.pending_idle_delay->order==serial+1 && !threads.pending_handoff && !threads.best_ready() &&
        threads.threads.at(0x102).delay_until==66684 && threads.threads.at(0x109).delay_until==66734 &&
        display==DisplayModeServices::Wait{0x109,0x08a0efc4,66734} && clock.next_deadline()==50868 && samples.unread()==2 &&
        modules && modules->loaded==std::set<unsigned>{0x300,0x301} && modules->loads==2 && modules->attempts==3 && modules->unavailable==1 &&
        modules->avcodec_load_state_enabled && modules->sascore_load_state_enabled && modules->backends.empty() && !modules->duplicates && !modules->failures,
        "actual Main vblank, display wait and SASCORE load state");
    // Explicit next neutral event in this diagnostic scenario, never host input
    // reconstructed after the fact. No guest reader consumes these records.
    check(clock.sample_idle_at_boundary(rt,threads,{0,128,128},66734) && threads.virtual_us==50868 && clock.next_deadline()==67552 &&
        samples.unread()==3 && samples.last_sample_time()==50868 && ThreadServices::same_context(rt.cpu(),before) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.pending_idle_delay &&
        threads.pending_idle_delay->deadline==66734 && threads.pending_idle_delay->order==serial+1 && threads.pending_idle_delay->vblank &&
        threads.timer_serial==serial && threads.delays==delays && threads.expired_delays==expired && threads.vblank_waits==waits &&
        threads.expired_vblank_waits==expired_waits && threads.idle_resumes==idle && threads.completed_handoffs==handoffs &&
        threads.completed_wait_switches==switches,"earlier input preserves staged Main wait and all accounting");
    const auto records=samples.prepare(8,false);
    check(records && records->samples().size()==3,"three unread explicit samples");
    for(unsigned i=0;i<3;++i){const auto &record=records->samples()[i];
        check(record.timestamp==std::array<unsigned,3>{17502,34185,50868}[i] && !record.buttons && record.x==128 && record.y==128,"ordered neutral input records");}
    const auto event=clock.resume_idle_before_sample(rt,threads,66734);const auto loader=contexts.at(0x102);
    check(event && event->from==0x100 && event->to==0x102 && event->wait==ThreadServices::WaitKind::vblank && event->deadline==66734 &&
        threads.current_id()==0x102 && threads.virtual_us==66684 && ThreadServices::same_context(rt.cpu(),loader) && loader.pc==0x0891d848 &&
        loader.gpr[2]==0 && loader.gpr[4]==0x301 && loader.gpr[16]==8 && loader.gpr[18]==1 && loader.gpr[20]==0x08ac9ccc &&
        !threads.pending_idle_delay && !threads.pending_handoff && threads.ready_queue.empty() && !threads.ready_id &&
        threads.threads.at(0x100).delay_until==66734 && threads.threads.at(0x100).vblank_wait &&
        threads.threads.at(0x109).delay_until==66734 && !threads.threads.at(0x109).vblank_wait &&
        !threads.threads.at(0x102).delay_until && !threads.threads.at(0x102).timer_order &&
        threads.timer_serial==serial+1 && threads.delays==delays && threads.expired_delays==expired+1 && threads.vblank_waits==waits+1 &&
        threads.expired_vblank_waits==expired_waits && threads.idle_resumes==idle+1 && threads.completed_handoffs==handoffs+1 &&
        threads.completed_wait_switches==switches+1 && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"actual loader timer precedes display/Main and next input");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"all saved contexts after event arbitration");
    const auto table=rt.memory().load32(0x08ac9cd4);
    check(rt.memory().load32(table+20)==1 && rt.memory().load32(0x08a6eb64)==0x302,"original index2 request and module mapping");
    auto helper=loader;helper.set_gpr(4,2);helper.set_gpr(5,1);helper.set_gpr(6,1);helper.set_gpr(16,16);
    helper.set_gpr(18,2);helper.set_gpr(20,loader.gpr[20]+4);helper.set_gpr(31,0x0891d840);helper.pc=0x0891d32c;
    auto expected=helper;expected.set_gpr(2,0x302);expected.set_gpr(4,0x302);expected.set_gpr(5,0x08a6eb5c);expected.set_gpr(31,0x0891d848);expected.pc=0x08a2f420;
    unsigned helpers=0,imports=0;ControllerConfigObservationScope scope;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc==0x0891d32c){++helpers;check(ThreadServices::same_context(cpu,helper),"original index2 mapper entry full CPU");}
        if(pc==0x08a2f420){++imports;check(ThreadServices::same_context(cpu,expected),"original ATRAC3PLUS request full CPU");}
        check(runtime.memory().bytes()==ram && runtime.memory().vram_bytes()==vram && threads.virtual_us==66684,"native module continuation has no stores/time effects");
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    rt.run(loader.pc,10000);clear_controller_config_observation();
    check(helpers==1 && imports==1 && rt.stop_reason()=="Utility module backend unavailable: 0x00000302" &&
        ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
        modules->attempts==4 && modules->unavailable==2 && modules->last_module==0x302 && modules->loads==2 &&
        modules->loaded==std::set<unsigned>{0x300,0x301} && !modules->duplicates && !modules->failures && modules->backends.empty(),
        "actual ATRAC3PLUS request refuses missing backend without fabricated result");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"unsupported load preserves every saved context");
    check(threads.virtual_us==66684 && threads.current_id()==0x102 && !threads.pending_idle_delay && !threads.pending_handoff && !threads.best_ready() &&
        threads.timer_serial==serial+1 && threads.delays==delays && threads.expired_delays==expired+1 && threads.vblank_waits==waits+1 &&
        threads.expired_vblank_waits==expired_waits && threads.idle_resumes==idle+1 && threads.completed_handoffs==handoffs+1 &&
        threads.completed_wait_switches==switches+1 && threads.threads.at(0x100).delay_until==66734 && threads.threads.at(0x100).vblank_wait &&
        threads.threads.at(0x109).delay_until==66734 && !threads.threads.at(0x109).vblank_wait &&
        framebuffer.mode->pending==display && framebuffer.mode->requests==requests && framebuffer.mode->completions==completions &&
        framebuffer.state->current==DisplayFramebufferServices::Buffer{0x04088000,512,3} && !framebuffer.state->pending && framebuffer.state->latches==1 &&
        samples.unread()==3 && clock.next_deadline()==67552 && threads.threads.at(0x106).waiting_semaphore==0x4000,
        "unsupported module retains later display/Main/input and contended SoundMain semaphore");
    std::cout<<"Explicit neutral input50868 delivered; actual SASCORE loader returned at66684 before display/Main66734; original index1->2 requested ATRAC3PLUS302 and stopped at unavailable backend; full CPU/RAM/VRAM passed, no fabricated load/audio return\n";
}
}
