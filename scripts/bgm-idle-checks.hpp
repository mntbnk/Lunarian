#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "bgm-start-checks.hpp"
#include "background-start-checks.hpp"
#include "idle-resume-checks.hpp"
#include <iostream>
namespace ff4 {
inline void finish_bgm_idle(psprecomp::Runtime &rt,UmdActivationServices &activation,
    std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool run_bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Bgm0 sleep handoff checkpoint mismatch"); };
    auto &threads=activation.threads;
    check(rt.stop_reason()=="Thread wait switch pending" && threads.pending_handoff && history.size()==10);
    const auto event=*threads.pending_handoff;
    check(event.from==0x107 && event.to==0x108 && event.wait==ThreadServices::WaitKind::sleep && event.resource==0 && event.deadline==0);
    auto saved=paused; auto bytes=stacks; saved[0x107]=rt.cpu();
    const auto &bgm0=threads.threads.at(0x107); bytes[0x107].resize(bgm0.stack_size);
    rt.memory().copy_out(bgm0.stack_base,bytes[0x107]);
    const auto next=threads.threads.at(0x108).context;
    check(next.pc==0x08932eb8 && rt.has_function(next.pc) && next.gpr[4]==4 &&
          next.gpr[5]!=0 && rt.memory().load32(next.gpr[5])==1 && threads.complete_handoff(rt));
    history.push_back(event);
    check(ThreadServices::same_context(rt.cpu(),next) && threads.current_id()==0x108 && psprecomp::runtime_thread_uid()==0x108 &&
          threads.completed_handoffs==11 && threads.completed_wait_switches==9 && history.size()==11 &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101} && !threads.pending_handoff);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x108) && t.ready==(id==0x101) &&
              t.sleeping==(id==0x104 || id==0x105 || id==0x107) && t.waiting_umd.has_value()==(id==0x103) && !t.waiting_semaphore);
    }
    check(saved.size()==8 && threads.threads.at(0x107).context.pc==0x089327c8 &&
          !threads.threads.at(0x107).delay_until && rt.memory().load8(0x08aca3cc)==1 &&
          rt.memory().load32(0x08aca3d0)==0x108 && rt.memory().load8(0x08aca3ec)==0 &&
          !activation.activated && activation.activation_deadline==4000 && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32);
    for (const auto &[id,context]:saved) {
        const auto &t=threads.threads.at(id); const auto &before=bytes.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,context) && actual==before);
    }
    check_startup_objects(rt,manager,size,119,102272);
    std::cout << "Actual Bgm0 sleep, eleventh switch to translated but unexecuted Bgm1 and eight paused-stack/context checks passed\n";
    if (!run_bgm1) return;
    check_bgm_start(rt,activation,manager,size,true,true,1);
    check(threads.pending_handoff && history.size()==11);
    const auto second=*threads.pending_handoff;
    check(second.from==0x108 && second.to==0x101 && second.wait==ThreadServices::WaitKind::sleep &&
          second.resource==0 && second.deadline==0);
    saved[0x108]=rt.cpu();
    const auto &bgm1=threads.threads.at(0x108); bytes[0x108].resize(bgm1.stack_size);
    rt.memory().copy_out(bgm1.stack_base,bytes[0x108]);
    const auto background=threads.threads.at(0x101).context;
    check(background.pc==0x08932b1c && rt.has_function(background.pc)==background_start && threads.complete_handoff(rt));
    history.push_back(second);
    if (background_start) check_background_start(rt,activation,manager,size,background_idle);
    else rt.run(rt.cpu().pc,10000);
    std::cout << "BGM1 STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " uid=" << psprecomp::runtime_thread_uid() << '\n';
    check(rt.stop_reason()==(background_idle?"Unsupported wait scheduling state/idle/interrupts":(background_start?"No recompiled function registered at 0x08931CD8":"No recompiled function registered at 0x08932B1C")) &&
          (background_start || ThreadServices::same_context(rt.cpu(),background)) && threads.current_id()==0x101 && psprecomp::runtime_thread_uid()==0x101 &&
          threads.completed_handoffs==12 && threads.completed_wait_switches==10 && history.size()==12 &&
          threads.ready_queue.empty() && !threads.ready_id && !threads.pending_handoff);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x101) && !t.ready &&
              t.sleeping==(id==0x104 || id==0x105 || id==0x107 || id==0x108) &&
              t.waiting_umd.has_value()==(id==0x103) && !t.waiting_semaphore);
        const bool vblank=id==0x100 || id==0x102 || id==0x109;
        check(t.vblank_wait==vblank && t.delay_until.has_value()==(vblank || id==0x106));
        if (t.delay_until) check(*t.delay_until==(id==0x106?210u:16684u) &&
            t.timer_order==(id==0x106?1u:(id==0x102?2u:(id==0x100?3u:4u))));
        if (t.waiting_umd) check(*t.waiting_umd==0x20);
    }
    check(saved.size()==9 && threads.threads.at(0x108).context.pc==0x089327c8 &&
          !threads.threads.at(0x108).delay_until && rt.memory().load8(0x08aca3ec)==1 &&
          !activation.activated && activation.activation_deadline==4000 && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32);
    for (const auto &[id,context]:saved) {
        const auto &t=threads.threads.at(id); const auto &before=bytes.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,context) && actual==before);
    }
    check_startup_objects(rt,manager,size,background_start?125:119,background_start?102560:102272);
    std::cout << (background_start?"Actual Background startup and nine paused-stack/context/deadline checks passed\n":
                                  "Actual Bgm1 sleep, twelfth switch to untranslated Background and nine paused-stack/context checks passed\n");
    if (idle_resume) check_idle_resume(rt,activation,history,saved,bytes,manager,size,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
