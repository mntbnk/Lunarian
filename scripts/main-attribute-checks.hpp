#pragma once
#include "thread-attribute-services.hpp"
#include "callback-services.hpp"
#include "disc-start-checks.hpp"
#include "umd-callback-services.hpp"
#include "manager-checks.hpp"
#include <iostream>
namespace ff4 {
inline void advance_main_attribute_checkpoint(psprecomp::Runtime &rt,ThreadServices &threads,
    const ThreadAttributeServices &attributes,const CallbackServices &callbacks,
    std::vector<ThreadServices::Handoff> &history,
    std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,
    const psprecomp::AllegrexContext &main_initial,std::uint32_t manager,std::uint32_t size,bool disc_start=false,bool umd_registration=false,
    UmdCallbackServices *umd_state=nullptr,bool umd_delivery=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Main attribute/readiness checkpoint mismatch"); };
    check(attributes.requests.size()==1);
    const auto &request=attributes.requests.front();
    check(request.owner==0x109 && request.clear==0 && request.set==0x4000 &&
          request.before==0x4000 && request.after==0x4000);
    auto expected=main_initial; expected.gpr[29]-=32; expected.gpr[31]=0x0893294c;
    expected.gpr[4]=0; expected.gpr[5]=0x4000; expected.gpr[2]=0; expected.pc=0x0893294c;
    expected.fcr31=0; // real cfc1/ins/ctc1 clears bits 7..11 of initial 0xE00
    check(rt.stop_reason()=="Thread wait switch pending" && threads.pending_handoff &&
          ThreadServices::same_context(expected,rt.cpu()) && threads.current_id()==0x109 &&
          rt.memory().load32(0x08ac96c8)==0 && rt.has_function(0x088facd4));
    const auto event=*threads.pending_handoff;
    check(event.from==0x109 && event.to==0x103 && event.wait==ThreadServices::WaitKind::vblank &&
          event.deadline==16684 && threads.virtual_us==0 && threads.vblank_waits==3 && threads.timer_serial==3);
    check(ThreadServices::same_context(threads.threads.at(0x109).context,expected));
    for (unsigned i=0;i<4;++i) check(rt.memory().load32(expected.gpr[29]+4*i)==main_initial.gpr[16+i]);
    check(rt.memory().load32(expected.gpr[29]+16)==main_initial.gpr[31]);
    paused[event.from]=rt.cpu();
    const auto &main=threads.threads.at(event.from); auto &bytes=stacks[event.from]; bytes.resize(main.stack_size);
    rt.memory().copy_out(main.stack_base,bytes);
    const auto disc_initial=threads.threads.at(0x103).context;
    check(rt.has_function(disc_initial.pc)==disc_start && disc_initial.pc==0x08932bf4 && threads.complete_handoff(rt));
    history.push_back(event);
    rt.run(rt.cpu().pc,10000);
    if (disc_start) check_disc_start(rt,callbacks,disc_initial,umd_delivery);
    else check(rt.stop_reason()=="No recompiled function registered at 0x08932BF4" && ThreadServices::same_context(rt.cpu(),disc_initial));
    check(threads.current_id()==0x103 &&
          psprecomp::runtime_thread_uid()==0x103 && history.size()==7 &&
          threads.completed_handoffs==7 && threads.completed_wait_switches==5 && !threads.pending_handoff &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101,0x104,0x105,0x107,0x108});
    for (const auto &[id,t]:threads.threads) {
        check(t.running==(id==0x103) && t.ready==(id==0x101 || id==0x104 || id==0x105 || id==0x107 || id==0x108) &&
              !t.sleeping && !t.waiting_semaphore && t.vblank_wait==(id==0x100 || id==0x102 || id==0x109));
    }
    check(threads.virtual_us==0 && threads.timer_serial==4 && threads.vblank_waits==3 &&
          threads.expired_vblank_waits==0 && threads.delays==1 && threads.expired_delays==0 &&
          threads.threads.at(0x100).delay_until==16684 && threads.threads.at(0x100).timer_order==3 &&
          threads.threads.at(0x102).delay_until==16684 && threads.threads.at(0x102).timer_order==2 &&
          threads.threads.at(0x109).delay_until==16684 && threads.threads.at(0x109).timer_order==4 &&
          threads.threads.at(0x106).delay_until==210 && threads.threads.at(0x106).timer_order==1);
    check(paused.size()==4 && stacks.size()==4);
    for (const auto &[id,saved]:paused) {
        check(id==0x100 || id==0x102 || id==0x106 || id==0x109);
        const auto &t=threads.threads.at(id); const auto &before=stacks.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,saved) && actual==before);
    }
    check(!callbacks.pending_for(0x100) && callbacks.objects.size()==(disc_start?4u:3u) &&
          rt.memory().load32(0x08ac9730)==1 && rt.memory().load32(0x08ac967c)==0x10e4 &&
          threads.threads.at(0x109).attributes==0x4000);
    check_startup_objects(rt,manager,size,101,57872);
    std::cout << "Actual Main VFPU-attribute request, FCR31 update, zero readiness flag and blocking vblank path checks passed\n";
    std::cout << (disc_start?"Seventh switch to real Disc startup, four preserved paused stacks/contexts and zero timer expiry checks passed\n":
                            "Seventh switch to untranslated Disc entry, four preserved paused stacks/contexts and zero timer expiry checks passed\n");
    std::cout << "MAIN ATTRIBUTE FINAL STOP: " << rt.stop_reason() << " uid=" << std::hex << psprecomp::runtime_thread_uid() << '\n';
    if (umd_registration) {
        const auto ready_before=threads.ready_queue;
        check(umd_state!=nullptr);
        auto expected=rt.cpu(); auto &umd=*umd_state; umd.bind(rt);
        rt.run(rt.cpu().pc,10000);
        std::cout << "UMD REGISTRATION STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
                  << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << '\n';
        expected.pc=0x08a2f500; expected.gpr[31]=0x08902238; expected.gpr[2]=0;
        check(rt.stop_reason()=="Missing HLE import sceUmdUser::sceUmdCheckMedium" &&
              ThreadServices::same_context(expected,rt.cpu()) && umd.drive_callback==0x3003 &&
              umd.registrations==std::vector<std::uint32_t>{0x3003} && !callbacks.pending_for(0x103) &&
              callbacks.objects.at(0x3003).owner==0x103 && rt.memory().load32(0x08ac97b0)==0x3003 &&
              threads.current_id()==0x103 && threads.virtual_us==0 && !threads.pending_handoff);
        check(threads.ready_queue==ready_before && threads.completed_handoffs==7 &&
              threads.completed_wait_switches==5 && threads.timer_serial==4 &&
              threads.expired_delays==0 && threads.expired_vblank_waits==0 && rt.memory().load32(0x08ac96c8)==0);
        for (const auto &[id,saved]:paused) {
            const auto &t=threads.threads.at(id); const auto &before=stacks.at(id);
            std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
            check(ThreadServices::same_context(t.context,saved) && actual==before);
        }
        std::cout << "Actual UMD callback registration and precise unsupported medium query checks passed; no presence/readability claimed\n";
    }
}
}
