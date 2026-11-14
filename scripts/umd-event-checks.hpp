#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "umd-prohibit-checks.hpp"
namespace ff4 {
inline void check_umd_event(psprecomp::Runtime &rt,UmdActivationServices &activation,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[&rt](bool b){if(!b)throw std::runtime_error("Native UMD activation event mismatch: "+rt.stop_reason());};
    auto &threads=activation.threads;
    check(threads.virtual_us==3990 && threads.pending_idle_delay && activation.activation_deadline==4000);
    auto saved=paused;auto bytes=stacks;saved.erase(0x103);bytes.erase(0x103);
    saved[0x106]=rt.cpu();const auto &sound=threads.threads.at(0x106);bytes[0x106].resize(sound.stack_size);
    rt.memory().copy_out(sound.stack_base,bytes[0x106]);
    const auto disc=threads.threads.at(0x103).context;
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for(const auto &block:inspect_manager(rt,manager,size).blocks)if(block.used){auto &data=payloads[block.header+16];data.resize(block.size);rt.memory().copy_out(block.header+16,data);}
    const auto event=activation.complete_idle_event(rt);
    check(event && event->from==0x106 && event->to==0x103 && event->deadline==4200 &&
          threads.virtual_us==4000 && activation.activated && !activation.activation_deadline && activation.completions==1 &&
          threads.current_id()==0x103 && psprecomp::runtime_thread_uid()==0x103 &&
          ThreadServices::same_context(rt.cpu(),disc) && !threads.threads.at(0x103).waiting_umd &&
          threads.threads.at(0x106).delay_until==4200 && threads.threads.at(0x106).timer_order==23 &&
          threads.delays==20 && threads.expired_delays==19 && threads.expired_vblank_waits==0 && threads.timer_serial==23 &&
          threads.completed_handoffs==14 && threads.completed_wait_switches==12 && threads.idle_resumes==20 &&
          !threads.pending_idle_delay && !threads.pending_handoff && threads.ready_queue.empty() &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32);
    rt.run(rt.cpu().pc,10000);
    std::cout << "UMD EVENT STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << " time=" << std::dec << threads.virtual_us << '\n';
    check(rt.stop_reason()=="Missing HLE import sceUmdUser::0x87533940" && rt.cpu().pc==0x08a2f508 &&
          rt.cpu().gpr[31]==0x08902268 && rt.cpu().gpr[29]==0x09fcb6a0 && threads.virtual_us==4000 &&
          threads.current_id()==0x103 && ThreadServices::same_context(threads.threads.at(0x103).context,disc));
    auto expected=disc;expected.pc=0x08a2f508;expected.gpr[31]=0x08902268;
    check(ThreadServices::same_context(rt.cpu(),expected));
    std::vector<std::uint8_t> disc_stack(stacks.at(0x103).size());
    rt.memory().copy_out(threads.threads.at(0x103).stack_base,disc_stack);check(disc_stack==stacks.at(0x103));
    for(const auto &[id,context]:saved){const auto &t=threads.threads.at(id);std::vector<std::uint8_t> actual(bytes.at(id).size());rt.memory().copy_out(t.stack_base,actual);check(actual==bytes.at(id)&&ThreadServices::same_context(t.context,context));}
    for(const auto &[pointer,data]:payloads){std::vector<std::uint8_t> actual(data.size());rt.memory().copy_out(pointer,actual);check(actual==data);}
    check_startup_objects(rt,manager,size,125,102560);
    for(const auto &[id,t]:threads.threads) {
        const bool vblank=id==0x100 || id==0x102 || id==0x109;
        check(t.running==(id==0x103) && !t.ready && !t.waiting_umd && !t.waiting_semaphore &&
              t.sleeping==(id==0x101 || id==0x104 || id==0x105 || id==0x107 || id==0x108) &&
              t.vblank_wait==vblank && t.delay_until.has_value()==(vblank || id==0x106));
        if(vblank)check(t.delay_until==16684 && t.timer_order==(id==0x102?2u:(id==0x100?3u:4u)));
    }
    check(saved.size()==9 && activation.callbacks.objects.at(0x3003).notify_count==1 &&
          activation.callbacks.objects.at(0x3003).notify_argument==0x32 && !activation.activation_deadline &&
          activation.activated && threads.threads.at(0x106).delay_until==4200 && threads.timer_serial==23 &&
          threads.expired_delays==19 && threads.expired_vblank_waits==0 &&
          rt.memory().load32(0x08ac97b4)==0 && rt.memory().load32(0x08ac97b8)==0 &&
          rt.has_function(activation.callbacks.objects.at(0x3003).entry)==umd_delivery);
    std::cout << "Actual backed UMD activation at 4000, non-CB Disc wake, fourteenth switch, real continuation and nine preserved contexts passed; replacement-prohibit import remains missing\n";
    if (prohibit) check_umd_prohibit(rt,activation,saved,bytes,manager,size,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
