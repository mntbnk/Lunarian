#pragma once
#include "display-framebuffer-services.hpp"
#include "ge-state-list-services.hpp"
#include "interrupt-services.hpp"
#include "controller-config-checks.hpp"
#include <cstring>
namespace ff4 {
inline DisplayFramebufferServices check_native_display_framebuffer(psprecomp::Runtime &rt,ThreadServices &threads,InterruptServices &irq,
    std::shared_ptr<DisplayModeServices::State> mode,const GeStateListServices::State &ge){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native framebuffer mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto sp=before.gpr[29];
    check(rt.stop_reason()=="Missing HLE import sceDisplay::0x289D82FE" && before.pc==0x08a2f6b0 && before.gpr[31]==0x08a0f53c &&
        before.gpr[4]==0x04088000 && before.gpr[5]==512 && before.gpr[6]==3 && before.gpr[7]==1 &&
        threads.current_id()==0x109 && threads.virtual_us==33367 && irq.enabled && !irq.in_interrupt,"actual normal-thread framebuffer request");
    DisplayFramebufferServices service(mode);service.bind(rt,threads);
    auto ram=rt.memory().bytes();const auto initial_ram=ram;const auto vram=rt.memory().vram_bytes();
    const auto registers=ge.registers;const auto lists=ge.lists;
    const auto serial=threads.timer_serial;const auto waits=threads.vblank_waits;const auto expired=threads.expired_vblank_waits;
    const auto handoffs=threads.completed_handoffs;const auto switches=threads.completed_wait_switches;
    const auto main_cpu=threads.threads.at(0x100).context;
    auto import_result=before;import_result.set_gpr(2,0);
    auto wait=before;wait.set_gpr(2,0);wait.set_gpr(4,0x08af6180);wait.set_gpr(16,rt.memory().load32(sp));
    wait.set_gpr(17,rt.memory().load32(sp+4));wait.set_gpr(29,sp+16);wait.set_gpr(31,0x0891eab4);wait.pc=0x08a2f6b8;
    const unsigned enabled=1;std::memcpy(ram.data()+0x08af6188-psprecomp::GuestMemory::kPhysicalBase,&enabled,4);
    unsigned framebuffer_results=0,wait_entries=0;
    controller_config_observer=[&](auto &runtime,auto &cpu){if(cpu.pc!=0x08a2f6b0)return;
        ++framebuffer_results;
        check(ThreadServices::same_context(cpu,import_result) && runtime.memory().bytes()==initial_ram && runtime.memory().vram_bytes()==vram &&
            service.state->pending==DisplayFramebufferServices::Pending{{0x04088000,512,3},{0,480,272},50050} &&
            !service.state->current && !service.state->latches && service.state->requests==1,"real deferred buffer retained with exact nonblocking result");};
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){if(pc!=0x08a2f6b8)return;
        ++wait_entries;
        check(ThreadServices::same_context(cpu,wait) && runtime.memory().bytes()==ram && runtime.memory().vram_bytes()==vram,"original display flag/return and next vblank request exact CPU/RAM/VRAM");};
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);clear_controller_config_observation();auto returned=wait;returned.set_gpr(2,0);returned.pc=returned.gpr[31];
    check(framebuffer_results==1 && wait_entries==1 && rt.stop_reason()=="Thread wait switch pending" && ThreadServices::same_context(rt.cpu(),returned) &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.pending_handoff && threads.pending_handoff->from==0x109 &&
        threads.pending_handoff->to==0x100 && threads.pending_handoff->wait==ThreadServices::WaitKind::vblank && threads.pending_handoff->deadline==50050 &&
        threads.virtual_us==33367 && threads.vblank_waits==waits+1 && threads.timer_serial==serial && !service.latch_at_boundary(rt,threads),
        "actual caller vblank staged without an early framebuffer latch or time jump");
    check(threads.complete_handoff(rt) && threads.current_id()==0x100 && ThreadServices::same_context(rt.cpu(),main_cpu) &&
        threads.threads.at(0x109).delay_until==50050 && threads.threads.at(0x109).vblank_wait && !threads.pending_handoff &&
        threads.ready_queue.empty() && !threads.ready_id && threads.virtual_us==33367 && threads.timer_serial==serial+1 &&
        threads.completed_handoffs==handoffs+1 && threads.completed_wait_switches==switches+1 && threads.expired_vblank_waits==expired &&
        ThreadServices::same_context(threads.threads.at(0x109).context,returned) && ge.registers==registers && ge.lists==lists &&
        service.state->pending && !service.state->current && !service.state->latches && !service.state->refused &&
        rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.threads.at(0x106).waiting_semaphore==0x4000 &&
        threads.threads.at(0x102).delay_until==41684,"original display worker parks; real ready Main selected with all earlier events preserved");
    std::cout<<"Deferred framebuffer04088000/512/8888 queued for50050; original display flag set and worker parked; actual Main continuation selected at33367; full CPU/RAM/VRAM passed; no framebuffer latched or presented\n";
    return service;
}
}
