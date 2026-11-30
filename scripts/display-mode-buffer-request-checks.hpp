#pragma once
#include "controller-config-checks.hpp"
#include "controller-sampling-clock.hpp"
#include "display-framebuffer-services.hpp"
#include "gu-context-setup-model.hpp"
#include "manager-checks.hpp"
namespace ff4 {
inline void check_native_display_mode_buffer_request(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
    ControllerSamplingClock &clock,ControllerSamples &samples){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Display mode buffer request mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto prior=threads;
    const auto mode=*framebuffer.mode;const auto state=*framebuffer.state;
#ifdef FF4_GRAPHICS_CONTEXT4_SETUP_PROBE
    constexpr bool pause_after_import=false;
    auto gu_ram=ram;
    const auto gu_pred=GuContextSetupModel::predict_and_apply(gu_ram);
    constexpr std::uint32_t kContext4=GuContextSetupModel::kDefaultGlobal+0x4cu+4u*GuContextSetupModel::kContextStride;
    check(gu_pred.context_address==kContext4,"active GU context must be context4 before replay");
    std::array<std::uint32_t,4> inactive_cursors{};
    for(unsigned i=0;i<4;++i)inactive_cursors[i]=rt.memory().load32(GuContextSetupModel::kDefaultGlobal+0x4cu+i*GuContextSetupModel::kContextStride+8u);
    const auto heap_before=inspect_manager(rt,0x08b0a010u,0x013ffc00u);
#else
    constexpr bool pause_after_import=true;
#endif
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
        if(cpu.pc!=0x08a2f6b0)return;
        check(++results==1 && ThreadServices::same_context(cpu,returned),"actual successful framebuffer result full CPU");
        if(pause_after_import){
            // Deliberate diagnostic pause after a real successful API effect.
            // Do not resume this snapshot at the import: a longer profile must
            // replay from08A0EFC4 with this pause disabled to avoid a duplicate call.
            runtime.stop("Display framebuffer request checkpoint");
        }
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);rt.run(before.pc,10000);clear_controller_config_observation();
    check(entries==1 && results==1 && rt.memory().vram_bytes()==vram &&
        framebuffer.state->pending==DisplayFramebufferServices::Pending{{0x04088000,512,3},{0,480,272},83417} &&
        framebuffer.state->requests==state.requests+1 && framebuffer.state->current==state.current && framebuffer.state->latches==state.latches &&
        framebuffer.state->refused==state.refused && framebuffer.mode->mode==mode.mode && framebuffer.mode->pending==mode.pending &&
        framebuffer.mode->requests==mode.requests && framebuffer.mode->completions==mode.completions && framebuffer.mode->refused==mode.refused,
        "real deferred request only; no immediate latch, pixels or mode change");
#ifdef FF4_GRAPHICS_CONTEXT4_SETUP_PROBE
    check(rt.stop_reason()=="No recompiled function registered at 0x0891B528" &&
        rt.cpu().pc==0x0891b528u && rt.cpu().gpr[31]==0x08907efcu,
        "replayed through 08A0EFE0/08A0F5B0/0891E814/08907E54 to genuine missing function 0x0891B528");
    const auto &mem=rt.memory();
    check(mem.load32(GuContextSetupModel::kDefaultGlobal+0x48u)==kContext4 &&
        mem.load32(kContext4+8u)==gu_pred.cursor_after &&
        mem.load32(0x08ac97ecu)==gu_pred.cursor_after &&
        mem.load32(GuContextSetupModel::kDefaultGlobal+0x34u)==0x110000u &&
        mem.load32(GuContextSetupModel::kDefaultGlobal+0x38u)==512u &&
        mem.load32(GuContextSetupModel::kDefaultGlobal+0x44u)==gu_pred.flags_after &&
        mem.load32(kContext4+0xa8u)==1u && mem.load32(kContext4+0xacu)==0u && mem.load32(kContext4+0xb0u)==0u &&
        mem.load32(kContext4+0xb4u)==479u && mem.load32(kContext4+0xb8u)==271u &&
        mem.load32(kContext4+0xd0u)==0u && mem.load32(kContext4+0xd4u)==0u &&
        mem.load32(kContext4+0xd8u)==65535u && mem.load32(kContext4+0xdcu)==0u,
        "context4 GU defaults state, cursor advance and stored cursor at 0x08AC97EC");
    for(unsigned i=0;i<GuContextSetupModel::kCommandWordCount;++i){
        check(mem.load32(gu_pred.cursor_before+i*4u)==gu_pred.commands[i],"exact context4 GU command buffer word");
    }
    for(unsigned i=0;i<4;++i){
        check(mem.load32(GuContextSetupModel::kDefaultGlobal+0x4cu+i*GuContextSetupModel::kContextStride+8u)==inactive_cursors[i],
            "inactive context0..3 cursors preserved");
    }
    const auto heap_after=inspect_manager(rt,0x08b0a010u,0x013ffc00u);
    const auto alloc1=mem.load32(0x08ac97fcu),alloc2=mem.load32(0x08ac9804u);
    auto has_used=[&](std::uint32_t ptr,std::uint32_t min_size){
        return std::any_of(heap_after.blocks.begin(),heap_after.blocks.end(),[&](const auto &b){
            return b.used && b.header+16u==ptr && b.size>=min_size;
        });
    };
    check(heap_after.blocks.size()==heap_before.blocks.size()+2u && alloc1!=0 && alloc2!=0 && alloc1!=alloc2 &&
        has_used(alloc1,0x0d04u) && has_used(alloc2,0x1b04u) &&
        mem.load32(0x08ac9800u)==0u && mem.load32(0x08ac9808u)==0u,
        "08907E54 two manager allocations and zeroed companion words");
#else
    check(rt.stop_reason()=="Display framebuffer request checkpoint" && ThreadServices::same_context(rt.cpu(),returned) &&
        rt.memory().bytes()==ram,"exact diagnostic post-import checkpoint CPU/RAM");
#endif
    check(threads.virtual_us==prior.virtual_us && threads.timer_serial==prior.timer_serial && threads.current_id()==0x109 &&
        threads.ready_queue==prior.ready_queue && threads.ready_id==prior.ready_id && threads.delays==prior.delays && threads.expired_delays==prior.expired_delays &&
        threads.vblank_waits==prior.vblank_waits && threads.expired_vblank_waits==prior.expired_vblank_waits && threads.idle_resumes==prior.idle_resumes &&
        threads.completed_handoffs==prior.completed_handoffs && threads.completed_wait_switches==prior.completed_wait_switches &&
        !threads.pending_handoff && !threads.pending_idle_delay && threads.threads.at(0x102).delay_until==91684 && threads.threads.at(0x106).waiting_semaphore==0x4000 &&
        samples.unread()==3 && clock.next_deadline()==67552 && threads.memory.blocks.size()==prior.memory.blocks.size(),"all earlier scheduling/input/module ownership retained");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,prior.threads.at(id).context),"every saved CPU context unchanged");
    for(const auto &[at,block]:prior.memory.blocks)check(threads.memory.blocks.at(at).size==block.size && threads.memory.blocks.at(at).owner==block.owner,"every shared allocation retained");
#ifdef FF4_GRAPHICS_CONTEXT4_SETUP_PROBE
    std::cout<<"Replayed 08A0EFC4 without diagnostic pause: deferred framebuffer 04088000/83417 queued once; native epilogues 08A0EFE0/08A0F5B0 and 0891E814 emitted 34 exact GU words into context4 ("
             <<std::hex<<gu_pred.cursor_before<<"->"<<gu_pred.cursor_after<<"); 08907E54 stored cursor at 08AC97EC and completed two manager allocations ("
             <<alloc1<<", "<<alloc2<<"); stopped at genuine missing function 0x0891B528; ready Main, input67552, framebuffer83417, loader91684 and contended SoundMain4000 preserved\n";
#else
    std::cout<<"Original enabled display branch requested04088000/512/RGBA8888 for83417 at66734; real API success verified, deliberate post-import diagnostic pause before native epilogue; full CPU/RAM/VRAM passed; ready Main, input67552 and loader91684 retained, no relatch/pixels\n";
#endif
}
}
