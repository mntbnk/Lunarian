#include "callback-sleep-continuation.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;
    ff4::ThreadServices threads;
    ff4::CallbackServices callbacks;
    ff4::CallbackSleepContinuation continuation;
    ff4::CallbackDispatch dispatch;
    Fixture() {
        threads.allow_wait_switches=true;threads.allow_idle_sleep=true;
        threads.can_handoff=[]{return true;};
        threads.has_pending_callbacks=[this](auto id){return callbacks.pending_for(id);};
        callbacks.current_thread=[this]{return threads.current_id().value_or(0);};
        threads.bind_sleep(rt);
        auto t=ff4::DormantThread{"fixture",0x08810000,0x20,0,0,0x09e00000,0x1000};
        t.running=true;t.started=true;t.context.pc=0x08820000;
        t.context.gpr[29]=t.stack_base+0xe00;t.context.gpr[31]=0x08820010;
        t.context.gpr[16]=0x13579;t.context.fcr31=0x800;
        threads.threads.emplace(0x100,t);rt.cpu()=t.context;
        callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"fixture",0x08830000,0x100,0,1,0x32});
        callbacks.owned[0x100]={0x3000};
        psprecomp::set_runtime_thread_identity(0x100,"fixture");
        rt.register_function(0x08820000,[](auto &rt,auto &cpu){rt.invoke_import("ThreadManForUser",0x82826f70,cpu);},"fixture_sleep_cb");
        rt.register_function(0x08830000,[](auto &rt,auto &cpu){
            rt.memory().store32(0x08840000,cpu.gpr[5]);cpu.set_gpr(2,0);cpu.pc=cpu.gpr[31];
        },"fixture_callback");
        dispatch.bind_return(rt);rt.run(rt.cpu().pc,10);
        check(rt.stop_reason()=="SleepThreadCB callback delivery unimplemented","fixture must encounter actual pending-CB guard");
    }
    bool arm(){return continuation.arm(rt,threads,callbacks,0x08820000);}
    void deliver(){
        check(dispatch.begin(rt,callbacks,threads,0x3000,rt.stop_reason()),"start real dispatcher fixture");
        rt.run(rt.cpu().pc,10);
        check(dispatch.finish(rt,threads) && rt.memory().load32(0x08840000)==0x32,"fixture callback must execute before continuation");
    }
};
int main(){
    {
        Fixture f;const auto before=f.rt.cpu();check(f.arm(),"arm exact wait boundary");
        check(!f.threads.pending_idle_sleep && f.callbacks.pending_for(0x100),"arm cannot consume callback or enroll sleep");
        f.deliver();check(f.continuation.resume(f.rt,f.threads,f.callbacks),"continue actual sleep handler");
        auto expected=before;expected.pc=before.gpr[31];expected.set_gpr(2,0);
        check(!f.continuation.saved && f.continuation.resumed==1 && f.threads.pending_idle_sleep==0x100 &&
              f.threads.current_id()==0x100 && !f.threads.threads.at(0x100).sleeping &&
              !f.threads.pending_handoff && f.threads.virtual_us==0 && f.threads.completed_handoffs==0 &&
              ff4::ThreadServices::same_context(expected,f.rt.cpu()),"sleep must stage with full restored context and no early timer/handoff");
        check(!f.continuation.resume(f.rt,f.threads,f.callbacks),"one-shot continuation");
    }
    for(unsigned fault=0;fault<10;++fault){
        Fixture f;check(f.arm(),"arm refusal fixture");f.deliver();
        if(fault==0)f.callbacks.objects.at(0x3000).notify_count=1;
        if(fault==1)++f.threads.virtual_us;
        if(fault==2)f.rt.cpu().gpr[16]^=1;
        if(fault==3)f.rt.stop("Missing HLE inside callback");
        if(fault==4)f.threads.can_handoff=[]{return false;};
        if(fault==5)psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        if(fault==6)f.threads.threads.at(0x100).running=false;
        if(fault==7)f.threads.threads.at(0x100).wakeup_count=1;
        if(fault==8)f.threads.ready_queue.push_back(0x101);
        if(fault==9)f.threads.has_pending_callbacks={};
        const auto before=f.rt.cpu();const auto reason=f.rt.stop_reason();const auto clock=f.threads.virtual_us;
        check(!f.continuation.resume(f.rt,f.threads,f.callbacks) && f.continuation.saved &&
              !f.threads.pending_idle_sleep && !f.threads.pending_handoff && f.threads.virtual_us==clock &&
              ff4::ThreadServices::same_context(before,f.rt.cpu()) && f.rt.stop_reason()==reason,
              "unsupported callback/time/context/identity/wake/ready state must refuse without modifying boundary");
    }
    {
        Fixture f;check(!f.continuation.arm(f.rt,f.threads,f.callbacks,0x08820004) &&
                        !f.continuation.saved && f.callbacks.pending_for(0x100),"incorrect import boundary refused");
        f.threads.threads.at(0x100).wakeup_count=1;
        check(!f.arm() && f.callbacks.pending_for(0x100),"wake-credit arm unsupported without dropping callback");
    }
    {
        Fixture f;check(f.arm(),"arm reentry failure fixture");f.deliver();
        f.rt.register_function(0x08820000,[](auto &rt,auto &){rt.stop("Missing HLE during wait reentry");},"unsupported_reentry_fixture");
        const auto before=f.rt.cpu();
        check(!f.continuation.resume(f.rt,f.threads,f.callbacks) && f.continuation.saved &&
              f.rt.stop_reason()=="Missing HLE during wait reentry" && !f.threads.pending_idle_sleep &&
              ff4::ThreadServices::same_context(before,f.rt.cpu()),"unexpected reentry failure must remain explicit");
    }
    std::cout << "Callback sleep delivery/return, staged wait, one-shot continuation and ten read-only refusal cases passed\n";
}
