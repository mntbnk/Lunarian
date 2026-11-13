#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
static bool parent_live=false,child_ran=false;
struct Fixture {
    ff4::ThreadServices threads;
    psprecomp::Runtime rt;
    bool interrupts=true,pending_callback=false;
    Fixture(std::uint32_t priority=0x30) {
        threads.allow_wait_switches=true; threads.allow_priority_handoff=true;
        threads.can_handoff=[this]{return interrupts;};
        threads.has_pending_callbacks=[this](std::uint32_t){return pending_callback;};
        threads.bind_sleep(rt); threads.bind_wakeup(rt);
        threads.threads.emplace(0x100,ff4::DormantThread{"parent",0x08820000,0x20,0,0,0x09e00000,0x1000});
        threads.threads.emplace(0x101,ff4::DormantThread{"child",0x08821000,priority,0,0,0x09e01000,0x1000});
        auto &parent=threads.threads.at(0x100),&child=threads.threads.at(0x101);
        parent.running=true; child.sleeping=true;
        child.context.pc=child.entry; child.context.gpr[29]=0x09e01e00; child.context.gpr[31]=0x08821004;
        rt.cpu().gpr[29]=0x09e00e00; rt.cpu().gpr[31]=0x08820004;
        psprecomp::set_runtime_thread_identity(0x100,"parent");
    }
    void wake(std::uint32_t id=0x101) {
        rt.cpu().gpr[4]=id; rt.cpu().gpr[2]=0xfeed;
        rt.invoke_import("ThreadManForUser",0xd59ead2f,rt.cpu());
    }
    void sleep() { rt.invoke_import("ThreadManForUser",0x82826f70,rt.cpu()); }
};
int main() {
    {
        Fixture f,other; const auto saved=f.threads.threads.at(0x101).context;
        f.wake(); auto &target=f.threads.threads.at(0x101);
        check(!f.rt.stopped() && f.rt.cpu().gpr[2]==0 && target.ready && !target.sleeping &&
              target.wakeup_count==0 && f.threads.ready_queue==std::deque<std::uint32_t>{0x101} &&
              ff4::ThreadServices::same_context(saved,target.context),"nonpreempting wake/context");
        f.wake(); f.wake();
        check(target.wakeup_count==2 && f.threads.wake_calls==3 && f.threads.resumed_sleepers==1 &&
              f.threads.credited_wakes==2 && f.threads.ready_queue.size()==1 &&
              other.threads.threads.at(0x101).sleeping,"credit count, queue duplication and isolation");
        auto &parent=f.threads.threads.at(0x100); parent.running=false; parent.ready=true;
        target.ready=false; target.running=true; f.threads.ready_queue={0x100}; f.threads.ready_id=0x100;
        f.rt.cpu()=target.context;
        f.sleep(); f.sleep();
        check(!f.rt.stopped() && target.wakeup_count==0 && f.threads.consumed_wakes==2 &&
              !f.threads.pending_handoff && target.running,"sleep must consume credits before blocking");
        f.sleep();
        check(f.rt.stop_reason()=="Thread wait switch pending" && f.threads.complete_handoff(f.rt) &&
              target.sleeping && parent.running,"sleep after credits exhausted");
    }
    {
        Fixture f(0x18); parent_live=false; child_ran=false;
        f.rt.register_function(0x08820000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            parent_live=true; ctx.gpr[4]=0x101; ctx.gpr[31]=0x08820004;
            rt.invoke_import("ThreadManForUser",0xd59ead2f,ctx);
            check(!child_ran && psprecomp::runtime_thread_uid()==0x100,"wake switched inside native caller");
            parent_live=false;
        },"wake_parent");
        f.rt.register_function(0x08821000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &) {
            check(!parent_live && psprecomp::runtime_thread_uid()==0x101,"unsafe woken continuation");
            child_ran=true; rt.stop("Woken continuation executed");
        },"woken_child");
        f.rt.run(0x08820000,1);
        check(f.rt.stop_reason()=="Priority handoff pending" && !parent_live && f.threads.complete_handoff(f.rt),"deferred wake handoff");
        f.rt.run(0x08821000,1);
        check(child_ran && f.threads.threads.at(0x100).context.pc==0x08820004 &&
              f.threads.threads.at(0x100).context.gpr[2]==0,"woken continuation/parent result");
    }
    {
        Fixture f(0x19);
        auto ready=ff4::DormantThread{"older_ready",0x08822000,0x18,0,0,0x09e02000,0x1000};
        ready.ready=true; f.threads.threads.emplace(0x102,ready);
        f.threads.ready_queue={0x102}; f.threads.ready_id=0x102;
        f.wake(); check(f.threads.pending_handoff && f.threads.pending_handoff->to==0x102 &&
                        f.threads.threads.at(0x101).ready && !f.threads.threads.at(0x101).sleeping,
                        "wake must schedule the best ready priority");
    }
    for (unsigned refusal=0;refusal<5;++refusal) {
        Fixture f(0x18); auto &target=f.threads.threads.at(0x101);
        if (refusal==0) f.interrupts=false;
        if (refusal==1) f.pending_callback=true;
        if (refusal==2) { target.sleeping=false; target.ready=false; }
        if (refusal==3) { target.sleeping=false; target.ready=true; target.wakeup_count=0x7fffffff; f.threads.ready_queue={0x101}; }
        if (refusal==4) f.threads.allow_priority_handoff=false;
        const auto before=target; const auto queue=f.threads.ready_queue;
        f.wake();
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && target.sleeping==before.sleeping &&
              target.ready==before.ready && target.wakeup_count==before.wakeup_count &&
              f.threads.ready_queue==queue && f.threads.wake_calls==0 && !f.threads.pending_handoff,
              "unsupported wake must not consume/change state or fabricate success");
    }
    {
        Fixture f; f.wake(0x100); check(f.rt.cpu().gpr[2]==0x80020197 && !f.rt.stopped(),"self wake error");
        f.wake(0x999); check(f.rt.cpu().gpr[2]==0x80020198 && !f.rt.stopped(),"unknown wake error");
        auto &target=f.threads.threads.at(0x101); target.sleeping=false; target.running=true;
        f.threads.threads.at(0x100).running=false; target.wakeup_count=1;
        f.pending_callback=true; f.rt.cpu()=target.context; f.rt.cpu().gpr[2]=0xfeed;
        f.sleep(); check(f.rt.stopped() && target.wakeup_count==1 && f.rt.cpu().gpr[2]==0xfeed &&
                         f.threads.consumed_wakes==0,"callback guard must preserve wake credit");
    }
    std::cout << "Thread wake, retained credits, sleep consumption, native deferred continuation, errors and rollback tests passed\n";
}
