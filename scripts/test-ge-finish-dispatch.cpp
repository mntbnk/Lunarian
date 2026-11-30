#include "ge-finish-dispatch.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::InterruptServices irq;ff4::GeStateListServices ge;ff4::GeCallbackServices callbacks;ff4::GeFinishDispatch dispatch;
    Fixture(){
        threads.memory=ff4::UserMemory{0x08f00000,0x09000000};threads.virtual_us=33367;
        threads.can_handoff=[this]{return irq.enabled && !irq.in_interrupt;};
        ff4::DormantThread worker{"interrupted",0x08850000,0x20,0,0,0x09e00000,0x1000};worker.started=true;worker.running=true;
        worker.context.pc=worker.entry;worker.context.gpr[31]=worker.entry+4;worker.context.gpr[29]=0x09e00f00;threads.threads.emplace(0x109,worker);
        psprecomp::set_runtime_thread_identity(0x109,"interrupted");rt.cpu()=worker.context;
        rt.memory().store32(0x08822008,0x08a0fee8);rt.memory().store32(0x0882200c,0x08823000);
        callbacks.bind(rt);rt.cpu().gpr[4]=0x08822000;rt.invoke_import("sceGe_user",0xa4fc06a4,rt.cpu());
        rt.memory().store32(0x08820000,16);rt.memory().store32(0x08820008,32);rt.memory().store32(0x0882000c,0x08821000);
        ff4::GeStateListServices::bind_stalled_enqueue(rt,ge.state,callbacks.state);
        rt.cpu().gpr[4]=0x08810000;rt.cpu().gpr[5]=0x08810000;rt.cpu().gpr[6]=0;rt.cpu().gpr[7]=0x08820000;
        rt.invoke_import("sceGe_user",0xab49e76a,rt.cpu());
        rt.memory().store32(0x08810000,0x0f000000);rt.memory().store32(0x08810004,0x0c000000);
        rt.cpu()=worker.context;rt.cpu().gpr[4]=0x35000000;rt.cpu().gpr[5]=0x08810008;rt.cpu().set_fpr_bits(3,0x7fc12345);
        ff4::GeStateListServices::bind_state_only_stall_update(rt,ge.state,callbacks.state,[]{return ff4::GeStateListServices::SyncContext{ff4::GeStateListServices::SyncTiming::DiagnosticSynchronousNoCharge,true,false};});
        rt.invoke_import("sceGe_user",0xe0d68148,rt.cpu());check(ge.state->pending_finish.has_value(),"actual queued finish event");
        rt.register_hle("GEFixture",1,[this](auto &,auto &){
            check(!irq.enabled && irq.in_interrupt && !threads.can_handoff(),"fixture executes in blocked interrupt context");
        });
        rt.register_function(0x08a0fee8,[](auto &runtime,auto &cpu){
            runtime.invoke_import("GEFixture",1,cpu);
            runtime.memory().store32(cpu.gpr[29]-16,cpu.gpr[31]);cpu.set_gpr(2,0);cpu.set_gpr(4,cpu.gpr[4]&0xffff);cpu.set_gpr(5,cpu.gpr[6]);cpu.pc=cpu.gpr[31];
        },"synthetic_finish_fixture");dispatch.bind_return(rt);
    }
};
int main(){try{
    for(unsigned sdk:{0x02000010u,0x06030510u}){Fixture f;const auto cpu=f.rt.cpu();const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
        const auto registers=f.ge.state->registers;const auto old_blocks=f.threads.memory.blocks.size();
        check(f.dispatch.begin(f.rt,f.threads,f.irq,*f.ge.state,*f.callbacks.state,sdk) && f.dispatch.active && !f.irq.enabled && f.irq.in_interrupt &&
            f.rt.cpu().gpr[6]==(sdk==0x02000010?0:0x08810008) && f.threads.memory.blocks.size()==old_blocks+1,"explicit SDK argument and reserved IRQ stack");
        f.rt.run(f.rt.cpu().pc,100);check(f.dispatch.finish(f.rt,f.threads,f.irq,*f.ge.state) && !f.dispatch.active &&
            ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram &&
            f.irq.enabled && !f.irq.in_interrupt && f.threads.memory.blocks.size()==old_blocks && f.ge.state->registers==registers &&
            !f.ge.state->pending_finish && f.ge.state->lists.at(0x35000000).completed && f.ge.state->delivered_finish==1,"exact interrupted CPU/RAM/VRAM/allocator restoration and real event completion");
    }
    for(unsigned test=0;test<7;++test){Fixture f;
        if(test==0)f.irq.enabled=false;
        if(test==1)f.irq.in_interrupt=true;
        if(test==2)f.rt.memory().store32(0x08823004,0x08860000);
        if(test==3)f.callbacks.state->slots[0].reset();
        if(test==4)f.threads.memory.reserve(0x08f00000,0x100000,"occupied");
        if(test==5)f.ge.state->lists.at(0x35000000).completed=true;
        if(test==6)f.ge.state->pending_finish->end_pc+=4;
        const auto cpu=f.rt.cpu();const auto ram=f.rt.memory().bytes();const auto pending=f.ge.state->pending_finish;const auto blocks=f.threads.memory.blocks.size();
        check(!f.dispatch.begin(f.rt,f.threads,f.irq,*f.ge.state,*f.callbacks.state,0x06030510) && !f.dispatch.active &&
            ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && f.rt.memory().bytes()==ram && f.ge.state->pending_finish==pending &&
            f.threads.memory.blocks.size()==blocks && !f.ge.state->delivered_finish,"unsafe begin atomic refusal");
    }
    {Fixture f;check(f.dispatch.begin(f.rt,f.threads,f.irq,*f.ge.state,*f.callbacks.state,0x06030510),"bad return fixture begin");
        f.rt.run(f.rt.cpu().pc,100);f.irq.enabled=true;const auto cpu=f.rt.cpu();
        check(!f.dispatch.finish(f.rt,f.threads,f.irq,*f.ge.state) && f.dispatch.active && f.ge.state->pending_finish &&
            !f.ge.state->lists.at(0x35000000).completed && ff4::ThreadServices::same_context(f.rt.cpu(),cpu),"unsafe return leaves in-flight event visible");
        check(f.dispatch.abort(f.rt,f.threads,f.irq) && !f.dispatch.active && f.irq.enabled && !f.irq.in_interrupt &&
            f.ge.state->pending_finish && !f.ge.state->lists.at(0x35000000).completed,"abort restores IRQ and scratch cleanly");}
    {Fixture f;f.callbacks.state->slots[0]->gp=0x08ab1234;f.ge.state->pending_finish->descriptor.gp=0x08ab1234;
        f.rt.cpu().set_gpr(28,0x08ac5678);const auto saved_gp=f.rt.cpu().gpr[28];
        check(f.dispatch.begin(f.rt,f.threads,f.irq,*f.ge.state,*f.callbacks.state,0x06030510) && f.rt.cpu().gpr[28]==0x08ab1234,"begin restores callback $gp");
        f.rt.run(f.rt.cpu().pc,100);check(f.dispatch.finish(f.rt,f.threads,f.irq,*f.ge.state) && f.rt.cpu().gpr[28]==saved_gp,"finish restores interrupted $gp");}
    std::cout<<"Bounded GE finish dispatch: synthetic IRQ body, SDK arguments, reserved stack, exact CPU/RAM/VRAM/allocator restore, completion, seven begin refusals and unsafe-return refusal passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
