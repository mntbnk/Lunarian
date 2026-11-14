#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "bgm-start-checks.hpp"
#include "bgm-idle-checks.hpp"
#include <iostream>
namespace ff4 {
inline void finish_data_idle(psprecomp::Runtime &rt,UmdActivationServices &activation,
    std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool bgm_start=false,bool bgm_process=false,bool bgm_idle=false,bool bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Data idle checkpoint mismatch"); };
    auto &threads=activation.threads;
    check(rt.stop_reason()=="Thread wait switch pending" && threads.pending_handoff && history.size()==9);
    const auto event=*threads.pending_handoff;
    check(event.from==0x105 && event.to==0x107 && event.wait==ThreadServices::WaitKind::sleep && event.resource==0);
    auto saved=paused; auto bytes=stacks; saved[0x105]=rt.cpu();
    const auto &data=threads.threads.at(0x105); bytes[0x105].resize(data.stack_size);
    rt.memory().copy_out(data.stack_base,bytes[0x105]);
    const auto bgm=threads.threads.at(0x107).context;
    check(bgm.pc==0x08932eb8 && rt.has_function(bgm.pc)==bgm_start && threads.complete_handoff(rt));
    history.push_back(event);
    if (bgm_start) check_bgm_start(rt,activation,manager,size,bgm_process,bgm_idle);
    else rt.run(rt.cpu().pc,10000);
    std::cout << "DATA IDLE STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " uid=" << psprecomp::runtime_thread_uid() << '\n';
    check(rt.stop_reason()==(bgm_idle?"Thread wait switch pending":(bgm_process?"No recompiled function registered at 0x08929E1C":(bgm_start?"No recompiled function registered at 0x0892A78C":"No recompiled function registered at 0x08932EB8"))) &&
          (bgm_start || ThreadServices::same_context(rt.cpu(),bgm)) && threads.current_id()==0x107 && psprecomp::runtime_thread_uid()==0x107 &&
          threads.completed_handoffs==10 && threads.completed_wait_switches==8 && history.size()==10 &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101,0x108} && threads.pending_handoff.has_value()==bgm_idle);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x107) && t.ready==(id==0x101 || id==0x108) &&
              t.sleeping==(id==0x104 || id==0x105) && t.waiting_umd.has_value()==(id==0x103) && !t.waiting_semaphore);
    }
    const auto root=rt.memory().load32(0x08ac96c8);
    check(threads.threads.at(0x105).context.pc==0x089327c8 && !threads.threads.at(0x105).delay_until &&
          rt.memory().load32(0x08aca310)==0x105 && rt.memory().load8(0x08aca32c)==1 && rt.memory().load8(root+16)==1 &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32 &&
          !activation.activated && activation.activation_deadline==4000 && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 && saved.size()==7);
    for (const auto &[id,context]:saved) {
        const auto &t=threads.threads.at(id); const auto &before=bytes.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,context) && actual==before);
    }
    check_startup_objects(rt,manager,size,119,102272);
    std::cout << (bgm_start?"Actual Data sleep, tenth switch, Bgm0 entry/lookup and seven paused-stack/context checks passed\n":
                            "Actual Data empty-list mutex/idle sleep, tenth switch to untranslated Bgm0 and seven paused-stack/context checks passed\n");
    if (bgm_idle) finish_bgm_idle(rt,activation,history,saved,bytes,manager,size,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
