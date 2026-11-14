#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *s) { if (!b) throw std::runtime_error(s); }
struct Fixture {
    ff4::ThreadServices threads; psprecomp::Runtime rt; bool irq=true; unsigned callback=0;
    Fixture() {
        threads.allow_idle_sleep=true; threads.allow_wait_switches=true; threads.allow_multiple_timers=true;
        threads.can_handoff=[this] { return irq; };
        threads.has_pending_callbacks=[this](auto id) { return id==callback; };
        threads.bind_sleep(rt);
        for (unsigned i=0;i<4;++i) {
            const auto pc=0x08820000+0x1000*i;
            ff4::DormantThread t{"idle-test",pc,i==3?0x10u:0x30u,0,0,0x09e00000+0x1000*i,0x1000};
            t.started=true; t.running=i==0; t.context.pc=pc; t.context.gpr[31]=pc+4;
            t.context.gpr[29]=t.stack_base+0xe00; t.context.gpr[16]=0x1000+i;
            t.context.set_fpr_bits(3,0x7fc01234+i); t.context.vfpu[7]=std::bit_cast<float>(0x7fc05678u+i);
            if (i) { t.delay_until=i==3?50:20; t.timer_order=i; t.vblank_wait=i==2; }
            threads.threads.emplace(0x100+i,t);
        }
        threads.timer_serial=3; rt.cpu()=threads.threads.at(0x100).context;
        psprecomp::set_runtime_thread_identity(0x100,"idle-test");
    }
    void sleep() { rt.invoke_import("ThreadManForUser",0x82826f70,rt.cpu()); }
    void unchanged() {
        check(threads.current_id()==0x100 && !threads.threads.at(0x100).sleeping && threads.virtual_us==0 &&
              threads.completed_handoffs==0 && threads.expired_delays==0 && threads.expired_vblank_waits==0 &&
              threads.ready_queue.empty() && threads.threads.at(0x101).delay_until==20 &&
              threads.threads.at(0x102).delay_until==20 && threads.threads.at(0x103).delay_until==50,"refusal mutated state");
    }
};
static Fixture *active_fixture=nullptr;
static bool inside=false;
int main() {
    {
        Fixture f; f.threads.allow_idle_sleep=false; const auto before=f.rt.cpu(); f.sleep();
        check(f.rt.stop_reason()=="Unsupported wait scheduling state/idle/interrupts" && !f.threads.pending_idle_sleep &&
              ff4::ThreadServices::same_context(f.rt.cpu(),before),"opt-in refusal"); f.unchanged();
    }
    {
        Fixture f; active_fixture=&f; inside=false;
        f.rt.register_function(0x08820000,[](auto &rt,auto &cpu) {
            inside=true; rt.invoke_import("ThreadManForUser",0x82826f70,cpu);
            check(active_fixture->threads.pending_idle_sleep==0x100 && active_fixture->threads.current_id()==0x100 && active_fixture->threads.virtual_us==0,"switched inside native frame");
            inside=false;
        },"synthetic_idle_request");
        const auto first=f.threads.threads.at(0x101).context,second=f.threads.threads.at(0x102).context;
        f.rt.run(0x08820000,10); check(!inside,"native frame did not unwind");
        const auto parked=f.rt.cpu();
        check(f.rt.stop_reason()=="Idle sleep pending" && parked.pc==0x08820004 && parked.gpr[2]==0,"sleep continuation");
        const auto event=f.threads.resume_idle_at_next_timer(f.rt,100);
        check(event && event->from==0x100 && event->to==0x101 && f.threads.virtual_us==20 &&
              f.threads.current_id()==0x101 && f.threads.ready_queue==std::deque<std::uint32_t>{0x102} &&
              f.threads.ready_id==0x102 && f.threads.threads.at(0x100).sleeping &&
              f.threads.threads.at(0x103).delay_until==50 && f.threads.expired_delays==1 && f.threads.expired_vblank_waits==1 &&
              f.threads.timer_serial==3 && f.threads.idle_resumes==1 && !f.threads.pending_idle_sleep &&
              ff4::ThreadServices::same_context(f.rt.cpu(),first) &&
              ff4::ThreadServices::same_context(f.threads.threads.at(0x100).context,parked) &&
              ff4::ThreadServices::same_context(f.threads.threads.at(0x102).context,second),"expiry/FIFO/context preservation");
        check(!f.threads.resume_idle_at_next_timer(f.rt),"double commit");
    }
    {
        Fixture f; f.threads.threads.at(0x102).priority=0x10; f.sleep();
        check(f.threads.resume_idle_at_next_timer(f.rt)->to==0x102 && f.threads.ready_queue==std::deque<std::uint32_t>{0x101},"due priority ordering");
    }
    for (unsigned fault=0;fault<12;++fault) {
        Fixture f; f.sleep(); const auto before=f.rt.cpu();
        switch (fault) {
            case 0: f.rt.stop("No recompiled function registered at 0x08800000"); break;
            case 1: f.irq=false; break;
            case 2: f.callback=0x101; break;
            case 3: f.callback=0x100; break;
            case 4: f.rt.cpu().gpr[8]^=1; break;
            case 5: f.threads.threads.at(0x102).timer_order=1; break;
            case 6: f.threads.allow_multiple_timers=false; break;
            case 7: f.threads.threads.at(0x103).vblank_wait=true; f.threads.threads.at(0x103).delay_until.reset(); break;
            case 8: f.threads.allow_idle_sleep=false; break;
            case 9: for (auto &[id,t]:f.threads.threads) if (id!=0x100) {t.delay_until.reset();t.vblank_wait=false;t.sleeping=true;} break;
            case 10: f.threads.threads.at(0x102).sleeping=true; break;
            case 11: f.threads.threads.at(0x101).context.pc=0; break;
        }
        check(!f.threads.resume_idle_at_next_timer(f.rt,100) && f.threads.virtual_us==0 && f.threads.current_id()==0x100 &&
              !f.threads.threads.at(0x100).sleeping && f.threads.pending_idle_sleep==0x100 && f.threads.completed_handoffs==0,"unsafe commit accepted");
        if (fault!=4) check(ff4::ThreadServices::same_context(f.rt.cpu(),before),"refusal changed CPU");
    }
    for (auto horizon:{0u,19u,20u}) {
        Fixture f; f.sleep(); check(!f.threads.resume_idle_at_next_timer(f.rt,horizon),"crossed external event"); f.unchanged();
    }
    std::cout << "Idle sleep opt-in, native unwind, earliest deadline/FIFO/priority, full CPU preservation, external event horizon and refusal tests passed\n";
}
