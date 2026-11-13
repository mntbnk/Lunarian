#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
static bool parent_live=false,resumed=false;
struct Fixture {
    ff4::ThreadServices threads;
    psprecomp::Runtime rt;
    bool irq=true,callbacks=false;
    Fixture() {
        threads.allow_wait_switches=true; threads.allow_priority_handoff=true;
        threads.can_handoff=[this]{return irq;};
        threads.has_pending_callbacks=[this](std::uint32_t){return callbacks;};
        threads.bind_delay(rt);
        threads.threads.emplace(0x100,ff4::DormantThread{"delayed",0x08820000,0x12,0,0,0x09e00000,0x1000});
        threads.threads.emplace(0x101,ff4::DormantThread{"worker",0x08821000,0x18,0,0,0x09e01000,0x1000});
        auto &a=threads.threads.at(0x100),&b=threads.threads.at(0x101);
        a.running=true; b.ready=true; b.context.pc=b.entry; b.context.gpr[29]=0x09e01e00;
        b.context.gpr[31]=0x08821004; threads.ready_queue={0x101}; threads.ready_id=0x101;
        rt.cpu().gpr[29]=0x09e00e00; rt.cpu().gpr[31]=0x08820004;
        psprecomp::set_runtime_thread_identity(0x100,"delayed");
    }
    void delay(std::uint32_t usec) {
        rt.cpu().gpr[4]=usec; rt.cpu().gpr[2]=0xfeed;
        rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
    }
};
int main() {
    {
        Fixture f; parent_live=false; resumed=false;
        f.rt.register_function(0x08820000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            parent_live=true; ctx.gpr[4]=100; ctx.gpr[31]=0x08820004;
            rt.invoke_import("ThreadManForUser",0x68da9e36,ctx); parent_live=false;
        },"delay_parent");
        f.rt.register_function(0x08821000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            check(!parent_live && !resumed,"switch inside live parent/early resume");
            ctx.pc=0x08821004; rt.stop("Virtual clock boundary");
        },"delay_worker");
        f.rt.register_function(0x08820004,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            check(ctx.gpr[2]==0,"delay completion result"); resumed=true; rt.stop("Delay continuation executed");
        },"delay_continuation");
        f.rt.run(0x08820000,1);
        check(!parent_live && f.threads.complete_handoff(f.rt) &&
              f.threads.threads.at(0x100).delay_until==210 && f.threads.virtual_us==0,"deferred delay/deadline");
        f.rt.run(0x08821000,1);
        check(f.threads.advance_time_at_boundary(f.rt,209) && !f.threads.threads.at(0x100).ready &&
              f.threads.expired_delays==0 && !resumed,"must not expire early");
        check(f.threads.advance_time_at_boundary(f.rt,1) && f.threads.virtual_us==210 &&
              f.threads.expired_delays==1 && f.threads.complete_handoff(f.rt),"deadline expiry/preemption");
        f.rt.run(f.rt.cpu().pc,1);
        check(resumed && !f.threads.threads.at(0x100).delay_until && f.threads.delays==1,"actual resumed continuation");
    }
    for (unsigned refusal=0;refusal<6;++refusal) {
        Fixture f;
        if (refusal==0) f.irq=false;
        if (refusal==1) f.callbacks=true;
        if (refusal==2) f.threads.virtual_us=UINT64_MAX;
        if (refusal==3) { f.threads.ready_queue.clear(); f.threads.ready_id.reset(); f.threads.threads.at(0x101).ready=false; }
        if (refusal==4) f.threads.threads.at(0x101).delay_until=500;
        f.delay(refusal==5?0:100);
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && !f.threads.pending_handoff &&
              !f.threads.threads.at(0x100).delay_until && f.threads.delays==0,"delay refusal fabricated success/state");
    }
    {
        Fixture f; f.delay(200); check(f.threads.pending_handoff->deadline==210,"200us profile");
        check(f.threads.complete_handoff(f.rt),"delay handoff");
        f.rt.stop("No recompiled function registered at synthetic target");
        check(!f.threads.advance_time_at_boundary(f.rt,210) && f.threads.virtual_us==0,"must not advance across unknown stop");
        f.rt.stop("Virtual clock boundary"); f.callbacks=true;
        check(!f.threads.advance_time_at_boundary(f.rt,210) && f.threads.virtual_us==0 &&
              f.threads.threads.at(0x100).delay_until==210,"expiry callback rollback");
    }
    std::cout << "Virtual delay deadline, no early expiry, deferred native continuation and unsupported-clock/wait rollback tests passed\n";
}
