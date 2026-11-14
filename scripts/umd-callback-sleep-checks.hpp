#pragma once
#include "callback-sleep-continuation.hpp"
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "dev-resume-checks.hpp"
#include <source_location>
namespace ff4 {
inline void check_umd_callback_sleep(psprecomp::Runtime &rt,UmdActivationServices &activation,
                                     std::uint32_t manager,std::uint32_t size,bool dev_resume=false) {
    auto check=[&](bool b,std::source_location where=std::source_location::current()) {
        if(!b)throw std::runtime_error("Native UMD callback sleep mismatch at line "+std::to_string(where.line())+": "+rt.stop_reason());
    };
    auto &threads=activation.threads;auto &callbacks=activation.callbacks;auto &mem=rt.memory();
    const auto original=rt.cpu();const auto sound=threads.threads.at(0x106).context;
    const auto handoffs=threads.completed_handoffs,waits=threads.completed_wait_switches;
    const auto idle=threads.idle_resumes,expired=threads.expired_delays,delays=threads.delays;
    check(threads.current_id()==0x103 && original.pc==0x08a2f820 && original.gpr[29]==0x09fcb680 &&
          threads.virtual_us==4000 && callbacks.objects.at(0x3003).entry==0x08902140 &&
          callbacks.objects.at(0x3003).owner==0x103 && callbacks.objects.at(0x3003).notify_count==1 &&
          callbacks.objects.at(0x3003).notify_argument==0x32 && callbacks.objects.at(0x3003).common_argument==0 &&
          rt.has_function(0x08902140) && rt.has_function(CallbackDispatch::return_pc));
    std::map<std::uint32_t,std::vector<std::uint8_t>> stacks,payloads;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads){contexts[id]=t.context;auto &bytes=stacks[id];bytes.resize(t.stack_size);mem.copy_out(t.stack_base,bytes);}
    for(const auto &b:inspect_manager(rt,manager,size).blocks)if(b.used){auto &bytes=payloads[b.header+16];bytes.resize(b.size);mem.copy_out(b.header+16,bytes);}
    CallbackSleepContinuation continuation;CallbackDispatch dispatch;
    check(continuation.arm(rt,threads,callbacks,0x08a2f820) &&
          dispatch.begin(rt,callbacks,threads,0x3003,"SleepThreadCB callback delivery unimplemented"));
    check(dispatch.active && dispatch.active->owner==0x103 && dispatch.active->count==1 &&
          dispatch.active->argument==0x32 && dispatch.active->common==0 && dispatch.active->sp==original.gpr[29]-128);
    rt.run(rt.cpu().pc,10000);
    check(rt.stop_reason()=="Callback probe body returned" && rt.cpu().gpr[2]==0 &&
          mem.load32(0x08ac97b4)==0x32 && mem.load8(0x08ac97b8)==1 && mem.load8(0x08ac97b9)==1 &&
          dispatch.finish(rt,threads) && !dispatch.active && dispatch.completed==1 &&
          ThreadServices::same_context(rt.cpu(),original));
    check(callbacks.objects.size()==4 && callbacks.objects.at(0x3003).notify_count==0 &&
          callbacks.objects.at(0x3003).notify_argument==0 && !callbacks.pending_for(0x103) &&
          callbacks.owned.at(0x103)==std::vector<std::uint32_t>{0x3003} && threads.virtual_us==4000);
    for(const auto &[id,t]:threads.threads){std::vector<std::uint8_t> bytes(t.stack_size);mem.copy_out(t.stack_base,bytes);
        check(bytes==stacks.at(id) && ThreadServices::same_context(t.context,contexts.at(id)));}
    check(continuation.resume(rt,threads,callbacks) && !continuation.saved && continuation.resumed==1 &&
          threads.pending_idle_sleep==0x103 && threads.current_id()==0x103 && !threads.threads.at(0x103).sleeping &&
          threads.completed_handoffs==handoffs && threads.completed_wait_switches==waits && threads.timer_serial==23);
    auto disc=original;disc.set_gpr(2,0);disc.pc=disc.gpr[31];
    check(ThreadServices::same_context(rt.cpu(),disc) && !continuation.resume(rt,threads,callbacks));
    const auto event=threads.resume_idle_at_next_timer(rt);
    check(event && event->from==0x103 && event->to==0x106 && event->wait==ThreadServices::WaitKind::sleep &&
          threads.virtual_us==4200 && threads.current_id()==0x106 && ThreadServices::same_context(rt.cpu(),sound) &&
          threads.threads.at(0x103).sleeping && !threads.threads.at(0x103).running &&
          ThreadServices::same_context(threads.threads.at(0x103).context,disc) &&
          !threads.pending_idle_sleep && !threads.pending_handoff && threads.idle_resumes==idle+1 &&
          threads.expired_delays==expired+1 && threads.completed_handoffs==handoffs+1 &&
          threads.completed_wait_switches==waits+1 && threads.timer_serial==23);
    rt.run(rt.cpu().pc,10000); // Real SoundMain polling and its next timed wait.
    check(rt.stop_reason()=="Idle delay pending" && threads.pending_idle_delay &&
          threads.pending_idle_delay->from==0x106 && threads.pending_idle_delay->deadline==4410 &&
          threads.pending_idle_delay->order==24 && threads.virtual_us==4200 &&
          rt.cpu().pc==0x0892d978 && ThreadServices::same_context(rt.cpu(),sound) &&
          !threads.threads.at(0x106).delay_until && threads.delays==delays && threads.timer_serial==23 &&
          threads.ready_queue.empty() && !threads.ready_id);
    for(const auto &[id,t]:threads.threads){std::vector<std::uint8_t> bytes(t.stack_size);mem.copy_out(t.stack_base,bytes);
        check(bytes==stacks.at(id));
        if(id!=0x103 && id!=0x106)check(ThreadServices::same_context(t.context,contexts.at(id)) && !t.running && !t.ready);
        const bool vblank=id==0x100 || id==0x102 || id==0x109;
        check(t.vblank_wait==vblank && t.delay_until.has_value()==vblank &&
              t.sleeping==(id==0x101 || id==0x103 || id==0x104 || id==0x105 || id==0x107 || id==0x108));
        if(vblank)check(t.delay_until==16684 && t.timer_order==(id==0x102?2u:(id==0x100?3u:4u)));
    }
    for(const auto &[pointer,bytes]:payloads){std::vector<std::uint8_t> actual(bytes.size());mem.copy_out(pointer,actual);check(actual==bytes);}
    check(mem.load32(0x08ac97b4)==0x32 && mem.load8(0x08ac97b8)==1 && mem.load8(0x08ac97b9)==1 &&
          callbacks.objects.at(0x3003).notify_count==0 && !activation.activation_deadline && activation.activated &&
          threads.completed_handoffs==15 && threads.completed_wait_switches==13 && threads.expired_delays==20 &&
          threads.expired_vblank_waits==0 && threads.threads.at(0x102).wakeup_count==2);
    check_startup_objects(rt,manager,size,131,496368);
    std::cout << "Actual UMD callback effects, full CPU/stack restoration, continued Disc sleep, fifteenth switch and real SoundMain polling to 4410 checks passed\n";
    unsigned polls=0;
    for(unsigned attempt=0;attempt<60;++attempt) {
        const auto event=threads.resume_idle_at_next_timer(rt);
        check(event && event->from==0x106 && event->wait==ThreadServices::WaitKind::delay);
        if(event->to!=0x106) {
            check(attempt==59 && polls==59 && event->to==0x102 && event->deadline==16800 &&
                  threads.virtual_us==16684 && ThreadServices::same_context(rt.cpu(),contexts.at(0x102)));
            break;
        }
        check(attempt<59 && threads.virtual_us==4410+210*attempt && ThreadServices::same_context(rt.cpu(),sound));
        rt.run(rt.cpu().pc,10000);++polls;
        check(rt.stop_reason()=="Idle delay pending" && threads.pending_idle_delay &&
              threads.pending_idle_delay->from==0x106 && threads.pending_idle_delay->deadline==threads.virtual_us+210 &&
              threads.pending_idle_delay->order==threads.timer_serial+1 && ThreadServices::same_context(rt.cpu(),sound));
    }
    check(polls==59 && threads.current_id()==0x102 && threads.virtual_us==16684 &&
          rt.cpu().pc==0x08932cfc && threads.ready_queue==std::deque<std::uint32_t>{0x100,0x109} &&
          threads.ready_id==0x100 && threads.completed_handoffs==16 && threads.completed_wait_switches==14 &&
          threads.expired_delays==79 && threads.expired_vblank_waits==3 && threads.timer_serial==83 &&
          threads.delays==delays+60 && threads.idle_resumes==idle+61 &&
          threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x106).timer_order==83 &&
          !threads.pending_idle_sleep && !threads.pending_idle_delay && !threads.pending_handoff);
    for(const auto &[id,t]:threads.threads) {
        std::vector<std::uint8_t> bytes(t.stack_size);mem.copy_out(t.stack_base,bytes);check(bytes==stacks.at(id));
        check(ThreadServices::same_context(t.context,id==0x103?disc:contexts.at(id)) &&
              t.running==(id==0x102) && t.ready==(id==0x100 || id==0x109) && !t.vblank_wait &&
              t.delay_until.has_value()==(id==0x106) &&
              t.sleeping==(id==0x101 || id==0x103 || id==0x104 || id==0x105 || id==0x107 || id==0x108));
    }
    for(const auto &[pointer,bytes]:payloads){std::vector<std::uint8_t> actual(bytes.size());mem.copy_out(pointer,actual);check(actual==bytes);}
    check(mem.load32(0x08ac97b4)==0x32 && mem.load8(0x08ac97b8)==1 && mem.load8(0x08ac97b9)==1 &&
          callbacks.objects.at(0x3003).notify_count==0 && threads.threads.at(0x102).wakeup_count==2);
    check_startup_objects(rt,manager,size,131,496368);
    rt.stop("First vblank selected; DevModule continuation not executed");
    std::cout << "Actual 59 further SoundMain polls, three vblank expiries at 16684, sixteenth switch to saved DevModule and unchanged stacks/heap checks passed\n";
    if(dev_resume)check_dev_resume(rt,threads,callbacks,manager,size);
}
}
