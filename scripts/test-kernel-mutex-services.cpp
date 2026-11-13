#include "kernel-mutex-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
struct Fixture {
    ff4::KernelMutexServices service;
    psprecomp::Runtime rt;
    psprecomp::AllegrexContext cpu{};
    std::uint32_t owner=0x100,id=0x5000;
    static constexpr std::uint32_t name=0x08810000;
    Fixture() {
        service.current_thread=[this]{return owner;}; service.bind(rt);
        rt.memory().store32(name,0x74736574); rt.memory().store8(name+4,0);
        cpu.gpr[16]=0x12345678;
    }
    auto create(std::uint32_t attr=0x300,std::uint32_t count=0,std::uint32_t options=0) {
        cpu.gpr[4]=name; cpu.gpr[5]=attr; cpu.gpr[6]=count; cpu.gpr[7]=options;
        rt.invoke_import("ThreadManForUser",0xb7d098c6,cpu); return cpu.gpr[2];
    }
    auto lock(std::uint32_t count=1,std::uint32_t timeout=0) {
        cpu.gpr[4]=id; cpu.gpr[5]=count; cpu.gpr[6]=timeout;
        rt.invoke_import("ThreadManForUser",0x5bf4dd27,cpu); return cpu.gpr[2];
    }
    auto unlock(std::uint32_t count=1) {
        cpu.gpr[4]=id; cpu.gpr[5]=count;
        rt.invoke_import("ThreadManForUser",0x6b30100f,cpu); return cpu.gpr[2];
    }
    const auto &object() { return service.objects.at(id); }
};
int main() {
    {
        Fixture f,other;
        check(f.create()==0x5000 && !f.rt.stopped() && other.service.objects.empty(),"create/isolation");
        check(f.object().name=="test" && f.object().attributes==0x300 && f.object().initial==0 &&
              f.object().count==0 && f.object().owner==0xffffffff,"unlocked creation");
        check(f.lock(2)==0 && f.lock()==0 && f.object().count==3 && f.object().owner==0x100,"recursion");
        check(f.unlock(2)==0 && f.object().count==1 && f.object().owner==0x100,"partial unlock");
        check(f.unlock()==0 && f.object().count==0 && f.object().owner==0xffffffff,"full unlock");
        f.owner=0x101;
        check(f.lock()==0 && f.object().owner==0x101 && f.unlock()==0,"owner transfer");
        check(f.unlock()==0x800201c5 && f.cpu.gpr[16]==0x12345678 &&
              f.rt.memory().load32(f.name)==0x74736574,"unlocked error/register and RAM guards");
        check(f.service.creates==1 && f.service.locks==3 && f.service.unlocks==3,"counters");
        check(f.create()==0x5001 && f.service.objects.size()==2,"separate same-name objects");
    }
    {
        Fixture f; check(f.create(0,1)==0x5000 && f.object().owner==0x100,"initial ownership");
        check(f.lock()==0x800201c8 && f.lock(2)==0x800201bd && f.unlock(2)==0x800201bd &&
              f.object().count==1,"nonrecursive errors");
        f.owner=0x101; check(f.unlock()==0x800201c5 && f.object().count==1,"wrong owner unlock");
        f.cpu.gpr[2]=0xfeed;
        check(f.lock()==0xfeed && f.rt.stop_reason()=="Kernel mutex contention requires wait/wakeup support" &&
              f.object().owner==0x100 && f.object().count==1 && f.service.locks==0,"contention preserves state/result");
    }
    {
        Fixture f; f.create(0x200,0x7ffffffe);
        check(f.lock(2)==0x800201c6 && f.unlock(0x7fffffff)==0x800201c7 &&
              f.object().count==0x7ffffffe,"overflow/underflow");
        for (auto count:{0u,0xffffffffu,0x80000000u})
            check(f.lock(count)==0x800201bd && f.unlock(count)==0x800201bd &&
                  f.object().count==0x7ffffffe,"invalid signed counts");
    }
    {
        Fixture f; check(f.lock()==0x800201c3 && f.unlock()==0x800201c3,"unknown IDs");
        check(f.create(0,2)==0x800201bd && f.create(0x300,0xffffffff)==0x800201bd &&
              f.create(0x400)==0x80020191 && f.service.objects.empty(),"creation errors");
        f.cpu.gpr[4]=0; f.cpu.gpr[5]=0; f.cpu.gpr[6]=0;
        f.rt.invoke_import("ThreadManForUser",0xb7d098c6,f.cpu);
        check(f.cpu.gpr[2]==0x80020001 && f.service.next_id==0x5000,"null name");
    }
    for (unsigned refusal=0;refusal<6;++refusal) {
        Fixture f; f.cpu.gpr[2]=0xfeed;
        if (refusal==0) f.create(1); // legal but unmodeled attribute
        if (refusal==1) f.create(0x300,0,1);
        if (refusal==2) { f.owner=0; f.create(); }
        if (refusal==3) { f.service.next_id=0x6000; f.create(); }
        if (refusal==4) {
            f.cpu.gpr[4]=0xffffffff; f.rt.invoke_import("ThreadManForUser",0xb7d098c6,f.cpu);
        }
        if (refusal==5) {
            f.create(); f.cpu.gpr[2]=0xfeed; f.lock(1,Fixture::name);
            check(f.object().count==0 && f.object().owner==0xffffffff,"timeout rollback");
        }
        check(f.rt.stopped() && f.cpu.gpr[2]==0xfeed && f.service.locks==0 &&
              f.service.creates==(refusal==5?1u:0u),"unsupported contract fabricated success/mutation");
    }
    {
        Fixture f;
        for (unsigned i=0;i<32;++i) f.rt.memory().store8(f.name+i,'a');
        f.create(); check(f.object().name==std::string(31,'a'),"name truncation");
        f.owner=0; f.cpu.gpr[2]=0xfeed; f.lock();
        check(f.rt.stopped() && f.cpu.gpr[2]==0xfeed && f.object().count==0,"ambiguous/missing owner");
    }
    for (bool terminated:{true,false}) {
        Fixture f; f.cpu.gpr[4]=0x09ffffff; f.cpu.gpr[5]=0x100;
        f.rt.memory().store8(f.cpu.gpr[4],terminated?0:'a'); f.cpu.gpr[2]=0xfeed;
        f.rt.invoke_import("ThreadManForUser",0xb7d098c6,f.cpu);
        if (terminated) check(!f.rt.stopped() && f.cpu.gpr[2]==0x5000 && f.object().name.empty(),"boundary empty name");
        else check(f.rt.stopped() && f.cpu.gpr[2]==0xfeed && f.service.objects.empty() &&
                   f.service.next_id==0x5000,"boundary name rollback");
    }
    std::cout << "Kernel mutex creation, recursion, owner transfer, errors, isolation and unsupported-contract rollback tests passed\n";
}
