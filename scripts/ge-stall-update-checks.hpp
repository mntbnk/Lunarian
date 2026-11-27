#pragma once
#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include <set>
#include <iostream>
namespace ff4 {
inline void check_native_ge_stall_update(psprecomp::Runtime &rt,ThreadServices &threads,
    std::shared_ptr<GeStateListServices::State> ge,std::shared_ptr<GeCallbackServices::State> callbacks){
    using Service=GeStateListServices;
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GE stall update mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();
    check(rt.stop_reason()=="Missing HLE import sceGe_user::0xE0D68148" && before.pc==0x08a2f690 && before.gpr[31]==0x08a10070 &&
        before.gpr[4]==0x35000001 && before.gpr[5]==0x48afe40c && threads.current_id()==0x109 && threads.virtual_us==33367 &&
        threads.can_handoff && threads.can_handoff() && !threads.pending_handoff && !threads.pending_idle_delay,"actual normal-thread update boundary");
    check(ge && callbacks && callbacks->slots[0] && !ge->pending_finish && !ge->stall_updates && !ge->refused,"actual retained state/descriptor");
    const auto descriptor=*callbacks->slots[0];const auto slots=callbacks->slots;
    check(descriptor.finish==0x08a0fee8 && descriptor.finish_argument==0x08af6150,"actual untranslated finish callback retained");
    auto registers=ge->registers;auto lists=ge->lists;
    auto &list=lists.at(0x35000001);
    check(list.start==0x08afe340 && list.next_pc==list.start && !list.words && list.stalled && list.stalled->stall==list.start,
        "actual first release of queued stalled list");
    const std::set<unsigned> plain{0xe2,0xe3,0xe4,0xe5,0x36,0x53,0x5b,0x48,0x49,0xd2,0x9d,0x9c,0x9f,0x9e,0x20,0x4c,0x4d,
        0xd4,0xd5,0x15,0x16,0x42,0x43,0x45,0x46,0x44,0x47,0xd6,0xd7,0x21,0x1c,0xdf,0xe0,0xe1,0xde,0x23,0x50,0xc8,0xd0,0xc6,0x9b,0x1d};
    // Independent raw-register prediction of the already checked native packet;
    // no production parser is used to construct this expected register image.
    for(unsigned i=0;i<51;++i){const auto word=rt.memory().load32(list.start+4*i),command=word>>24;
        check(i<49?plain.contains(command):(word==(i==49?0x0f000000u:0x0c000000u)),"checked state-only packet and terminal pair");
        registers.commands[command]=word;
    }
    list.words=51;list.next_pc=0x08afe40c;list.finish=true;list.completed=false;list.stalled->stall=0x08afe40c;
    Service::bind_state_only_stall_update(rt,ge,callbacks,[&threads]{return Service::SyncContext{
        Service::SyncTiming::DiagnosticSynchronousNoCharge,threads.can_handoff && threads.can_handoff(),false};});
    rt.run(before.pc,1);auto expected=before;expected.set_gpr(2,0);expected.pc=expected.gpr[31];
    check(rt.stop_reason()=="GE finish interrupt pending" && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram &&
        rt.memory().vram_bytes()==vram && ge->registers==registers && ge->lists==lists && callbacks->slots==slots && ge->stall_updates==1 &&
        ge->submissions==2 && ge->next_id==0x35000002 && !ge->refused,"real state-only processing, exact result/CPU/RAM/VRAM and preserved registry");
    check(ge->pending_finish==Service::State::FinishInterrupt{0x35000001,0,0x08afe404,0x08afe408,0,descriptor} &&
        threads.current_id()==0x109 && threads.virtual_us==33367 && threads.ready_queue==std::deque<unsigned>{0x100} &&
        threads.threads.at(0x106).waiting_semaphore==0x4000 && threads.threads.at(0x102).delay_until==41684,"actual pending finish notification and preserved scheduling");
    unsigned result=99;std::string error;
    check(!Service::completed_sync_result(*ge,0x35000001,1,{Service::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error) && result==99,
        "pending finish callback prevents completed-list result");
    std::cout<<"Real stall update processed51 original state/terminal words; exact GPU register image and CPU/RAM/VRAM passed; original finish callback08A0FEE8 pending, list incomplete and native caller not resumed\n";
}
}
