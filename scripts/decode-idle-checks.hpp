#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "data-start-checks.hpp"
#include <iostream>
namespace ff4 {
inline void finish_decode_idle(psprecomp::Runtime &rt,UmdActivationServices &activation,
    std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool data_start=false,bool data_pools=false,
    bool data_idle=false,bool bgm_start=false,bool bgm_process=false,bool bgm_idle=false,bool bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Decode idle checkpoint mismatch"); };
    auto &threads=activation.threads;
    check(rt.stop_reason()=="Thread wait switch pending" && threads.pending_handoff && history.size()==8);
    const auto event=*threads.pending_handoff;
    check(event.from==0x104 && event.to==0x105 && event.wait==ThreadServices::WaitKind::sleep && event.resource==0);
    auto saved=paused; auto bytes=stacks; saved[0x104]=rt.cpu();
    const auto &decode=threads.threads.at(0x104); bytes[0x104].resize(decode.stack_size);
    rt.memory().copy_out(decode.stack_base,bytes[0x104]);
    const auto data=threads.threads.at(0x105).context;
    check(data.pc==0x08932b54 && rt.has_function(data.pc)==data_start && threads.complete_handoff(rt));
    history.push_back(event); if (!data_start) rt.run(rt.cpu().pc,10000);
    std::cout << "DECODE IDLE STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " uid=" << psprecomp::runtime_thread_uid() << '\n';
    check(rt.stop_reason()==(data_start?"Thread wait switch pending":"No recompiled function registered at 0x08932B54") &&
          ThreadServices::same_context(rt.cpu(),data) && threads.current_id()==0x105 && psprecomp::runtime_thread_uid()==0x105 &&
          threads.completed_handoffs==9 && threads.completed_wait_switches==7 && history.size()==9 &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101,0x107,0x108} && !threads.pending_handoff);
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x105) && t.ready==(id==0x101 || id==0x107 || id==0x108) &&
              t.sleeping==(id==0x104) && t.waiting_umd.has_value()==(id==0x103) && !t.waiting_semaphore);
    }
    check(threads.threads.at(0x104).context.pc==0x089327c8 && !threads.threads.at(0x104).delay_until &&
          rt.memory().load8(0x08aca30c)==1 && rt.memory().load32(0x08aca2f0)==0x104 &&
          rt.memory().load8(0x08aca32c)==0 && activation.callbacks.objects.at(0x3003).notify_count==1 &&
          activation.callbacks.objects.at(0x3003).notify_argument==0x32 && !activation.activated &&
          activation.activation_deadline==4000 && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 && rt.memory().load32(0x08ac96c8)==0 && saved.size()==6);
    for (const auto &[id,context]:saved) {
        const auto &t=threads.threads.at(id); const auto &before=bytes.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,context) && actual==before);
    }
    check_startup_objects(rt,manager,size,106,92224);
    std::cout << (data_start?"Actual Decode sleep and ninth switch to translated Data validated before execution\n":
                            "Actual Decode empty-list sleep, ninth switch to untranslated Data and six preserved paused-stack/context checks passed\n");
    if (data_start) check_data_start(rt,activation,saved,bytes,manager,size,data_pools,data_idle,&history,bgm_start,bgm_process,bgm_idle,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
