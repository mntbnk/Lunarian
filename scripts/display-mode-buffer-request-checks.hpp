#pragma once
#include "controller-config-checks.hpp"
#include "controller-sampling-clock.hpp"
#include "display-framebuffer-services.hpp"
namespace ff4 {
inline void check_native_display_mode_buffer_request(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
    ControllerSamplingClock &clock,ControllerSamples &samples){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Display mode buffer request mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto prior=threads;
    const auto mode=*framebuffer.mode;const auto state=*framebuffer.state;
    check(threads.current_id()==0x109 && threads.virtual_us==66734 && before.pc==0x08a0efc4 && before.gpr[16]==0x08af6180 &&
        before.gpr[17]==512 && before.gpr[21]==3 && !before.gpr[2] && !mode.pending && mode.completions==2 &&
        threads.ready_queue==std::deque<unsigned>{0x100} && threads.threads.at(0x102).delay_until==91684 &&
        !threads.pending_handoff && !threads.pending_idle_delay && !state.pending && state.latches==1 && state.requests==1 &&
        state.current==DisplayFramebufferServices::Buffer{0x04088000,512,3} && samples.unread()==3 && clock.next_deadline()==67552 &&
        rt.memory().load32(0x08af6188)==1 && rt.memory().load32(0x08af6194)==0x04000000 && rt.memory().load32(0x08af61b0)==0x88000,
        "actual enabled display continuation with Main ready and loader parked");
    auto entry=before;
    for(const auto [reg,value]:{std::pair{2u,1u},{4u,0x04088000u},{5u,512u},{6u,3u},{7u,1u},{8u,1u},{9u,0x04000000u},{10u,0x88000u},{31u,0x08a0f010u}})entry.set_gpr(reg,value);
    entry.pc=0x08a2f6b0;auto returned=entry;returned.set_gpr(2,0);
    unsigned entries=0,results=0;ControllerConfigObservationScope scope;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc!=0x08a2f6b0)return;
        ++entries;check(entries==1 && ThreadServices::same_context(cpu,entry) && runtime.memory().bytes()==ram && runtime.memory().vram_bytes()==vram,
            "original enabled branch and actual framebuffer import entry full CPU/RAM/VRAM");
    };
    controller_config_observer=[&](auto &runtime,auto &cpu){
        check(cpu.pc==0x08a2f6b0 && ++results==1 && ThreadServices::same_context(cpu,returned),"actual successful framebuffer result full CPU");
        // Deliberate diagnostic pause after a real successful API effect.
        // Do not resume this snapshot at the import: a longer profile must
        // replay from08A0EFC4 with this pause disabled to avoid a duplicate call.
        runtime.stop("Display framebuffer request checkpoint");
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);rt.run(before.pc,10000);clear_controller_config_observation();
    check(entries==1 && results==1 && rt.stop_reason()=="Display framebuffer request checkpoint" && ThreadServices::same_context(rt.cpu(),returned) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && framebuffer.state->pending==DisplayFramebufferServices::Pending{{0x04088000,512,3},{0,480,272},83417} &&
        framebuffer.state->requests==state.requests+1 && framebuffer.state->current==state.current && framebuffer.state->latches==state.latches &&
        framebuffer.state->refused==state.refused && framebuffer.mode->mode==mode.mode && framebuffer.mode->pending==mode.pending &&
        framebuffer.mode->requests==mode.requests && framebuffer.mode->completions==mode.completions && framebuffer.mode->refused==mode.refused,
        "real deferred request only; no immediate latch, pixels or mode change");
    check(threads.virtual_us==prior.virtual_us && threads.timer_serial==prior.timer_serial && threads.current_id()==0x109 &&
        threads.ready_queue==prior.ready_queue && threads.ready_id==prior.ready_id && threads.delays==prior.delays && threads.expired_delays==prior.expired_delays &&
        threads.vblank_waits==prior.vblank_waits && threads.expired_vblank_waits==prior.expired_vblank_waits && threads.idle_resumes==prior.idle_resumes &&
        threads.completed_handoffs==prior.completed_handoffs && threads.completed_wait_switches==prior.completed_wait_switches &&
        !threads.pending_handoff && !threads.pending_idle_delay && threads.threads.at(0x102).delay_until==91684 && threads.threads.at(0x106).waiting_semaphore==0x4000 &&
        samples.unread()==3 && clock.next_deadline()==67552 && threads.memory.blocks.size()==prior.memory.blocks.size(),"all earlier scheduling/input/module ownership retained");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,prior.threads.at(id).context),"every saved CPU context unchanged");
    for(const auto &[at,block]:prior.memory.blocks)check(threads.memory.blocks.at(at).size==block.size && threads.memory.blocks.at(at).owner==block.owner,"every shared allocation retained");
    std::cout<<"Original enabled display branch requested04088000/512/RGBA8888 for83417 at66734; real API success verified, deliberate post-import diagnostic pause before native epilogue; full CPU/RAM/VRAM passed; ready Main, input67552 and loader91684 retained, no relatch/pixels\n";
}
}
