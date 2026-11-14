#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "umd-event-checks.hpp"
#include <source_location>
namespace ff4 {
inline void check_idle_delay(psprecomp::Runtime &rt,UmdActivationServices &activation,
    const std::vector<ThreadServices::Handoff> &history,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b,std::source_location where=std::source_location::current()) {
        if (!b) throw std::runtime_error("Native idle delay mismatch at line "+std::to_string(where.line()));
    };
    auto &threads=activation.threads;
    check(rt.stop_reason()=="Unsupported timed wait callback/short-delay/idle state" && rt.cpu().pc==0x08a2f7f8 &&
          threads.current_id()==0x106 && threads.virtual_us==210 && history.size()==13 && !threads.pending_idle_delay);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:inspect_manager(rt,manager,size).blocks) if (block.used) {
        auto &data=payloads[block.header+16]; data.resize(block.size); rt.memory().copy_out(block.header+16,data);
    }
    const auto &sound=threads.threads.at(0x106);
    std::vector<std::uint8_t> stack(sound.stack_size); rt.memory().copy_out(sound.stack_base,stack);
    threads.allow_idle_delay=true;
    rt.run(rt.cpu().pc,10000); // Retry only the previously refused import.
    const auto continuation=rt.cpu();
    unsigned resumes=0;
    for (unsigned attempt=0;attempt<20;++attempt) {
        check(rt.stop_reason()=="Idle delay pending" && threads.pending_idle_delay && threads.pending_idle_delay->from==0x106 &&
              threads.pending_idle_delay->deadline==threads.virtual_us+210 &&
              threads.pending_idle_delay->order==threads.timer_serial+1 && rt.cpu().pc==0x0892d978 && rt.cpu().gpr[2]==0 &&
              ThreadServices::same_context(rt.cpu(),continuation) && !threads.pending_idle_sleep && !threads.pending_handoff &&
              threads.allow_idle_delay && threads.allow_wait_switches && threads.can_handoff && threads.can_handoff() &&
              threads.has_pending_callbacks && !threads.has_pending_callbacks(0x106) && threads.current_id()==0x106 &&
              threads.ready_queue.empty() && !threads.ready_id);
        const auto before=threads.virtual_us;
        const auto event=threads.resume_idle_at_next_timer(rt,activation.activation_deadline);
        if (!event) {
            check(resumes==18 && before==3990 && threads.virtual_us==3990 &&
                  activation.activation_deadline==4000 && threads.pending_idle_delay->deadline==4200);
            break;
        }
        ++resumes;
        check(event->from==0x106 && event->to==0x106 && event->wait==ThreadServices::WaitKind::delay &&
              event->deadline==before+210 && threads.virtual_us==before+210 &&
              threads.current_id()==0x106 && !threads.threads.at(0x106).delay_until && !threads.pending_idle_delay &&
              ThreadServices::same_context(rt.cpu(),continuation) && threads.completed_handoffs==13 && threads.completed_wait_switches==11);
        rt.run(rt.cpu().pc,10000); // Actual game return, polling and next delay.
    }
    check(resumes==18 && threads.virtual_us==3990 && threads.pending_idle_delay && threads.pending_idle_delay->deadline==4200 &&
          threads.delays==19 && threads.expired_delays==19 && threads.idle_resumes==19 && threads.timer_serial==22 &&
          threads.expired_vblank_waits==0 && threads.completed_handoffs==13 && history.size()==13 && threads.completed_wait_switches==11 &&
          threads.current_id()==0x106 && !sound.delay_until && !sound.sleeping && threads.ready_queue.empty() && !threads.ready_id &&
          ThreadServices::same_context(sound.context,continuation));
    std::vector<std::uint8_t> actual(stack.size()); rt.memory().copy_out(sound.stack_base,actual); check(actual==stack);
    for (const auto &[id,context]:paused) {
        const auto &t=threads.threads.at(id); actual.resize(stacks.at(id).size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,context) && actual==stacks.at(id) && !t.running && !t.ready);
        const bool vblank=id==0x100 || id==0x102 || id==0x109;
        check(t.vblank_wait==vblank && t.delay_until.has_value()==vblank &&
              t.sleeping==(id==0x101 || id==0x104 || id==0x105 || id==0x107 || id==0x108));
        if (vblank) check(t.delay_until==16684 && t.timer_order==(id==0x102?2u:(id==0x100?3u:4u)));
        if (id==0x103) check(t.waiting_umd==0x20);
    }
    for (const auto &[pointer,data]:payloads) {
        actual.resize(data.size()); rt.memory().copy_out(pointer,actual); check(actual==data);
    }
    check(paused.size()==9 && !activation.activated && activation.activation_deadline==4000 &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32 &&
          rt.memory().load32(rt.memory().load32(0x08aca178)+8)==2);
    check_startup_objects(rt,manager,size,125,102560);
    std::cout << "Actual 18 SoundMain timed self-resumes, unchanged CPU/stack/heap and nine blocked contexts passed; time=3990, next delay=4200, unhandled UMD event=4000\n";
    if (umd_event) check_umd_event(rt,activation,paused,stacks,manager,size,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
}
}
