#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include <iostream>
using Service=ff4::GeStateListServices;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;Service service;ff4::GeCallbackServices callbacks;
    Service::SyncContext policy{Service::SyncTiming::DiagnosticSynchronousNoCharge,true,false};
    static constexpr unsigned start=0x08810000,options=0x08820000,stack=0x08821000,descriptor=0x08822000;
    Fixture(bool finish_handler=true){
        rt.memory().store32(descriptor+8,finish_handler?0x08830000:0);rt.memory().store32(descriptor+12,0x08823000);
        callbacks.bind(rt);rt.cpu().gpr[4]=descriptor;rt.invoke_import("sceGe_user",0xa4fc06a4,rt.cpu());
        check(callbacks.state->slots[0].has_value(),"real callback registration");
        rt.memory().store32(options,16);rt.memory().store32(options+8,32);rt.memory().store32(options+12,stack);
        Service::bind_stalled_enqueue(rt,service.state,callbacks.state);
        rt.cpu().gpr[4]=start;rt.cpu().gpr[5]=start;rt.cpu().gpr[6]=0;rt.cpu().gpr[7]=options;
        rt.invoke_import("sceGe_user",0xab49e76a,rt.cpu());check(service.state->lists.contains(0x35000000),"real stalled enqueue");
        rt.memory().store32(start,0x42000001);rt.memory().store32(start+4,0x0f000000);rt.memory().store32(start+8,0x0c000000);
        rt.memory().store32(0x04000000,0x12345678);rt.cpu().set_fpr_bits(3,0x7fc12345);
        rt.cpu().pc=0x08840000;rt.cpu().gpr[31]=0x08840004;rt.cpu().gpr[2]=0xfeed;
        rt.cpu().gpr[4]=0x35000000;rt.cpu().gpr[5]=start+12;
        Service::bind_state_only_stall_update(rt,service.state,callbacks.state,[this]{return policy;});
    }
    void call(bool refused=false,bool pending=true){
        auto expected=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();
        const auto registers=service.state->registers,old_registers=registers;const auto lists=service.state->lists;
        const auto slots=callbacks.state->slots;const auto old_pending=service.state->pending_finish;const auto old_refused=service.state->refused;
        if(!refused){expected.set_gpr(2,0);if(pending)expected.pc=expected.gpr[31];}
        rt.invoke_import("sceGe_user",0xe0d68148,rt.cpu());
        check(ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            callbacks.state->slots==slots,"stall update exact CPU/RAM/VRAM/callback registry");
        if(refused)check(rt.stopped() && service.state->registers==old_registers && service.state->lists==lists && service.state->pending_finish==old_pending &&
            !service.state->stall_updates && service.state->refused==old_refused+1,"stall update refusal atomic");
        else check(rt.stopped()==pending && service.state->stall_updates==1 && service.state->refused==old_refused,"real update and explicit interrupt boundary");
    }
};
int main(){try{
    Fixture f;f.rt.cpu().gpr[5]|=0x40000000;f.call();
    const auto &list=f.service.state->lists.at(0x35000000);
    check(f.rt.stop_reason()=="GE finish interrupt pending" && list.words==3 && list.finish && !list.completed && !list.retired &&
        list.next_pc==Fixture::start+12 && list.stalled->stall==Fixture::start+12 && f.service.state->registers.commands[0x42]==0x42000001 &&
        f.service.state->pending_finish==Service::State::FinishInterrupt{0x35000000,0,Fixture::start+4,Fixture::start+8,0,*f.callbacks.state->slots[0]},"actual processing and exact pending callback, no completion/delivery");
    unsigned result=99;std::string error;check(!Service::completed_sync_result(*f.service.state,0x35000000,1,f.policy,result,error) && result==99,"pending finish cannot report complete");
    {Fixture none(false);none.call(false,false);check(none.service.state->lists.at(0x35000000).completed && !none.service.state->pending_finish,"explicit null handler completion");}
    for(unsigned test=0;test<17;++test){Fixture bad;
        if(test==0)bad.policy.timing=Service::SyncTiming::Unknown;
        if(test==1)bad.policy.dispatch_enabled=false;
        if(test==2)bad.policy.in_interrupt=true;
        if(test==3)bad.rt.cpu().gpr[4]=0xdead;
        if(test==4)bad.rt.cpu().gpr[5]=0;
        if(test==5)bad.rt.cpu().gpr[5]=Fixture::start+1;
        if(test==6)bad.rt.cpu().gpr[5]=Fixture::start;
        if(test==7)bad.rt.cpu().gpr[5]=Fixture::start+4;
        if(test==8)bad.rt.cpu().gpr[5]=Fixture::start+16;
        if(test==9)bad.rt.memory().store32(Fixture::start,0x04000000);
        if(test==10)bad.rt.memory().store32(Fixture::start+4,0x0f000001);
        if(test==11)bad.rt.memory().store32(Fixture::start+8,0x0c000001);
        if(test==12)bad.callbacks.state->slots[0].reset();
        if(test==13)bad.rt.cpu().gpr[31]=0;
        if(test==14)bad.service.state->lists.at(0x35000000).retired=true;
        if(test==15){auto peer=bad.service.state->lists.at(0x35000000);peer.start+=0x100;bad.service.state->lists.emplace(0x35000001,peer);}
        if(test==16)bad.service.state->pending_finish=Service::State::FinishInterrupt{};
        bad.call(true);
    }
    std::cout<<"State-only stall update: real enqueue/process, exact aliases/terminal boundary, pending finish descriptor, no premature completion, null handler and 17 atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
