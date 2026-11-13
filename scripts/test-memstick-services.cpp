#include "memstick-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
struct Fixture {
    ff4::CallbackServices callbacks;
    ff4::MemoryStickServices device{callbacks,true,true};
    psprecomp::Runtime rt;
    psprecomp::AllegrexContext cpu{};
    Fixture() {
        callbacks.current_thread=[]{return 0x100u;}; callbacks.bind(rt); device.bind(rt);
        constexpr char name[]="fatms0:";
        for (unsigned i=0;i<sizeof(name);++i) rt.memory().store8(0x08810000+i,name[i]);
        rt.memory().store32(0x08810100,0x00636261);
        cpu.gpr[4]=0x08810100; cpu.gpr[5]=0x08820000;
        rt.invoke_import("ThreadManForUser",0xe81caf8f,cpu);
        check(cpu.gpr[2]==0x3000 && !rt.stopped(),"callback fixture creation");
        rt.memory().store32(0x08810200,0x3000);
        rt.memory().store32(0x08810204,0xabcdef01);
        cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x02415821;
        cpu.gpr[6]=0x08810200; cpu.gpr[7]=4; cpu.gpr[8]=0; cpu.gpr[9]=0;
    }
    std::uint32_t call() { rt.invoke_import("IoFileMgrForUser",0x54f5fb11,cpu); return cpu.gpr[2]; }
};
int main() {
    {
        Fixture f,other; const auto before=f.cpu;
        check(f.call()==0 && !f.rt.stopped(),"registration");
        const auto &cb=f.callbacks.objects.at(0x3000);
        check(f.device.registrations==std::vector<std::uint32_t>{0x3000} && cb.notify_count==1 &&
            cb.notify_argument==1 && cb.owner==0x100 && cb.entry==0x08820000,"pending insertion notification");
        for (unsigned i=0;i<32;++i) if (i!=2) check(f.cpu.gpr[i]==before.gpr[i],"register preservation");
        check(f.rt.memory().load32(0x08810200)==0x3000 && f.rt.memory().load32(0x08810204)==0xabcdef01,"input unchanged");
        check(other.device.registrations.empty() && other.callbacks.objects.at(0x3000).notify_count==0,"runtime isolation");
        check(!f.rt.has_function(cb.entry),"registration must not translate or execute callback");
        // Multiple pending signals aggregate counts and preserve the latest arg.
        check(f.callbacks.queue_notification(f.rt,0x3000,2) && cb.notify_count==2 && cb.notify_argument==2,"aggregation/latest arg");
        f.cpu.gpr[7]=8;
        check(f.call()==0 && cb.notify_count==3 && cb.notify_argument==1 && f.device.registrations.size()==2,"duplicate registration and longer input");
        for (unsigned i=2;i<32;++i) check(f.call()==0,"registration capacity fill");
        const auto count=cb.notify_count;
        check(f.call()==0x80010016 && f.device.registrations.size()==32 && cb.notify_count==count,"registration capacity error");
    }
    {
        Fixture f; f.device.inserted=false; f.device.fat_ready=false;
        check(f.call()==0 && f.device.registrations.size()==1 &&
            f.callbacks.objects.at(0x3000).notify_count==0,"absent card must not notify");
    }
    {
        Fixture f; f.device.fat_ready=false;
        check(f.call()==0 && f.callbacks.objects.at(0x3000).notify_count==1 &&
            f.callbacks.objects.at(0x3000).notify_argument==0,"inserted but FAT not ready");
    }
    for (auto length:{0u,3u,0xffffffffu}) {
        Fixture f; f.cpu.gpr[7]=length;
        check(f.call()==0x80010016 && !f.rt.stopped() && f.device.registrations.empty() &&
            f.callbacks.objects.at(0x3000).notify_count==0,"invalid input length must not register");
    }
    {
        Fixture f; f.cpu.gpr[6]=0x09fffffe;
        check(f.call()==0x80010016 && f.device.registrations.empty(),"truncated input");
    }
    {
        Fixture f; f.rt.memory().store32(0x08810200,0x100);
        check(f.call()==0x80010016 && f.device.registrations.empty() &&
            f.callbacks.objects.at(0x3000).notify_count==0,"wrong object type/ID");
    }
    for (unsigned mode=0;mode<4;++mode) {
        Fixture f; f.cpu.gpr[2]=0xfeed;
        if (mode==0) f.cpu.gpr[5]=0x02415822; // unregister not implemented
        if (mode==1) f.cpu.gpr[8]=0x08810300;
        if (mode==2) f.rt.memory().store8(0x08810000,'x');
        if (mode==3) f.cpu.gpr[4]=0x09fffffe;
        check(f.call()==0xfeed && f.rt.stopped() && f.device.registrations.empty() &&
            f.callbacks.objects.at(0x3000).notify_count==0,"unsupported request must stop without success");
    }
    {
        Fixture f; auto &cb=f.callbacks.objects.at(0x3000); cb.notify_count=0x7fffffff; cb.notify_argument=7;
        f.cpu.gpr[2]=0xfeed;
        check(f.call()==0xfeed && f.rt.stopped() && f.device.registrations.empty() &&
            cb.notify_count==0x7fffffff && cb.notify_argument==7,"notification cap rollback");
    }
    {
        Fixture f;
        check(!f.callbacks.queue_notification(f.rt,0xdead,1) && f.rt.stopped() &&
            f.callbacks.objects.size()==1,"unknown notification target");
    }
    std::cout << "Memory Stick registration, pending signals, aggregation, isolation, guards and rejection tests passed\n";
}
