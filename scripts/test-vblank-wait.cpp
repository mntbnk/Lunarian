#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
static bool resumed_vblank=false;
struct Fixture {
    ff4::ThreadServices threads;
    psprecomp::Runtime rt;
    bool irq=true; std::uint32_t callback_owner=0;
    Fixture() {
        threads.allow_wait_switches=true; threads.allow_priority_handoff=true; threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};
        threads.has_pending_callbacks=[this](auto id){return id==callback_owner;};
        threads.bind_delay(rt); threads.bind_vblank(rt);
        for (unsigned i=0;i<4;++i) {
            const auto id=0x100+i,pc=0x08820000+0x1000*i;
            auto t=ff4::DormantThread{"timer",pc,i==0?0x12u:(i==3?0x30u:0x18u),0,0,0x09e00000+0x1000*i,0x1000};
            t.running=i==0; t.ready=i!=0; t.context.pc=pc; t.context.gpr[31]=pc+4;
            t.context.gpr[29]=t.stack_base+0xe00; threads.threads.emplace(id,t);
            if (i) threads.ready_queue.push_back(id);
        }
        threads.ready_id=0x101; rt.cpu()=threads.threads.at(0x100).context;
        psprecomp::set_runtime_thread_identity(0x100,"timer");
    }
    void call_delay(unsigned usec) {
        rt.cpu().gpr[4]=usec; rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
    }
    void call_vblank() { rt.invoke_import("sceDisplay",0x46f186c3,rt.cpu()); }
    void switch_wait() { check(threads.complete_handoff(rt),"timer wait switch"); }
};
int main() {
    using S=ff4::ThreadServices;
    check(S::next_vblank_deadline(0)==16684 && S::next_vblank_deadline(16683)==16684 &&
          S::next_vblank_deadline(16684)==33367 && S::next_vblank_deadline(33367)==50050 &&
          S::next_vblank_deadline(50050)==66734 && !S::next_vblank_deadline(UINT64_MAX),"rational cadence/overflow");
    {
        Fixture f; resumed_vblank=false;
        f.call_delay(100); f.switch_wait(); // 100 waits; 101 runs
        f.call_vblank(); f.switch_wait();  // 101 waits; 102 runs
        f.call_vblank(); f.switch_wait();  // 102 waits; 103 runs
        check(f.threads.threads.at(0x100).delay_until==210 &&
              f.threads.threads.at(0x101).delay_until==16684 && f.threads.threads.at(0x101).vblank_wait &&
              f.threads.threads.at(0x102).delay_until==16684 && f.threads.vblank_waits==2 &&
              f.threads.ready_queue.empty(),"independent simultaneous deadlines");
        f.rt.stop("Virtual clock boundary");
        check(f.threads.advance_time_at_boundary(f.rt,209) && f.threads.expired_delays==0,"no early delay expiry");
        check(f.threads.advance_time_at_boundary(f.rt,1) && f.threads.complete_handoff(f.rt) &&
              f.threads.expired_delays==1 && f.threads.expired_vblank_waits==0,"first deadline priority wake");
        f.rt.stop("Virtual clock boundary"); f.callback_owner=0x102;
        check(!f.threads.advance_time_at_boundary(f.rt,16474) && f.threads.virtual_us==210 &&
              !f.threads.threads.at(0x101).ready && !f.threads.threads.at(0x102).ready,"atomic expiry callback refusal");
        f.callback_owner=0;
        check(f.threads.advance_time_at_boundary(f.rt,16474) && f.threads.virtual_us==16684 &&
              f.threads.expired_vblank_waits==2 &&
              f.threads.ready_queue==std::deque<std::uint32_t>{0x103,0x101,0x102},"vblank expiry registration order");
        f.rt.cpu().gpr[31]=0x08820008; f.call_delay(20000); f.switch_wait();
        f.rt.register_function(0x08821004,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            check(ctx.gpr[2]==0 && psprecomp::runtime_thread_uid()==0x101,"vblank continuation result/owner");
            resumed_vblank=true; rt.stop("Vblank continuation executed");
        },"synthetic_vblank_continuation");
        f.rt.run(f.rt.cpu().pc,1);
        check(resumed_vblank && !f.threads.threads.at(0x101).delay_until &&
              !f.threads.threads.at(0x101).vblank_wait,"actual vblank continuation after expiry");
    }
    for (unsigned refusal=0;refusal<4;++refusal) {
        Fixture f; f.rt.cpu().gpr[2]=0xfeed;
        if (refusal==0) f.irq=false;
        if (refusal==1) f.callback_owner=0x100;
        if (refusal==2) f.threads.virtual_us=UINT64_MAX;
        if (refusal==3) { for (auto &[id,t]:f.threads.threads) t.ready=false; f.threads.ready_queue.clear(); }
        f.call_vblank();
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && !f.threads.pending_handoff &&
              !f.threads.threads.at(0x100).delay_until && f.threads.vblank_waits==0,"vblank refusal rollback");
    }
    {
        Fixture f; f.threads.allow_multiple_timers=false;
        f.call_delay(100); f.switch_wait(); f.rt.cpu().gpr[2]=0xfeed; f.call_vblank();
        check(f.rt.stop_reason()=="Multiple outstanding timed waits unimplemented" &&
              f.rt.cpu().gpr[2]==0xfeed && !f.threads.threads.at(0x101).delay_until,"old single-timer mode stays strict");
    }
    std::cout << "Vblank rational cadence, simultaneous deadlines, FIFO expiry, native continuation and atomic rollback tests passed\n";
}
