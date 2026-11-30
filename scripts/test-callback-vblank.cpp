#include "callback-vblank-continuation.hpp"
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
struct Fixture {
    psprecomp::Runtime rt;
    ff4::ThreadServices threads;
    ff4::CallbackServices callbacks;
    ff4::CallbackVblankContinuation continuation;
    Fixture() {
        threads.allow_wait_switches=true; threads.allow_multiple_timers=true;
        threads.can_handoff=[]{return true;};
        threads.has_pending_callbacks=[this](auto id){return callbacks.pending_for(id);};
        threads.bind_vblank(rt);
        for (unsigned i=0;i<2;++i) {
            auto t=ff4::DormantThread{"fixture",0x08810000+0x100*i,0x20+i,0,0,0x09e00000+0x1000*i,0x1000};
            t.running=i==0; t.ready=i==1; t.started=true;
            t.context.pc=0x08820000; t.context.gpr[29]=t.stack_base+0xe00; t.context.gpr[31]=0x08820010;
            threads.threads.emplace(0x100+i,t);
        }
        threads.ready_queue={0x101}; threads.ready_id=0x101;
        callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"pending",0x08830000,0x100,0,1,1});
        rt.cpu()=threads.threads.at(0x100).context;
        psprecomp::set_runtime_thread_identity(0x100,"fixture");
        rt.register_function(0x08820000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            rt.invoke_import("sceDisplay",0x46f186c3,cpu);
        },"fixture_import_wrapper");
        rt.run(rt.cpu().pc,10);
        check(rt.stop_reason()=="Unsupported vblank callback/deadline state","initial pending callback stop");
    }
    bool arm() { return continuation.arm(rt,threads,callbacks,0x08820000); }
    void complete_callbacks() {
        callbacks.objects.at(0x3000).notify_count=0; // continuation-only fixture; real delivery tested separately
        rt.stop("Callback probe completed; wait continuation unimplemented");
    }
};
int main() {
    {
        Fixture f; const auto before=f.rt.cpu(); check(f.arm(),"arm blocked import");
        check(f.threads.vblank_waits==0 && !f.threads.pending_handoff,"arming cannot enqueue wait");
        f.complete_callbacks();
        check(f.continuation.resume(f.rt,f.threads,f.callbacks) && !f.continuation.saved &&
              f.continuation.resumed==1 && f.threads.pending_handoff->from==0x100 &&
              f.threads.pending_handoff->to==0x101 && f.threads.vblank_waits==1 &&
              f.threads.pending_handoff->deadline==16684 && f.rt.cpu().pc==before.gpr[31],"actual handler stages wait at preserved deadline");
        check(f.threads.complete_handoff(f.rt) && f.threads.threads.at(0x100).vblank_wait &&
              f.threads.threads.at(0x100).delay_until==16684 && f.threads.threads.at(0x101).running &&
              f.threads.virtual_us==0 && f.threads.expired_vblank_waits==0,"owner remains waiting; next thread selected without expiry");
        check(!f.continuation.resume(f.rt,f.threads,f.callbacks),"one-shot continuation");
    }
    for (unsigned fault=0;fault<7;++fault) {
        Fixture f; check(f.arm(),"arm refusal fixture"); f.complete_callbacks();
        if (fault==0) f.callbacks.objects.at(0x3000).notify_count=1;
        if (fault==1) ++f.threads.virtual_us;
        if (fault==2) f.rt.cpu().gpr[16]=99;
        if (fault==3) f.rt.stop("Missing HLE import inside callback");
        if (fault==4) f.threads.can_handoff=[]{return false;};
        if (fault==5) psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        if (fault==6) f.threads.threads.at(0x100).running=false;
        const auto before=f.rt.cpu(); const auto reason=f.rt.stop_reason();
        check(!f.continuation.resume(f.rt,f.threads,f.callbacks) && f.continuation.saved &&
              !f.threads.pending_handoff && f.threads.vblank_waits==0 &&
              ff4::ThreadServices::same_context(before,f.rt.cpu()) && f.rt.stop_reason()==reason,
              "pending notification/time/context/failure/interrupt/identity refusal must be read-only");
    }
    {
        Fixture f; const auto before_reason=f.rt.stop_reason();
        check(!f.continuation.arm(f.rt,f.threads,f.callbacks,0x08820004) &&
              !f.continuation.saved && f.callbacks.pending_for(0x100) &&
              f.rt.stop_reason()==before_reason,"incorrect import boundary refused without clobbering stop reason");
    }
    for (unsigned fault=0;fault<5;++fault) {
        Fixture f; const auto before_reason=f.rt.stop_reason();
        if (fault==0) f.threads.pending_idle_sleep=0x100;
        if (fault==1) f.threads.pending_idle_delay=ff4::ThreadServices::IdleDelay{0x100,1000,1};
        if (fault==2) f.threads.pending_idle_controller=0x100;
        if (fault==3) f.threads.pending_idle_semaphore=ff4::ThreadServices::IdleSemaphore{0x100,0x4000};
        if (fault==4) f.threads.threads.at(0x100).waiting_controller=true;
        check(!f.arm() && !f.continuation.saved && f.rt.stop_reason()==before_reason,
              "pending idle transition or waiting_controller refused cleanly");
    }
    std::cout << "Callback vblank continuation, preserved deadline, blocked owner, one-shot scheduling and refusal tests passed\n";
}
