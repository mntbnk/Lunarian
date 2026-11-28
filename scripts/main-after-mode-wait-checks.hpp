#pragma once
#include "controller-config-checks.hpp"
#include "controller-sampling-clock.hpp"
#include "display-framebuffer-services.hpp"
#include <cstring>
namespace ff4 {
inline void check_native_main_after_mode_wait(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer,
                                            ControllerSamplingClock &clock,ControllerSamples &samples){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Main after mode wait mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto ram_before=rt.memory().bytes(),vram=rt.memory().vram_bytes();auto ram=ram_before;
    const auto serial=threads.timer_serial,now=threads.virtual_us;const auto delays=threads.delays,expired=threads.expired_delays;
    const auto waits=threads.vblank_waits,expired_waits=threads.expired_vblank_waits,idle=threads.idle_resumes,handoffs=threads.completed_handoffs,switches=threads.completed_wait_switches;
    std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:threads.threads)contexts.emplace(id,t.context);
    const auto display=framebuffer.mode->pending;const auto requests=framebuffer.mode->requests,completions=framebuffer.mode->completions;
    check(rt.stop_reason()=="Thread wait switch pending" && now==50050 && threads.current_id()==0x109 && threads.ready_queue==std::deque<unsigned>{0x100} &&
        threads.pending_handoff && threads.pending_handoff->from==0x109 && threads.pending_handoff->to==0x100 && threads.pending_handoff->wait==ThreadServices::WaitKind::delay &&
        !threads.pending_handoff->resource && threads.pending_handoff->deadline==66734 && ThreadServices::same_context(before,contexts.at(0x109)) &&
        before.pc==0x08a0efc4 && before.gpr[2]==0 && display==DisplayModeServices::Wait{0x109,0x08a0efc4,66734} &&
        framebuffer.state->current==DisplayFramebufferServices::Buffer{0x04088000,512,3} && !framebuffer.state->pending && framebuffer.state->latches==1 &&
        clock.next_deadline()==50868 && samples.unread()==2 && threads.threads.at(0x102).delay_until==66684,"actual staged mode wait and ready Main");
    check(threads.complete_handoff(rt) && threads.current_id()==0x100 && ThreadServices::same_context(rt.cpu(),contexts.at(0x100)) &&
        threads.virtual_us==now && threads.timer_serial==serial+1 && threads.completed_handoffs==handoffs+1 && threads.completed_wait_switches==switches+1 &&
        threads.delays==delays && threads.expired_delays==expired && threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits && threads.idle_resumes==idle &&
        !threads.pending_handoff && threads.ready_queue.empty() && !threads.ready_id && threads.threads.at(0x109).delay_until==66734 &&
        threads.threads.at(0x109).timer_order==serial+1 && !threads.threads.at(0x109).vblank_wait && rt.memory().bytes()==ram_before && rt.memory().vram_bytes()==vram,"real handoff parks display worker and selects exact Main context without time advance");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"handoff preserves every saved context");
    const auto main=rt.cpu();check(main.pc==0x088f0ee0,"original Main loop continuation");
    const auto root=rt.memory().load32(0x08ac9670),object=rt.memory().load32(root),sync=rt.memory().load32(root+4);
    const auto card_root=rt.memory().load32(0x08ac9720),device=rt.memory().load32(card_root),card_sync=rt.memory().load32(card_root+32);
    const auto pending=rt.memory().load32(0x08ac967c),counter=rt.memory().load32(0x08ac9678);
    check(counter==2 && pending==0x10e4 && rt.memory().load32(object)==pending && !rt.memory().load8(object+4) && !rt.memory().load8(object+0x14) &&
        !rt.memory().load8(object+0x16) && !rt.memory().load8(object+0x3a) && !rt.memory().load32(object+0x10) && rt.memory().load32(0x08ac9724)==1 &&
        rt.memory().load8(card_root+4)==1 && !rt.memory().load8(device+4) && !rt.memory().load8(device+0x106) && !rt.memory().load8(device+0x108),"observed third-loop idle root/storage path");
    const unsigned next_counter=3;std::memcpy(ram.data()+0x08ac9678-psprecomp::GuestMemory::kPhysicalBase,&next_counter,4);
    auto root_cpu=main;root_cpu.set_gpr(2,object);root_cpu.set_gpr(4,object);root_cpu.set_gpr(31,0x088f0ef0);root_cpu.pc=0x088f74cc;
    auto tail_cpu=root_cpu;for(const auto [reg,value]:{std::pair{2u,0u},{5u,1u},{6u,sync},{7u,0x08aca278u},{16u,object},{17u,0x08ad0000u},{29u,main.gpr[29]-16},{31u,0x088f76a4u}})tail_cpu.set_gpr(reg,value);tail_cpu.pc=0x088f70f0;
    auto expected=main;expected.set_gpr(2,0);expected.set_gpr(4,0);expected.set_gpr(5,0x08aca290);expected.set_gpr(6,card_sync);expected.set_gpr(7,0x08aca278);expected.set_gpr(31,0x088f0ee0);expected.pc=0x088f0ee0;
    auto queries=threads.exit_status_queries;std::vector<unsigned> query_ids;
    for(unsigned i=0;i<7;++i){const auto index=rt.memory().load32(0x08aca4d0+4*i);check(index<18,"worker status slot range");const auto uid=rt.memory().load32(0x08aca290+32*index);
        check(threads.threads.contains(uid),"actual worker status UID");query_ids.push_back(uid);queries.push_back(uid);}
    const std::vector<unsigned> route{0x088f74cc,0x088f70f0,0x088f6b30,0x088fe4b4,0x088feb8c,0x088f0cd8,0x089325b0,
        0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f7b8,0x08a2f6b8};
    std::vector<unsigned> seen;unsigned locks=0,unlocks=0,status=0,lock_results=0,unlock_results=0;ControllerConfigObservationScope scope;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(std::find(route.begin(),route.end(),pc)!=route.end()){seen.push_back(pc);check(seen.size()<=route.size() && seen.back()==route[seen.size()-1],"third-loop original route order");}
        if(pc==0x088f74cc)check(ThreadServices::same_context(cpu,root_cpu),"original root entry full CPU");
        if(pc==0x088f70f0)check(ThreadServices::same_context(cpu,tail_cpu),"original tail entry full CPU");
        if(pc==0x08931f54){++locks;check(cpu.gpr[4]==(locks<=3?sync:card_sync),"original lock target");}
        if(pc==0x08931fbc){++unlocks;check(cpu.gpr[4]==(unlocks<=3?sync:card_sync),"original unlock target");}
        if(pc==0x088feb8c)check(cpu.gpr[4]==device,"original storage update target");
        if(pc==0x08a2f7b8)check(status<query_ids.size() && cpu.gpr[4]==query_ids[status],"original seven worker-query order");
        check(threads.virtual_us==now && runtime.memory().vram_bytes()==vram,"no implicit time/pixel effects");
    };
    controller_config_observer=[&](auto &,auto &cpu){
        if(cpu.pc==0x08a2f7b8){check(cpu.gpr[2]==0x800201a4,"actual live-worker status result");++status;}
        if(cpu.pc==0x08a2f908){check(cpu.gpr[2]==0,"actual manager mutex acquire");++lock_results;}
        if(cpu.pc==0x08a2f900){check(cpu.gpr[2]==0,"actual manager mutex release");++unlock_results;}
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(main.pc,10000);clear_controller_config_observation();
    check(seen==route && locks==4 && unlocks==4 && lock_results==4 && unlock_results==4 && status==7 && threads.exit_status_queries==queries &&
        rt.stop_reason()=="Idle vblank wait pending" && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"complete native third-loop CPU/RAM/VRAM prediction");
    check(threads.pending_idle_delay && threads.pending_idle_delay->from==0x100 && threads.pending_idle_delay->vblank && threads.pending_idle_delay->deadline==66734 && threads.pending_idle_delay->order==serial+2 &&
        threads.current_id()==0x100 && threads.virtual_us==now && threads.timer_serial==serial+1 && threads.delays==delays && threads.expired_delays==expired &&
        threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits && threads.idle_resumes==idle && threads.completed_handoffs==handoffs+1 &&
        threads.completed_wait_switches==switches+1 && !threads.pending_handoff && threads.ready_queue.empty() && !threads.ready_id && threads.threads.at(0x109).delay_until==66734 &&
        threads.threads.at(0x102).delay_until==66684,"original Main vblank staged with parked display and earlier loader");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x100?expected:contexts.at(id)),"all saved contexts after native Main loop");
    for(const auto address:{sync,card_sync})check(!rt.memory().load32(address+8) && !rt.memory().load32(address+24) && !rt.memory().load32(address+28),"released native mutex objects");
    check(framebuffer.mode->pending==display && framebuffer.mode->requests==requests && framebuffer.mode->completions==completions &&
        framebuffer.state->current==DisplayFramebufferServices::Buffer{0x04088000,512,3} && !framebuffer.state->pending && framebuffer.state->latches==1 &&
        samples.unread()==2 && clock.next_deadline()==50868 && !threads.resume_idle_at_next_timer(rt,clock.next_deadline()) && threads.virtual_us==now && threads.pending_idle_delay,"no display completion, relatch or skipped earlier input");
    std::cout<<"Real display->Main handoff committed at50050; original Main third loop advanced2->3, four lock pairs/seven live-worker queries passed and vblank66734 staged; display66734/loader66684 retained, input50868 blocks timer jump; full CPU/RAM/VRAM passed\n";
}
}
