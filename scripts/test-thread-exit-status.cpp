#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
int main() {
    for (unsigned state=0;state<11;++state) {
        ff4::ThreadServices threads; psprecomp::Runtime rt; threads.bind_exit_status(rt);
        auto t=ff4::DormantThread{"query",0x08810000,0x20,0,0,0x09e00000,0x1000};
        t.started=state!=0;
        if (state==1) t.ready=true;
        if (state==2) t.running=true;
        if (state==3) t.sleeping=true;
        if (state==4) t.waiting_semaphore=0x4000;
        if (state==5 || state==6) t.delay_until=210;
        if (state==6) t.vblank_wait=true;
        if (state==8) { t.ready=true; t.sleeping=true; }
        if (state==9) t.vblank_wait=true;
        if (state==10) { t.started=false; t.ready=true; }
        threads.threads.emplace(0x100,t);
        auto &cpu=rt.cpu(); cpu.gpr[4]=0x100; cpu.gpr[2]=0xfeed; cpu.gpr[16]=0x1234;
        rt.memory().store32(0x08818000,0xabcdef01);
        rt.invoke_import("ThreadManForUser",0x3b183e26,cpu);
        if (state<7) check(!rt.stopped() && cpu.gpr[2]==(state==0?0x800201a2u:0x800201a4u) &&
                            threads.exit_status_queries==std::vector<std::uint32_t>{0x100},"query result by actual state");
        else check(rt.stopped() && cpu.gpr[2]==0xfeed && threads.exit_status_queries.empty(),"unknown lifecycle/inconsistent state must stop");
        check(cpu.gpr[16]==0x1234 && rt.memory().load32(0x08818000)==0xabcdef01 &&
              threads.threads.at(0x100).ready==t.ready && threads.threads.at(0x100).sleeping==t.sleeping &&
              threads.threads.at(0x100).delay_until==t.delay_until && threads.ready_queue.empty() && !threads.pending_handoff,
              "read-only query changed state/registers/memory");
    }
    {
        ff4::ThreadServices threads; psprecomp::Runtime rt; threads.bind_exit_status(rt);
        threads.exit_status_queries.resize(4096,0x100); rt.cpu().gpr[2]=0xfeed;
        rt.invoke_import("ThreadManForUser",0x3b183e26,rt.cpu());
        check(rt.stopped() && rt.cpu().gpr[2]==0xfeed && threads.exit_status_queries.size()==4096,"diagnostic query cap rollback");
    }
    {
        ff4::ThreadServices threads,other; psprecomp::Runtime rt; threads.bind_exit_status(rt);
        auto self=ff4::DormantThread{"self",0x08810000,0x20,0,0,0x09e00000,0x1000};
        self.started=true; self.running=true; threads.threads.emplace(0x100,self);
        for (auto id:{0u,0xffffffffu,0x123u}) {
            rt.cpu().gpr[4]=id; rt.invoke_import("ThreadManForUser",0x3b183e26,rt.cpu());
            check(!rt.stopped() && rt.cpu().gpr[2]==0x80020198,"unknown IDs/self alias");
        }
        check(other.exit_status_queries.empty() && threads.exit_status_queries.size()==3,"query isolation");
    }
    std::cout << "Thread exit-status live/dormant/unknown results, read-only state and unsupported lifecycle refusal tests passed\n";
}
