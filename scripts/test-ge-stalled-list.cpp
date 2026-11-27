#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include <iostream>
using Service=ff4::GeStateListServices;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;Service service;ff4::GeCallbackServices callbacks;
    static constexpr unsigned list=0x08801000,options=0x08802000,stack=0x08803000;
    Fixture(){
        callbacks.bind(rt);rt.cpu().set_gpr(4,0x08804000);rt.invoke_import("sceGe_user",0xa4fc06a4,rt.cpu());
        check(callbacks.state->slots[0].has_value(),"actual synthetic callback registration");
        service.bind(rt);rt.memory().store32(list,0x0f000000);rt.memory().store32(list+4,0x0c000000);
        auto &cpu=rt.cpu();cpu.set_gpr(4,list);cpu.set_gpr(5,0);cpu.set_gpr(6,0xffffffff);cpu.set_gpr(7,0);
        rt.invoke_import_cached(109,"sceGe_user",0xab49e76a,cpu);
        unsigned result=9;std::string error;
        check(Service::completed_draw_sync(*service.state,0,{Service::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error),"retire actual processed predecessor");
        // The primed import slot must observe the new handler at the same NID.
        Service::bind_stalled_enqueue(rt,service.state,callbacks.state);
        rt.memory().store32(list,0xea123456); // Would be unsupported if fetched.
        rt.memory().store32(options,16);rt.memory().store32(options+4,0);rt.memory().store32(options+8,32);rt.memory().store32(options+12,stack);
        cpu.set_fpr_bits(7,0x7fc12345);rt.memory().store32(0x04000000,0x12345678);
    }
    void call(bool refused=false,unsigned start=list|0x40000000,unsigned stall=list,unsigned callback=0,unsigned args=options){
        auto &cpu=rt.cpu();cpu.set_gpr(4,start);cpu.set_gpr(5,stall);cpu.set_gpr(6,callback);cpu.set_gpr(7,args);
        auto expected=cpu;if(!refused)expected.set_gpr(2,service.state->next_id);
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto registers=service.state->registers;const auto lists=service.state->lists;
        const auto slots=callbacks.state->slots;const auto id=service.state->next_id,count=service.state->submissions;
        rt.invoke_import_cached(109,"sceGe_user",0xab49e76a,cpu);
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(cpu,expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && service.state->registers==registers && callbacks.state->slots==slots,"stalled enqueue exact CPU/RAM/VRAM/registers/callbacks");
        if(refused)check(service.state->lists==lists && service.state->next_id==id && service.state->submissions==count,"stalled enqueue refusal atomic");
    }
};
int main(){try{
    Fixture f;f.call();const auto &queued=f.service.state->lists.at(0x35000001);
    check(queued.start==Fixture::list && queued.next_pc==Fixture::list && queued.words==0 && !queued.finish && !queued.completed && !queued.retired &&
        queued.stalled==Service::StalledSubmission{Fixture::list,0,Fixture::options,32,Fixture::stack},"canonical stalled record and retained options");
    unsigned result=0xdeadbeef;std::string error;
    check(!Service::completed_draw_sync(*f.service.state,0,{Service::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error) && result==0xdeadbeef,"stalled list prevents draw completion");
    check(!Service::completed_sync_result(*f.service.state,0x35000001,1,{Service::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error),"stalled list cannot report completed");
    f.call(true); // Duplicate still active.
    for(unsigned test=0;test<9;++test){Fixture bad;
        if(test==0)bad.rt.memory().store32(Fixture::options,12);
        if(test==1)bad.rt.memory().store32(Fixture::options+4,0x08804000);
        if(test==2)bad.rt.memory().store32(Fixture::options+8,33);
        if(test==3)bad.rt.memory().store32(Fixture::options+12,0x09fffffc);
        if(test==4)bad.service.state->next_id=0x35000010;
        bad.call(true,Fixture::list|0x40000000,test==5?Fixture::list+4:Fixture::list,test==6?1:0,test==7?0:test==8?Fixture::options+1:Fixture::options);
    }
    std::cout<<"Initially stalled GE lists: actual predecessor/retirement, cached handler replacement, alias normalization, zero command fetch/completion, retained callback/options/stack, blocked sync, atomic refusals and full CPU/RAM/VRAM passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
