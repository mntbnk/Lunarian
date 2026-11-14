#include "umd-drive-wait-services.hpp"
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
struct Fixture {
    ff4::ThreadServices threads;
    ff4::CallbackServices callbacks;
    ff4::UmdCallbackServices registry{callbacks};
    ff4::VersionServices versions;
    ff4::UmdActivationServices activation{threads,callbacks,registry,versions};
    ff4::UmdDriveWaitServices wait{activation};
    psprecomp::Runtime rt;
    Fixture() {
        threads.allow_wait_switches=true; threads.allow_priority_handoff=true; threads.allow_multiple_timers=true;
        threads.can_handoff=[]{return true;}; threads.has_pending_callbacks=[this](auto id){return callbacks.pending_for(id);};
        for (unsigned i=0;i<3;++i) {
            auto t=ff4::DormantThread{"wait fixture",0x08820000+0x100*i,i==2?0x6fu:0x21u,0,0,0x09e00000+0x1000*i,0x1000};
            t.started=true; t.running=i==0; t.ready=i!=0;
            t.context.pc=t.entry; t.context.gpr[31]=t.entry+4; t.context.gpr[29]=t.stack_base+0xe00;
            threads.threads.emplace(0x100+i,t); if (i) threads.ready_queue.push_back(0x100+i);
        }
        threads.ready_id=0x101; rt.cpu()=threads.threads.at(0x100).context; rt.cpu().gpr[4]=0x20; rt.cpu().gpr[2]=0xfeed;
        rt.cpu().set_fpr_bits(0,0x7fc12345); psprecomp::set_runtime_thread_identity(0x100,"wait fixture");
        activation.media_present=[]{return true;}; activation.activation_deadline=4000;
        callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"pending",0x08830000,0x100,0,1,0x32});
        threads.bind_wakeup(rt); threads.bind_exit_status(rt); threads.bind_start(rt); wait.bind(rt);
    }
    void call() { rt.invoke_import("sceUmdUser",0x8ef08fce,rt.cpu()); }
};
int main() {
    {
        Fixture f; auto expected=f.rt.cpu(); expected.gpr[2]=0; expected.pc=expected.gpr[31];
        f.call();
        check(f.rt.stop_reason()=="Thread wait switch pending" && f.wait.blocked==1 &&
              f.threads.pending_handoff->wait==ff4::ThreadServices::WaitKind::umd &&
              f.threads.pending_handoff->resource==0x20 && f.threads.pending_handoff->to==0x101 &&
              ff4::ThreadServices::same_context(expected,f.rt.cpu()),"real blocking continuation staged, not returned to game caller");
        check(f.threads.complete_handoff(f.rt) && f.threads.threads.at(0x100).waiting_umd==0x20 &&
              !f.threads.threads.at(0x100).running && !f.threads.threads.at(0x100).ready &&
              f.callbacks.objects.at(0x3000).notify_count==1 && f.callbacks.objects.at(0x3000).notify_argument==0x32 &&
              f.threads.current_id()==0x101 && f.threads.completed_wait_switches==1 && f.threads.timer_serial==0,
              "UMD owner blocks independently and keeps its notification");
        f.rt.cpu().gpr[4]=0x100; f.rt.invoke_import("ThreadManForUser",0x3b183e26,f.rt.cpu());
        check(f.rt.cpu().gpr[2]==0x800201a4,"UMD wait counts as live thread");
        f.rt.cpu().gpr[2]=0xfeed; f.rt.invoke_import("ThreadManForUser",0xd59ead2f,f.rt.cpu());
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && f.threads.threads.at(0x100).waiting_umd==0x20,
              "sleep wakeup cannot release a UMD wait");
        f.rt.cpu().gpr[2]=0xfeed; f.rt.invoke_import("ThreadManForUser",0xf475845d,f.rt.cpu());
        check(f.rt.cpu().gpr[2]==0x800201a4 && f.threads.threads.at(0x100).waiting_umd==0x20,"StartThread refuses active UMD waiter");
        f.threads.threads.at(0x100).waiting_semaphore=0x4000;
        check(!f.threads.wake_semaphore_waiter(f.rt,f.rt.cpu(),0x100,0x4000) &&
              f.threads.threads.at(0x100).waiting_umd==0x20 &&
              f.threads.threads.at(0x100).waiting_semaphore==0x4000 && !f.threads.threads.at(0x100).ready,
              "semaphore wake refuses conflicting UMD wait atomically");
        f.threads.threads.at(0x100).waiting_semaphore.reset();
        f.rt.stop("Virtual clock boundary");
        check(f.threads.advance_time_at_boundary(f.rt,200) && f.threads.virtual_us==200 &&
              f.threads.threads.at(0x100).waiting_umd==0x20 && !f.threads.threads.at(0x100).ready &&
              !f.activation.activated && f.activation.activation_deadline==4000,
              "thread timers cannot release UMD wait or complete activation");
        f.threads.threads.at(0x100).delay_until=250; f.rt.stop("Virtual clock boundary");
        check(!f.threads.advance_time_at_boundary(f.rt,50) && f.threads.virtual_us==200 &&
              f.threads.threads.at(0x100).waiting_umd==0x20 && !f.threads.threads.at(0x100).ready,
              "timer expiry refuses conflicting UMD wait atomically");
        f.threads.threads.at(0x100).delay_until.reset();
        f.threads.threads.at(0x102).waiting_umd=0x20;
        check(!f.threads.best_ready(),"inconsistent UMD waiter cannot be ready");
    }
    for (unsigned fault=0;fault<12;++fault) {
        Fixture f;
        if (fault==0) f.rt.cpu().gpr[4]=0;
        if (fault==1) f.rt.cpu().gpr[4]=4;
        if (fault==2) f.rt.cpu().gpr[4]=2;
        if (fault==3) f.activation.activation_deadline.reset();
        if (fault==4) f.activation.activation_deadline=0;
        if (fault==5) f.activation.activated=true;
        if (fault==6) f.threads.can_handoff=[]{return false;};
        if (fault==7) { f.threads.ready_queue.clear(); f.threads.ready_id.reset(); }
        if (fault==8) f.wait.blocked=64;
        if (fault==9) psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        if (fault==10) f.activation.media_present=[]{throw std::runtime_error("Backing image failed"); return true;};
        if (fault==11) f.rt.cpu().gpr[31]=0;
        auto expected=f.rt.cpu(); const auto blocks=f.wait.blocked;
        f.call();
        if (fault<2) { expected.gpr[2]=0x80010016; check(!f.rt.stopped(),"invalid mask result"); }
        else check(f.rt.stopped(),"unimplemented/unsafe wait must stop");
        check(ff4::ThreadServices::same_context(expected,f.rt.cpu()) && !f.threads.pending_handoff &&
              f.wait.blocked==blocks && f.callbacks.objects.at(0x3000).notify_count==1 &&
              !f.threads.threads.at(0x100).waiting_umd,"refusal must preserve continuation, notification and wait state");
    }
    std::cout << "Non-CB UMD wait, full continuation, deferred switch, live status, foreign-wakeup isolation and refusal tests passed\n";
}
