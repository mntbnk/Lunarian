#include "system-callback-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
struct Fixture {
    ff4::CallbackServices callbacks;
    ff4::VersionServices versions;
    ff4::SystemCallbackServices system{callbacks,versions,true,true,100};
    psprecomp::Runtime rt;
    psprecomp::AllegrexContext cpu{};
    Fixture() {
        callbacks.current_thread=[]{return 0x100u;}; callbacks.bind(rt); versions.bind(rt); system.bind(rt);
        rt.memory().store32(0x08810000,0x00636261);
        cpu.gpr[4]=0x06030510; rt.invoke_import("SysMemUserForUser",0x1b4217bc,cpu);
        cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x08820000; cpu.gpr[6]=0x1234;
        rt.invoke_import("ThreadManForUser",0xe81caf8f,cpu);
        check(cpu.gpr[2]==0x3000,"fixture callback");
    }
    std::uint32_t exit(std::uint32_t id) {
        cpu.gpr[4]=id; rt.invoke_import("LoadExecForUser",0x4ac57943,cpu); return cpu.gpr[2];
    }
    std::uint32_t power(std::uint32_t slot,std::uint32_t id=0x3000) {
        cpu.gpr[4]=slot; cpu.gpr[5]=id; rt.invoke_import("scePower",0x04b7766e,cpu); return cpu.gpr[2];
    }
};
int main() {
    {
        Fixture f,other; f.callbacks.queue_notification(f.rt,0x3000,7);
        check(f.exit(0x3000)==0 && f.system.exit_id==0x3000 && !other.system.exit_id,"exit registration/isolation");
        check(f.callbacks.objects.at(0x3000).notify_count==1 &&
            f.callbacks.objects.at(0x3000).notify_argument==7,"exit registration must not deliver/queue");
        check(f.exit(0x100)==0x800200d2 && f.system.exit_id==0x3000,"invalid modern SDK callback ID");
        f.versions.sdk=0x030904ff;
        check(f.exit(0x100)==0 && f.system.exit_id==0x3000,"legacy SDK invalid-ID compatibility");
        f.versions.sdk=0x03090500;
        check(f.exit(0x100)==0x800200d2 && f.system.exit_registrations==1,"SDK boundary");
        f.cpu.gpr[4]=0x08810000; f.cpu.gpr[5]=0x08820004;
        f.rt.invoke_import("ThreadManForUser",0xe81caf8f,f.cpu);
        check(f.exit(0x3001)==0 && f.system.exit_id==0x3001 && f.system.exit_registrations==2,"exit replacement");
    }
    {
        Fixture f; f.versions.sdk.reset();
        check(f.exit(0x3000)==0 && f.system.exit_id==0x3000,"valid callback is SDK independent");
        f.cpu.gpr[2]=0xfeed;
        check(f.exit(0x100)==0xfeed && f.rt.stopped() && f.system.exit_id==0x3000,"invalid ID with unknown SDK must stop");
    }
    {
        Fixture f,other;
        f.cpu.gpr[16]=0xfeed; f.cpu.gpr[6]=0x12345678;
        check(f.power(5)==0 && f.system.power_slots[5]==0x3000,"explicit power slot return");
        check(f.power(0xffffffff)==0 && f.power(0xffffffff)==1 &&
            f.system.power_slots[0]==0x3000 && f.system.power_slots[1]==0x3000,"automatic lowest slot/return");
        auto &cb=f.callbacks.objects.at(0x3000);
        check(cb.notify_count==3 && cb.notify_argument==0x10e4 && cb.owner==0x100 &&
            f.cpu.gpr[16]==0xfeed && f.cpu.gpr[6]==0x12345678,"power notification/register preservation");
        check(other.system.power_slots==std::array<std::uint32_t,16>{} &&
            other.callbacks.objects.at(0x3000).notify_count==0,"power runtime isolation");
        check(f.power(5)==0x80000020 && cb.notify_count==3,"occupied slot must not notify");
        for (unsigned i=0;i<16;++i) if (!f.system.power_slots[i]) check(f.power(i)==0,"fill slots");
        check(f.power(0xffffffff)==0x80000022 && cb.notify_count==16 &&
            f.system.power_registrations==16,"full slots must not notify");
        check(!f.rt.has_function(cb.entry),"registration must not execute callback");
    }
    for (auto slot:{0xfffffffeu,32u,0x80000000u}) {
        Fixture f; check(f.power(slot)==0x80000102 && !f.rt.stopped() &&
            f.system.power_registrations==0,"invalid power slot");
    }
    for (auto slot:{16u,31u}) {
        Fixture f; check(f.power(slot)==0x80000023 && f.system.power_registrations==0,"privileged power slot");
    }
    {
        Fixture f; check(f.power(0,0)==0x80000100 && !f.rt.stopped(),"null power callback");
        f.cpu.gpr[2]=0xfeed;
        check(f.power(0,0x100)==0xfeed && f.rt.stopped() &&
            f.system.power_slots[0]==0 && f.system.power_registrations==0,"unverified callback ID must stop");
    }
    {
        Fixture f; auto &cb=f.callbacks.objects.at(0x3000); cb.notify_count=0x7fffffff;
        f.cpu.gpr[2]=0xfeed;
        check(f.power(0)==0xfeed && f.rt.stopped() && f.system.power_slots[0]==0 &&
            f.system.power_registrations==0 && cb.notify_argument==0,"notification refusal must not take slot");
    }
    {
        Fixture f; f.system.ac_power=false; f.system.battery_exists=false; f.system.battery_percent=0;
        check(f.power(0)==0 && f.callbacks.objects.at(0x3000).notify_argument==0,"explicit alternate virtual profile");
    }
    {
        Fixture f; f.system.battery_percent=101; f.cpu.gpr[2]=0xfeed;
        check(f.power(0)==0xfeed && f.rt.stopped() && f.system.power_slots[0]==0 &&
            f.callbacks.objects.at(0x3000).notify_count==0,"invalid profile must stop");
    }
    std::cout << "Exit/power callback registration, SDK compatibility, slots, pending status and rejection tests passed\n";
}
