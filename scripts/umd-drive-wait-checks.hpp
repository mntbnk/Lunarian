#pragma once
#include "umd-drive-wait-services.hpp"
#include "manager-checks.hpp"
#include "decode-start-checks.hpp"
#include <iostream>
namespace ff4 {
inline void check_umd_drive_wait(psprecomp::Runtime &rt,UmdActivationServices &activation,
    std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool decode_start=false,
    bool decode_registration=false,bool decode_idle=false,bool data_start=false,bool data_pools=false,bool data_idle=false,bool bgm_start=false,bool bgm_process=false,bool bgm_idle=false,bool bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native UMD drive wait checkpoint mismatch"); };
    auto &threads=activation.threads; auto &callbacks=activation.callbacks;
    UmdDriveWaitServices wait{activation}; wait.bind(rt);
    auto expected=rt.cpu(); expected.pc=expected.gpr[31]; expected.gpr[2]=0;
    rt.run(rt.cpu().pc,10000);
    check(rt.stop_reason()=="Thread wait switch pending" && ThreadServices::same_context(expected,rt.cpu()) &&
          threads.pending_handoff && threads.pending_handoff->from==0x103 && threads.pending_handoff->to==0x104 &&
          threads.pending_handoff->wait==ThreadServices::WaitKind::umd && threads.pending_handoff->resource==0x20 &&
          threads.pending_handoff->deadline==0 && wait.blocked==1 && !threads.threads.at(0x103).waiting_umd);
    check(history.size()==7);
    const auto event=*threads.pending_handoff;
    auto paused_after=paused; auto stacks_after=stacks;
    paused_after[0x103]=rt.cpu();
    const auto &disc=threads.threads.at(0x103); auto &bytes=stacks_after[0x103]; bytes.resize(disc.stack_size);
    rt.memory().copy_out(disc.stack_base,bytes);
    const auto decode=threads.threads.at(0x104).context;
    check(decode.pc==0x08932ba4 && rt.has_function(decode.pc)==decode_start && threads.complete_handoff(rt));
    history.push_back(event);
    if (!decode_start) rt.run(rt.cpu().pc,10000);
    std::cout << "UMD DRIVE WAIT STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " uid=" << psprecomp::runtime_thread_uid() << '\n';
    check(rt.stop_reason()==(decode_start?"Thread wait switch pending":"No recompiled function registered at 0x08932BA4") &&
          ThreadServices::same_context(decode,rt.cpu()) && threads.current_id()==0x104 &&
          psprecomp::runtime_thread_uid()==0x104 && threads.completed_handoffs==8 &&
          threads.completed_wait_switches==6 && history.size()==8 && history.back().from==0x103 &&
          history.back().to==0x104 && history.back().wait==ThreadServices::WaitKind::umd && !threads.pending_handoff &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101,0x105,0x107,0x108});
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x104) && t.ready==(id==0x101 || id==0x105 || id==0x107 || id==0x108) &&
              !t.sleeping && !t.waiting_semaphore && t.waiting_umd.has_value()==(id==0x103));
    }
    check(threads.threads.at(0x103).waiting_umd==0x20 && !threads.threads.at(0x103).delay_until &&
          ThreadServices::same_context(expected,threads.threads.at(0x103).context) &&
          expected.pc==0x08902260 && expected.gpr[29]==0x09fcb6a0 && threads.timer_serial==4 &&
          threads.virtual_us==0 && threads.expired_delays==0 && threads.expired_vblank_waits==0 &&
          threads.threads.at(0x100).delay_until==16684 && threads.threads.at(0x102).delay_until==16684 &&
          threads.threads.at(0x109).delay_until==16684 && threads.threads.at(0x106).delay_until==210 &&
          activation.activation_deadline==4000 && !activation.activated &&
          callbacks.objects.at(0x3003).notify_count==1 && callbacks.objects.at(0x3003).notify_argument==0x32 &&
          rt.memory().load32(0x08ac97b4)==0 && rt.memory().load32(0x08ac96c8)==0 &&
          paused_after.size()==5 && stacks_after.size()==5);
    for (const auto &[id,saved]:paused_after) {
        const auto &t=threads.threads.at(id); const auto &before=stacks_after.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,saved) && actual==before);
    }
    check_startup_objects(rt,manager,size,101,57872);
    std::cout << (decode_start?"Actual Disc wait and eighth switch to translated Decode entry validated before execution\n":
                              "Actual non-CB Disc wait, preserved UMD notification, eighth switch to untranslated Decode entry and five paused-stack/context checks passed\n");
    if (decode_start) check_decode_start(rt,activation,paused_after,stacks_after,manager,size,decode_registration,decode_idle,&history,data_start,data_pools,data_idle,bgm_start,bgm_process,bgm_idle,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
