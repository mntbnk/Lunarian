#include "semaphore-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
struct Fixture {
    bool interrupts=true;
    ff4::ThreadServices threads;
    ff4::CallbackServices callbacks;
    ff4::SemaphoreServices semaphores{threads,callbacks};
    psprecomp::Runtime rt;
    Fixture(bool parent_callback=false) {
        threads.allow_user_workers=true; threads.allow_priority_handoff=true; threads.allow_wait_switches=true;
        threads.can_handoff=[this]{return interrupts;};
        callbacks.current_thread=[this]{return threads.current_id().value_or(0);};
        threads.has_pending_callbacks=[this](std::uint32_t id){return callbacks.pending_for(id);};
        threads.bind(rt); threads.bind_start(rt); threads.bind_sleep(rt); callbacks.bind(rt); semaphores.bind(rt);
        rt.memory().store32(0x08810000,0x00747374); rt.cpu().gpr[28]=0x1234;
        rt.register_function(0x08830000,
            [](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto nid=ctx.gpr[24];
                rt.invoke_import(nid==0x293b45b8?"Kernel_Library":"ThreadManForUser",nid,ctx);
                if (!rt.stopped()) rt.stop("test syscall returned");
            },"test_syscall");
        rt.register_function(0x08830004,
            [](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                ctx.gpr[17]=rt.memory().load32(ctx.gpr[26]+0xc0); rt.stop("test continuation resumed");
            },"test_continuation");
        create_thread(0x20); start(0x100); check(threads.activate_bootstrap(0x100),"bootstrap");
        rt.cpu()=threads.threads.at(0x100).context; psprecomp::set_runtime_thread_identity(0x100,"parent");
        if (parent_callback) callback();
        create_thread(0x6f); start(0x101); create_thread(0x18); start(0x102);
        check(threads.complete_handoff(rt),"initial priority handoff");
        auto &c=rt.cpu(); c.gpr[4]=0x08810000; c.gpr[5]=0; c.gpr[6]=1; c.gpr[7]=1; c.gpr[8]=0;
        check(call(0xd6da4ba1)==0x4000,"semaphore create");
    }
    std::uint32_t call(std::uint32_t nid) {
        rt.cpu().gpr[24]=nid; rt.cpu().gpr[31]=0x08830004;
        rt.run(0x08830000,20); return rt.cpu().gpr[2];
    }
    void create_thread(std::uint32_t priority) {
        auto &c=rt.cpu(); c.gpr[4]=0x08810000; c.gpr[5]=0x08820000+4*(threads.next_id-0x100);
        c.gpr[6]=priority; c.gpr[7]=0x2800; c.gpr[8]=0; c.gpr[9]=0;
        call(0x446d8de6);
    }
    void start(std::uint32_t id) { rt.cpu().gpr[4]=id; rt.cpu().gpr[5]=0; rt.cpu().gpr[6]=0; call(0xf475845d); }
    std::uint32_t wait(bool cb=true,std::uint32_t wanted=1,std::uint32_t timeout=0) {
        rt.cpu().gpr[4]=0x4000; rt.cpu().gpr[5]=wanted; rt.cpu().gpr[6]=timeout;
        return call(cb?0x6d212bac:0x4e3a1105);
    }
    std::uint32_t signal() { rt.cpu().gpr[4]=0x4000; rt.cpu().gpr[5]=1; return call(0x3f53e640); }
    void callback() {
        rt.cpu().gpr[4]=0x08810000; rt.cpu().gpr[5]=0x08820020; rt.cpu().gpr[6]=0;
        const auto id=call(0xe81caf8f); check(callbacks.queue_notification(rt,id,7),"queue callback");
    }
};
int main() {
    {
        Fixture f,other; auto &s=f.semaphores.objects.at(0x4000);
        check(s.name=="tst" && s.count==1 && s.waiters.empty(),"initial semaphore state");
        check(f.wait()==0 && s.count==0 && f.signal()==0 && s.count==1,"acquire/release counts");
        check(f.signal()==0x800201ae && s.count==1,"overflow without mutation");
        check(f.wait(true,0)==0x800201bd && f.wait(true,2)==0x800201bd && s.count==1,"invalid wanted count");
        check(other.semaphores.objects.at(0x4000).count==1 && other.semaphores.signals==0,"runtime isolation");
    }
    {
        Fixture f; auto &s=f.semaphores.objects.at(0x4000); f.wait(); f.wait();
        check(f.rt.stop_reason()=="Thread wait switch pending" && s.waiters==std::deque<std::uint32_t>{0x102} &&
            f.threads.pending_handoff->to==0x100 && f.threads.threads.at(0x102).running,"deferred wait transition");
        check(f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100 &&
            f.threads.threads.at(0x102).waiting_semaphore==0x4000 && !f.threads.threads.at(0x102).ready,"blocking selects best ready parent");
        f.rt.run(f.rt.cpu().pc,10);
        check(f.rt.stop_reason()=="test continuation resumed" && f.rt.cpu().gpr[17]==0x100,"parent continuation actually executes");
        f.interrupts=false; f.rt.cpu().gpr[2]=0xfeed;
        check(f.signal()==0xfeed && f.rt.stopped() && s.waiters.size()==1 && s.count==0 &&
            f.threads.threads.at(0x102).waiting_semaphore==0x4000,"refused wake must retain waiter/token");
        f.interrupts=true;
        check(f.signal()==0 && s.waiters.empty() && s.count==0 && f.threads.pending_handoff &&
            !f.threads.threads.at(0x102).waiting_semaphore,"signal grants token to waiter");
        check(f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x102,"woken higher priority preempts");
        f.rt.run(f.rt.cpu().pc,10);
        check(f.rt.stop_reason()=="test continuation resumed" && f.rt.cpu().gpr[17]==0x102 &&
            f.semaphores.blocks==1 && f.semaphores.wakes==1,"waiter resumes after wait with grant");
    }
    {
        Fixture f; auto &s=f.semaphores.objects.at(0x4000); f.wait(); f.wait(); f.threads.complete_handoff(f.rt);
        f.wait(); check(f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x101,"second waiter blocks");
        check(s.waiters==std::deque<std::uint32_t>{0x102,0x100},"FIFO waiter order");
        f.signal(); check(f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x102 &&
            s.waiters==std::deque<std::uint32_t>{0x100},"first waiter gets first token");
        check(f.signal()==0 && !f.threads.pending_handoff && f.threads.current_id()==0x102 &&
            f.threads.threads.at(0x100).ready && s.waiters.empty() && s.count==0,"lower priority wake stays ready");
    }
    {
        Fixture f; f.callback(); auto &s=f.semaphores.objects.at(0x4000); f.rt.cpu().gpr[2]=0xfeed;
        check(f.wait()==0xfeed && f.rt.stop_reason()=="Semaphore callback delivery unimplemented" && s.count==1 &&
            s.waiters.empty() && f.callbacks.pending_for(0x102),"pending callbacks must not be discarded");
        check(f.wait(false)==0 && s.count==0 && f.callbacks.pending_for(0x102),"non-CB wait retains callbacks");
        f.rt.cpu().gpr[2]=0xfeed; f.call(0x82826f70);
        check(f.rt.stop_reason()=="SleepThreadCB callback delivery unimplemented" &&
            !f.threads.pending_handoff && !f.threads.threads.at(0x102).sleeping,"sleep callback guard");
    }
    {
        Fixture f(true); check(f.callbacks.pending_for(0x100) && !f.callbacks.pending_for(0x102),"owner-specific callbacks");
        check(f.wait()==0,"other thread's callbacks do not block this wait");
        f.call(0x293b45b8); check(f.rt.cpu().gpr[2]==0x102,"GetThreadId reflects active context");
        f.call(0x82826f70);
        check(f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100 &&
            f.threads.threads.at(0x102).sleeping && f.callbacks.pending_for(0x100),"sleep resumes parent and retains callbacks");
    }
    {
        Fixture f; auto &s=f.semaphores.objects.at(0x4000); f.rt.cpu().gpr[2]=0xfeed;
        check(f.wait(true,1,0x08810000)==0xfeed && f.rt.stopped() && s.count==1 && s.waiters.empty(),"timeout must stop before acquire");
    }
    {
        Fixture f; f.wait(); f.threads.ready_queue.clear(); f.threads.ready_id.reset();
        f.threads.threads.at(0x100).ready=false; f.threads.threads.at(0x101).ready=false;
        f.rt.cpu().gpr[2]=0xfeed;
        check(f.wait()==0xfeed && f.rt.stopped() && f.semaphores.objects.at(0x4000).waiters.empty() &&
            !f.threads.pending_handoff,"idle without a runnable thread must stop");
    }
    for (unsigned mode=0;mode<4;++mode) {
        Fixture f; auto &c=f.rt.cpu(); c.gpr[4]=0x08810000; c.gpr[5]=0; c.gpr[6]=0; c.gpr[7]=1; c.gpr[8]=0;
        if (mode==0) c.gpr[5]=0x100;
        if (mode==1) c.gpr[6]=2;
        if (mode==2) c.gpr[7]=2;
        if (mode==3) c.gpr[8]=0x08810100;
        c.gpr[2]=0xfeed;
        check(f.call(0xd6da4ba1)==0xfeed && f.rt.stopped() && f.semaphores.objects.size()==1 &&
            f.semaphores.next_id==0x4001,"unsupported semaphore creation must not allocate");
    }
    {
        Fixture f; f.rt.cpu().gpr[4]=0xdead; f.rt.cpu().gpr[5]=1; f.rt.cpu().gpr[6]=0;
        check(f.call(0x4e3a1105)==0x80020199 && f.call(0x3f53e640)==0x80020199,"unknown semaphore IDs");
    }
    std::cout << "Binary semaphore counts, FIFO block/wake, parent resumption, callback guards and rollback tests passed\n";
}
