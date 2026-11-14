#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include <iostream>
namespace ff4 {
inline void finish_bgm_idle(psprecomp::Runtime &rt,UmdActivationServices &activation,
    std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size) {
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
}
}
