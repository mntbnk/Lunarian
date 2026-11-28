#pragma once
#include "utility-module-services.hpp"
#include "controller-sampling-clock.hpp"
#include "display-framebuffer-services.hpp"
namespace ff4 {
inline void check_native_atrac_module_load(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
    ControllerSamplingClock &clock,ControllerSamples &samples,std::shared_ptr<UtilityModuleServices::State> modules){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("ATRAC module load mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes();const auto memory=threads.memory;
    const auto serial=threads.timer_serial;const auto delays=threads.delays,expired=threads.expired_delays,waits=threads.vblank_waits,expired_waits=threads.expired_vblank_waits;
    const auto idle=threads.idle_resumes,handoffs=threads.completed_handoffs,switches=threads.completed_wait_switches;
    std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:threads.threads)contexts.emplace(id,t.context);
    const auto mode_wait=framebuffer.mode->pending;const auto requests=framebuffer.mode->requests,completed=framebuffer.mode->completions;
    check(rt.stop_reason()=="Utility module backend unavailable: 0x00000302" && before.pc==0x08a2f420 && before.gpr[4]==0x302 && before.gpr[31]==0x0891d848 &&
        threads.current_id()==0x102 && threads.virtual_us==66684 && !threads.pending_idle_delay && !threads.pending_handoff && !threads.best_ready() &&
        modules && modules->loaded==std::set<unsigned>{0x300,0x301} && modules->loads==2 && modules->attempts==4 && modules->unavailable==2 &&
        modules->backends.empty() && !modules->atrac_load_state_enabled && !modules->atrac && !modules->duplicates && !modules->failures &&
        threads.threads.at(0x109).delay_until==66734 && !threads.threads.at(0x109).vblank_wait && threads.threads.at(0x109).timer_order==serial-1 &&
        threads.threads.at(0x100).delay_until==66734 && threads.threads.at(0x100).vblank_wait && threads.threads.at(0x100).timer_order==serial &&
        mode_wait==DisplayModeServices::Wait{0x109,0x08a0efc4,66734} && samples.unread()==3 && clock.next_deadline()==67552,
        "actual unsupported302 request and preserved earlier display/Main waits");
    // Actual shared partition leaves only0x800 bytes after ELF, then the game
    // heap through09F0A000. The next gap ends at the lowest thread09FA4000.
    constexpr unsigned address=0x09f0a000;
    check(memory.begin==0x08804000 && memory.end==0x0a000000 && memory.blocks.size()==13 &&
        memory.blocks.begin()->first==memory.begin && memory.blocks.at(0x08804000).size==0x305800 &&
        memory.blocks.at(0x08b0a000).size==0x1400000 && memory.blocks.at(0x08b0a000).owner=="partition/UserSbrk" &&
        memory.blocks.lower_bound(address)->first==0x09fa4000,"source-independent actual lowest fitting shared gap");
    std::fill(ram.begin()+address-psprecomp::GuestMemory::kPhysicalBase,ram.begin()+address+1536-psprecomp::GuestMemory::kPhysicalBase,0);
    UtilityModuleServices service;service.state=modules;service.enable_atrac_load_state();service.bind_timed(rt,threads,25000);
    auto returned=before;returned.set_gpr(2,0);returned.pc=returned.gpr[31];rt.run(before.pc,10000);
    check(rt.stop_reason()=="Idle delay pending" && ThreadServices::same_context(rt.cpu(),returned) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
        modules->atrac==UtilityModuleServices::AtracLoadRecord{address} && modules->loaded==std::set<unsigned>{0x300,0x301,0x302} &&
        modules->loads==3 && modules->attempts==5 && modules->unavailable==2 && !modules->duplicates && !modules->failures && modules->backends.empty() &&
        threads.memory.blocks.size()==memory.blocks.size()+1 && threads.memory.blocks.at(address).size==0x8000 &&
        threads.memory.blocks.at(address).owner==UtilityModuleServices::atrac_owner && threads.pending_idle_delay &&
        threads.pending_idle_delay->from==0x102 && threads.pending_idle_delay->deadline==91684 && !threads.pending_idle_delay->vblank &&
        threads.pending_idle_delay->order==serial+1 && threads.virtual_us==66684 && threads.current_id()==0x102 &&
        threads.timer_serial==serial && threads.delays==delays && threads.expired_delays==expired && threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits &&
        threads.idle_resumes==idle && threads.completed_handoffs==handoffs && threads.completed_wait_switches==switches && !threads.pending_handoff && !threads.best_ready(),
        "actual load resources, exact context clear, native stub return and25000us staged wait");
    for(const auto &[at,block]:memory.blocks)check(threads.memory.blocks.at(at).size==block.size && threads.memory.blocks.at(at).owner==block.owner,"all existing reservations preserved");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x102?returned:contexts.at(id)),"all saved contexts after load");
    // Only50us to the already-owned display/Main boundary, not25000us to the
    // module result. No framebuffer event is due at this particular boundary.
    const auto event=clock.resume_idle_before_sample(rt,threads);
    check(event && event->from==0x102 && event->to==0x109 && event->wait==ThreadServices::WaitKind::delay && event->deadline==91684 &&
        threads.virtual_us==66734 && threads.current_id()==0x109 && ThreadServices::same_context(rt.cpu(),contexts.at(0x109)) &&
        threads.ready_queue==std::deque<unsigned>{0x100} && threads.ready_id==0x100 && threads.threads.at(0x100).ready &&
        !threads.threads.at(0x100).delay_until && !threads.threads.at(0x100).vblank_wait &&
        !threads.threads.at(0x109).delay_until && !threads.threads.at(0x109).vblank_wait && threads.threads.at(0x102).delay_until==91684 &&
        !threads.pending_idle_delay && !threads.pending_handoff && threads.timer_serial==serial+1 && threads.delays==delays+1 &&
        threads.expired_delays==expired+1 && threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits+1 &&
        threads.idle_resumes==idle+1 && threads.completed_handoffs==handoffs+1 && threads.completed_wait_switches==switches+1 &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"actual display/Main timers win before loader and next input");
    check(framebuffer.mode->pending==mode_wait && framebuffer.mode->requests==requests && framebuffer.mode->completions==completed &&
        service.state->atrac==UtilityModuleServices::AtracLoadRecord{address},"mode completion not published merely by module loading");
    DisplayModeServices display;display.state=framebuffer.mode;
    check(display.complete(threads,rt.cpu()) && !framebuffer.mode->pending && framebuffer.mode->completions==completed+1 &&
        !display.complete(threads,rt.cpu()) && framebuffer.mode->completions==completed+1 && framebuffer.mode->requests==requests &&
        framebuffer.state->current==DisplayFramebufferServices::Buffer{0x04088000,512,3} && !framebuffer.state->pending && framebuffer.state->latches==1 &&
        samples.unread()==3 && clock.next_deadline()==67552 && threads.threads.at(0x106).waiting_semaphore==0x4000 &&
        ThreadServices::same_context(rt.cpu(),contexts.at(0x109)) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,
        "actual display owner completes mode once without native epilogue, relatch, input or semaphore changes");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x102?returned:contexts.at(id)),"all saved contexts after display wake");
    std::cout<<"ATRAC302 load reserved32KiB at09F0A000, recorded version105/six contexts and cleared1536 bytes; native loader staged91684; actual display/Main timers released66734 and display mode completed once; full CPU/RAM/VRAM passed, input67552 next, no decoder API or pixels\n";
}
}
