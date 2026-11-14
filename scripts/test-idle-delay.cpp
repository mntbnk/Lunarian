#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *s) { if (!b) throw std::runtime_error(s); }
struct Fixture {
    ff4::ThreadServices threads; psprecomp::Runtime rt; bool irq=true; unsigned callback=0;
    Fixture() {
        threads.allow_idle_delay=true; threads.allow_wait_switches=true; threads.allow_multiple_timers=true;
        threads.can_handoff=[this] { return irq; };
        threads.has_pending_callbacks=[this](auto id) { return id==callback; };
        threads.bind_delay(rt);
        for (unsigned i=0;i<3;++i) {
            const auto pc=0x08820000+0x1000*i;
            ff4::DormantThread t{"idle-delay",pc,0x30,0,0,0x09e00000+0x1000*i,0x1000};
            t.started=true; t.running=i==0; t.context.pc=pc; t.context.gpr[31]=pc+4;
            t.context.gpr[29]=t.stack_base+0xe00; t.context.set_fpr_bits(4,0x7fc01234+i);
            t.context.vfpu[9]=std::bit_cast<float>(0x7fc05678u+i);
            if (i) { t.delay_until=500*i; t.timer_order=i; t.vblank_wait=i==2; }
            threads.threads.emplace(0x100+i,t);
        }
        threads.timer_serial=2; rt.cpu()=threads.threads.at(0x100).context;
        psprecomp::set_runtime_thread_identity(0x100,"idle-delay");
    }
    void delay(unsigned usec=100) { rt.cpu().gpr[4]=usec; rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu()); }
    void uncommitted() {
        check(threads.virtual_us==0 && threads.current_id()==0x100 && threads.delays==0 && threads.expired_delays==0 &&
              threads.expired_vblank_waits==0 && threads.timer_serial==2 && threads.completed_handoffs==0 &&
              !threads.threads.at(0x100).delay_until && !threads.threads.at(0x100).sleeping,"partial idle delay commit");
    }
};
static Fixture *active_fixture=nullptr;
static bool inside=false;
int main() {
    {
        Fixture f; active_fixture=&f;
        f.rt.register_function(0x08820000,[](auto &,auto &) {
            inside=true; active_fixture->delay(); active_fixture->uncommitted(); inside=false;
        },"synthetic_idle_delay");
        f.rt.run(0x08820000,10); const auto saved=f.rt.cpu();
        check(!inside && f.rt.stop_reason()=="Idle delay pending" && f.threads.pending_idle_delay &&
              f.threads.pending_idle_delay->deadline==210 && saved.pc==0x08820004 && saved.gpr[2]==0,"stage after native unwind");
        const auto event=f.threads.resume_idle_at_next_timer(f.rt,400);
        check(event && event->from==0x100 && event->to==0x100 && event->wait==ff4::ThreadServices::WaitKind::delay &&
              event->deadline==210 && f.threads.virtual_us==210 && f.threads.delays==1 && f.threads.expired_delays==1 &&
              f.threads.timer_serial==3 && f.threads.idle_resumes==1 && f.threads.completed_handoffs==0 &&
              f.threads.completed_wait_switches==0 && f.threads.ready_queue.empty() && !f.threads.pending_idle_delay &&
              !f.threads.threads.at(0x100).delay_until && ff4::ThreadServices::same_context(f.rt.cpu(),saved),"self wake counted as thread switch or lost context");
        check(!f.threads.resume_idle_at_next_timer(f.rt),"double idle delay commit");
    }
    {
        Fixture f; f.threads.threads.at(0x101).delay_until=20; const auto child=f.threads.threads.at(0x101).context;
        f.delay(); const auto event=f.threads.resume_idle_at_next_timer(f.rt,400);
        check(event && event->to==0x101 && f.threads.virtual_us==20 && f.threads.threads.at(0x100).delay_until==210 &&
              f.threads.threads.at(0x100).timer_order==3 && f.threads.completed_handoffs==1 && f.threads.expired_delays==1 &&
              ff4::ThreadServices::same_context(f.rt.cpu(),child),"earlier other deadline skipped");
    }
    for (bool higher:{false,true}) {
        Fixture f; f.threads.threads.at(0x101).delay_until=210;
        if (higher) f.threads.threads.at(0x100).priority=0x10;
        f.delay(); const auto event=f.threads.resume_idle_at_next_timer(f.rt,400);
        check(event && event->to==(higher?0x100u:0x101u) && f.threads.expired_delays==2 &&
              f.threads.ready_queue==std::deque<std::uint32_t>{higher?0x101u:0x100u},"equal expiry FIFO/priority");
    }
    for (unsigned usec:{0u,1u,100u}) {
        Fixture f; if (usec==100) f.threads.allow_idle_delay=false;
        f.delay(usec); check(!f.threads.pending_idle_delay && f.rt.stop_reason()=="Unsupported timed wait callback/short-delay/idle state","invalid duration/opt-in");
        f.uncommitted();
    }
    for (unsigned horizon:{0u,209u,210u}) {
        Fixture f; f.delay(); const auto cpu=f.rt.cpu();
        check(!f.threads.resume_idle_at_next_timer(f.rt,horizon),"crossed external horizon"); f.uncommitted();
        check(ff4::ThreadServices::same_context(f.rt.cpu(),cpu),"horizon changed CPU");
    }
    for (unsigned fault=0;fault<7;++fault) {
        Fixture f; f.delay(); const auto cpu=f.rt.cpu();
        switch (fault) {
            case 0: f.rt.stop("Unknown guest code"); break;
            case 1: f.irq=false; break;
            case 2: f.callback=0x100; break;
            case 3: f.threads.pending_idle_delay->order=2; break;
            case 4: f.threads.pending_idle_delay->deadline=0; break;
            case 5: f.threads.allow_idle_delay=false; break;
            case 6: f.rt.cpu().pc^=4; break;
        }
        check(!f.threads.resume_idle_at_next_timer(f.rt,400),"unsafe idle delay commit"); f.uncommitted();
        if (fault!=6) check(ff4::ThreadServices::same_context(f.rt.cpu(),cpu),"refusal changed CPU");
    }
    {
        Fixture f; f.threads.virtual_us=UINT64_MAX-10; f.delay(201);
        check(f.rt.stop_reason()=="Virtual delay deadline overflow" && !f.threads.pending_idle_delay && f.threads.delays==0,"duration overflow");
    }
    {
        Fixture f; f.threads.timer_serial=UINT64_MAX; const auto before=f.rt.cpu(); f.delay();
        auto expected=before; expected.gpr[4]=100;
        check(f.rt.stop_reason()=="Virtual delay deadline overflow" && !f.threads.pending_idle_delay &&
              f.threads.delays==0 && f.threads.virtual_us==0 && f.threads.timer_serial==UINT64_MAX &&
              ff4::ThreadServices::same_context(f.rt.cpu(),expected),"timer ordering overflow");
    }
    std::cout << "Idle timed-wait native unwind, self/other wake, FIFO/priority, external horizons, overflow and refusal tests passed\n";
}
