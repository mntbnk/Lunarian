#include "lwmutex-services.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
struct Fixture {
    static constexpr std::uint32_t area=0x08810000,name=0x08810100;
    std::uint32_t thread=0x100;
    ff4::LwMutexServices service;
    psprecomp::Runtime rt;
    psprecomp::AllegrexContext cpu{};
    Fixture() {
        service.current_thread=[this]{return thread;}; service.bind(rt);
        rt.memory().store32(name,0x74736574); rt.memory().store8(name+4,0);
        rt.memory().store32(area-4,0x12345678); rt.memory().store32(area+32,0xabcdef01);
    }
    std::uint32_t create(std::uint32_t attr=0x300,std::uint32_t count=0,std::uint32_t options=0) {
        cpu.gpr[4]=area; cpu.gpr[5]=name; cpu.gpr[6]=attr; cpu.gpr[7]=count; cpu.gpr[8]=options;
        rt.invoke_import("ThreadManForUser",0x19cff145,cpu); return cpu.gpr[2];
    }
    std::uint32_t lock(std::uint32_t count=1,std::uint32_t timeout=0) {
        cpu.gpr[4]=area; cpu.gpr[5]=count; cpu.gpr[6]=timeout;
        rt.invoke_import("Kernel_Library",0x1fc64e09,cpu); return cpu.gpr[2];
    }
    std::uint32_t unlock(std::uint32_t count=1) {
        cpu.gpr[4]=area; cpu.gpr[5]=count;
        rt.invoke_import("Kernel_Library",0x15b6446b,cpu); return cpu.gpr[2];
    }
    auto state() {
        std::array<std::uint32_t,8> result{};
        for (unsigned i=0;i<8;++i) result[i]=rt.memory().load32(area+4*i);
        return result;
    }
};
int main() {
    using S=ff4::LwMutexServices;
    {
        Fixture f,other; f.cpu.gpr[16]=0x1234;
        check(f.create()==0 && !f.rt.stopped(),"create failed");
        auto s=f.state();
        check(s==std::array<std::uint32_t,8>{0,0,0x300,0,0x2000,0,0,0},"workarea layout");
        check(f.rt.memory().load32(f.area-4)==0x12345678 &&
            f.rt.memory().load32(f.area+32)==0xabcdef01 && f.cpu.gpr[16]==0x1234,"write/register guard");
        check(f.service.objects.at(s[4]).name=="test" && other.service.objects.empty(),"name/isolation");
        check(f.lock(2)==0 && f.lock()==0 && f.state()[0]==3 && f.state()[1]==0x100,"recursive acquire");
        check(f.unlock(2)==0 && f.state()[0]==1 && f.state()[1]==0x100,"partial release");
        check(f.unlock()==0 && f.state()[0]==0 && f.state()[1]==0,"final release");
        f.thread=0x101;
        check(f.lock()==0 && f.state()[1]==0x101 && f.unlock()==0,"new owner acquisition");
        check(f.service.creates==1 && f.service.locks==3 && f.service.unlocks==3,"operation counters");
        check(f.unlock()==S::not_locked && !f.rt.stopped(),"unlock unlocked");
    }
    {
        Fixture f; check(f.create(0,1)==0,"initial owner"); auto before=f.state();
        check(before[0]==1 && before[1]==0x100 && f.lock()==S::already_locked && f.state()==before,"nonrecursive relock");
        check(f.lock(2)==S::illegal_count && f.unlock(2)==S::illegal_count && f.state()==before,"nonrecursive count");
    }
    {
        Fixture f; check(f.create(0x300,0x7ffffffe)==0,"large initial count");
        auto before=f.state();
        check(f.lock(2)==S::overflow && f.state()==before,"signed overflow");
        check(f.unlock(0x7fffffff)==S::underflow && f.state()==before,"unlock underflow");
        check(f.lock(0)==S::illegal_count && f.lock(0xffffffff)==S::illegal_count &&
            f.unlock(0)==S::illegal_count && f.unlock(0xffffffff)==S::illegal_count && f.state()==before,"bad counts");
        f.thread=0x101;
        check(f.unlock()==S::not_locked && f.state()==before,"wrong owner unlock");
        // Refusal leaves both the workarea and return register unchanged.
        f.cpu.gpr[2]=0xfeed;
        check(f.lock()==0xfeed && f.rt.stop_reason()=="Lightweight mutex contention requires scheduler" &&
            f.state()==before,"contention must not acquire or succeed");
    }
    {
        Fixture f; f.create(); auto before=f.state(); f.cpu.gpr[2]=0xfeed;
        check(f.lock(1,0x08810200)==0xfeed && f.rt.stopped() && f.state()==before,"timeout must stop without mutation");
    }
    {
        Fixture f; f.create(); auto before=f.state(); f.cpu.gpr[2]=0xfeed;
        check(f.create()==0xfeed && f.rt.stopped() && f.state()==before && f.service.objects.size()==1,"duplicate area rejection");
    }
    {
        Fixture f; f.create(); auto before=f.state();
        f.cpu.gpr[4]=f.area+4; f.cpu.gpr[5]=f.name; f.cpu.gpr[6]=0x300;
        f.rt.invoke_import("ThreadManForUser",0x19cff145,f.cpu);
        check(f.rt.stopped() && f.state()==before && f.service.objects.size()==1,"overlapping workareas");
    }
    {
        Fixture f; f.create();
        // An uncached PSP alias must address the same object, not create another.
        f.cpu.gpr[4]=f.area|0x40000000; f.cpu.gpr[5]=1; f.cpu.gpr[6]=0;
        f.rt.invoke_import("Kernel_Library",0x1fc64e09,f.cpu);
        check(!f.rt.stopped() && f.cpu.gpr[2]==0 && f.state()[0]==1,"alias lookup");
        // A guest userspace fast path changes the authoritative RAM count.
        f.rt.memory().store32(f.area,2);
        check(f.unlock(2)==0 && f.state()[0]==0,"guest workarea state must be authoritative");
    }
    {
        Fixture f; f.create(); f.rt.memory().store32(f.area+16,0xffffffff); auto before=f.state();
        check(f.lock()==S::not_found && f.unlock()==S::not_found && f.state()==before,"invalid UID");
    }
    {
        Fixture f; f.create(); f.rt.memory().store32(f.area+12,1); auto before=f.state();
        f.lock(); check(f.rt.stopped() && f.state()==before,"waiter queue must not be ignored");
    }
    {
        Fixture f; f.cpu.gpr[4]=f.area+1; f.cpu.gpr[5]=f.name;
        f.rt.invoke_import("ThreadManForUser",0x19cff145,f.cpu);
        check(f.rt.stopped() && f.service.objects.empty(),"misaligned area");
    }
    {
        Fixture f; f.cpu.gpr[4]=0x09fffff0; f.cpu.gpr[5]=f.name;
        f.rt.invoke_import("ThreadManForUser",0x19cff145,f.cpu);
        check(f.rt.stopped() && f.service.objects.empty(),"truncated area");
    }
    {
        Fixture f; f.thread=0; f.create(); check(f.rt.stopped() && f.service.objects.empty(),"missing thread");
    }
    {
        Fixture f; f.cpu.gpr[4]=f.area; f.cpu.gpr[5]=0x09ffffff; f.cpu.gpr[6]=0x300;
        f.rt.memory().store8(0x09ffffff,'a');
        f.rt.invoke_import("ThreadManForUser",0x19cff145,f.cpu);
        check(f.rt.stopped() && f.service.objects.empty(),"truncated object name");
    }
    {
        Fixture f; f.cpu.gpr[4]=f.area; f.cpu.gpr[5]=0x09ffffff; f.cpu.gpr[6]=0x300;
        f.rt.memory().store8(0x09ffffff,0);
        f.rt.invoke_import("ThreadManForUser",0x19cff145,f.cpu);
        check(!f.rt.stopped() && f.cpu.gpr[2]==0 && f.service.objects.at(0x2000).name.empty(),"terminated name at RAM edge");
    }
    for (auto count:{0xffffffffu,2u}) {
        Fixture f; check(f.create(0,count)==S::illegal_count && !f.rt.stopped() &&
            f.service.objects.empty(),"invalid initial count");
    }
    for (auto attr:{0x400u,0x301u}) {
        Fixture f; f.create(attr); check(f.service.objects.empty() &&
            (f.rt.stopped() || f.cpu.gpr[2]==0x80020191),"unsupported attributes");
    }
    {
        Fixture f; f.create(0x300,0,0x08810200); check(f.rt.stopped() && f.service.objects.empty(),"options rejection");
    }
    {
        Fixture f;check(f.create(0)==0,"noncallback lock fixture creation");
        f.cpu.gpr[4]=f.area;f.cpu.gpr[5]=1;f.cpu.gpr[6]=0;
        f.rt.invoke_import("Kernel_Library",0xbea46419,f.cpu);
        check(!f.rt.stopped() && f.cpu.gpr[2]==0 && f.state()[0]==1 && f.state()[1]==f.thread,"ordinary uncontended lock must record real ownership");
        check(f.unlock()==0 && !f.state()[0] && !f.state()[1],"ordinary lock unlock must clear ownership");
    }
    {
        Fixture f;check(f.create(0,1)==0,"ordinary contended fixture creation");f.thread=0x101;
        f.cpu.gpr[4]=f.area;f.cpu.gpr[5]=1;f.cpu.gpr[6]=0;const auto before=f.state();const auto cpu=f.cpu;
        f.rt.invoke_import("Kernel_Library",0xbea46419,f.cpu);
        check(f.rt.stop_reason()=="Lightweight mutex contention requires scheduler" && f.state()==before && f.cpu.gpr==cpu.gpr,"ordinary contention must refuse without fake acquisition");
    }
    {
        Fixture f;check(f.create(0)==0,"ordinary timed fixture creation");
        f.cpu.gpr[4]=f.area;f.cpu.gpr[5]=1;f.cpu.gpr[6]=f.name;const auto before=f.state();const auto cpu=f.cpu;
        f.rt.invoke_import("Kernel_Library",0xbea46419,f.cpu);
        check(f.rt.stop_reason()=="Unsupported lightweight mutex timeout" && f.state()==before && f.cpu.gpr==cpu.gpr,"ordinary timed lock must refuse unchanged");
    }
    std::cout << "Lightweight mutex ownership, recursion, errors, guards, isolation and explicit unsupported-path tests passed\n";
}
