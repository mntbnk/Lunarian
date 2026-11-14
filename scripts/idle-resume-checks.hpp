#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "idle-delay-checks.hpp"
namespace ff4 {
inline void check_idle_resume(psprecomp::Runtime &rt,UmdActivationServices &activation,
    std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native idle resume checkpoint mismatch"); };
    auto &threads=activation.threads;
    check(rt.stop_reason()=="Unsupported wait scheduling state/idle/interrupts" && rt.cpu().pc==0x08a2f820 &&
          threads.current_id()==0x101 && history.size()==12 && !threads.pending_idle_sleep);
    threads.allow_idle_sleep=true;
    rt.run(rt.cpu().pc,10000);
    check(rt.stop_reason()=="Idle sleep pending" && threads.pending_idle_sleep==0x101 &&
          threads.current_id()==0x101 && !threads.threads.at(0x101).sleeping && threads.virtual_us==0 &&
          rt.cpu().pc==0x089327c8 && rt.cpu().gpr[2]==0);
    auto saved=paused; auto bytes=stacks; saved.erase(0x106); bytes.erase(0x106);
    saved[0x101]=rt.cpu(); const auto &bg=threads.threads.at(0x101); bytes[0x101].resize(bg.stack_size);
    rt.memory().copy_out(bg.stack_base,bytes[0x101]);
    const auto sound=threads.threads.at(0x106).context;
    check(rt.has_function(0x0892c46c)==sound_state2 && rt.has_function(0x0891d690)==sound_state2);
    check(sound.pc==0x0892d978 && threads.threads.at(0x106).delay_until==210 && activation.activation_deadline==4000);
    const auto event=threads.resume_idle_at_next_timer(rt,activation.activation_deadline);
    check(event && event->from==0x101 && event->to==0x106 && event->wait==ThreadServices::WaitKind::sleep);
    history.push_back(*event);
    check(ThreadServices::same_context(rt.cpu(),sound) && threads.current_id()==0x106 && threads.threads.at(0x101).sleeping &&
          !threads.threads.at(0x106).delay_until && threads.virtual_us==210 && threads.expired_delays==1 &&
          threads.expired_vblank_waits==0 && threads.completed_handoffs==13 && threads.completed_wait_switches==11 &&
          threads.idle_resumes==1 && threads.timer_serial==4 && threads.ready_queue.empty() && !threads.pending_idle_sleep &&
          !activation.activated && activation.callbacks.objects.at(0x3003).notify_count==1);
    for (const auto &[id,ctx]:saved) {
        const auto &t=threads.threads.at(id); std::vector<std::uint8_t> actual(bytes.at(id).size());
        rt.memory().copy_out(t.stack_base,actual); check(actual==bytes.at(id) && ThreadServices::same_context(t.context,ctx));
    }
    check_startup_objects(rt,manager,size,125,102560);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:inspect_manager(rt,manager,size).blocks) if (block.used) {
        auto &data=payloads[block.header+16]; data.resize(block.size); rt.memory().copy_out(block.header+16,data);
    }
    rt.run(rt.cpu().pc,10000);
    std::cout << "IDLE RESUME STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << " time=" << std::dec << threads.virtual_us << '\n';
    const auto object=rt.memory().load32(0x08aca178);
    check(rt.stop_reason()==(sound_state2?"Unsupported timed wait callback/short-delay/idle state":"No recompiled function registered at 0x0892C46C") &&
          rt.cpu().pc==(sound_state2?0x08a2f7f8u:0x0892c46cu) &&
          rt.cpu().gpr[31]==(sound_state2?0x0892d978u:0x0892d910u) && rt.cpu().gpr[29]==0x09fc3ea0 &&
          rt.cpu().gpr[4]==(sound_state2?100u:object) && rt.cpu().gpr[16]==object && rt.memory().load32(object+8)==2 &&
          threads.current_id()==0x106 && threads.virtual_us==210 && history.size()==13 &&
          threads.completed_handoffs==13 && threads.completed_wait_switches==11 && !threads.pending_handoff &&
          !threads.pending_idle_sleep && threads.ready_queue.empty() && !threads.ready_id &&
          ThreadServices::same_context(threads.threads.at(0x106).context,sound));
    if (sound_state2) {
        const auto device=rt.memory().load32(0x08ac9cd0),slots=rt.memory().load32(0x08ac9cd4);
        check(rt.cpu().gpr[2]==0 && threads.delays==1 && !threads.threads.at(0x106).delay_until && threads.allow_idle_sleep &&
              threads.allow_wait_switches && threads.valid_switch_call(rt,rt.cpu()) && !threads.best_ready() &&
              threads.has_pending_callbacks && !threads.has_pending_callbacks(0x106) && rt.memory().load32(device)==3);
        for (unsigned i=0;i<3;++i) {
            const auto index=rt.memory().load32(0x08a70084+4*i);
            check(index==i && rt.memory().load32(slots+8*index)==0xffffffff && rt.memory().load32(slots+8*index+4)==1);
        }
        check(rt.memory().load32(rt.cpu().gpr[29]+4)==0x08932e28);
        for (unsigned i=17;i<=23;++i) check(rt.cpu().gpr[i]==sound.gpr[i]);
        check(rt.cpu().gpr[28]==sound.gpr[28] && rt.cpu().gpr[30]==sound.gpr[30] &&
              rt.cpu().fcr31==sound.fcr31 && rt.cpu().vfpu_ctrl==sound.vfpu_ctrl);
        for (unsigned i=0;i<32;++i) check(rt.cpu().fpr_bits(i)==sound.fpr_bits(i));
        for (unsigned i=0;i<128;++i) check(std::bit_cast<std::uint32_t>(rt.cpu().vfpu[i])==std::bit_cast<std::uint32_t>(sound.vfpu[i]));
    }
    for (const auto &[id,ctx]:saved) {
        const auto &t=threads.threads.at(id); std::vector<std::uint8_t> actual(bytes.at(id).size());
        rt.memory().copy_out(t.stack_base,actual); check(actual==bytes.at(id) && ThreadServices::same_context(t.context,ctx));
        const bool vblank=id==0x100 || id==0x102 || id==0x109;
        check(!t.running && !t.ready && t.vblank_wait==vblank && t.delay_until.has_value()==vblank &&
              t.sleeping==(id==0x101 || id==0x104 || id==0x105 || id==0x107 || id==0x108));
        if (vblank) check(t.delay_until==16684 && t.timer_order==(id==0x102?2u:(id==0x100?3u:4u)));
        if (id==0x103) check(t.waiting_umd==0x20);
    }
    check(saved.size()==9 && activation.activation_deadline==4000 && !activation.activated &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32 &&
          threads.expired_delays==1 && threads.expired_vblank_waits==0 && threads.timer_serial==4);
    for (const auto &[pointer,data]:payloads) {
        std::vector<std::uint8_t> actual(data.size()); rt.memory().copy_out(pointer,actual); check(actual==data);
    }
    check_startup_objects(rt,manager,size,125,102560);
    std::cout << "Actual Background sleep, earliest 210us SoundMain timer, thirteenth switch, recompiled continuation and nine paused-stack/context checks passed\n";
    if (sound_state2) std::cout << "Actual three incomplete device polls, state-two return and refused last-runnable timed wait checks passed\n";
    if (idle_delay) check_idle_delay(rt,activation,history,saved,bytes,manager,size,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
