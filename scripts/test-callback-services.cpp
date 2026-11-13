#include "callback-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
struct Fixture {
    std::uint32_t owner=0x100;
    ff4::CallbackServices state;
    psprecomp::Runtime rt;
    psprecomp::AllegrexContext cpu{};
    Fixture() {
        state.current_thread=[this]{return owner;}; state.bind(rt);
        rt.memory().store32(0x08810000,0x00636261);
        cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x08820000; cpu.gpr[6]=0x12345678;
        cpu.gpr[16]=0xabcdef01;
    }
    std::uint32_t create() { rt.invoke_import("ThreadManForUser",0xe81caf8f,cpu); return cpu.gpr[2]; }
};
int main() {
    {
        Fixture f,other;
        const auto before=f.cpu;
        check(!f.rt.has_function(f.cpu.gpr[5]),"test needs untranslated entry");
        check(f.create()==0x3000 && !f.rt.stopped(),"callback creation");
        const auto &cb=f.state.objects.at(0x3000);
        check(cb.name=="abc" && cb.entry==before.gpr[5] && cb.owner==0x100 &&
            cb.common_argument==0x12345678 && cb.notify_count==0 && cb.notify_argument==0,"callback metadata");
        for (unsigned i=0;i<32;++i) if (i!=2) check(f.cpu.gpr[i]==before.gpr[i],"register preservation");
        check(!f.rt.has_function(cb.entry) && other.state.objects.empty(),"no execution/replacement or shared state");
        check(f.create()==0x3001 && f.state.owned.at(0x100)==std::vector<std::uint32_t>{0x3000,0x3001},"duplicate names/unique IDs");
        f.owner=0x101;
        check(f.create()==0x3002 && f.state.objects.at(0x3002).owner==0x101 &&
            f.state.owned.at(0x100).size()==2 && f.state.owned.at(0x101).size()==1,"per-thread ownership");
        // No silent notification success: dispatch/lifecycle services are absent.
        f.rt.invoke_import("ThreadManForUser",0xc11ba8c4,f.cpu);
        check(f.rt.stopped() && f.state.objects.at(0x3000).notify_count==0,"notification must remain unimplemented");
    }
    {
        Fixture f; f.cpu.gpr[4]=0;
        check(f.create()==0x80020001 && f.state.objects.empty() && !f.rt.stopped(),"null name error");
    }
    {
        Fixture f; f.cpu.gpr[5]=0x88820000;
        check(f.create()==0x800200d3 && f.state.objects.empty() && !f.rt.stopped(),"kernel-address entry error");
    }
    for (auto entry:{0u,0x08820001u,0x02000000u,0x0a000000u}) {
        Fixture f; f.cpu.gpr[5]=entry; f.cpu.gpr[2]=0xfeed;
        check(f.create()==0xfeed && f.rt.stopped() && f.state.objects.empty() &&
            f.state.owned.empty() && f.state.next_id==0x3000,"unsupported entry must not create/return success");
    }
    {
        Fixture f; f.owner=0; f.create();
        check(f.rt.stopped() && f.state.objects.empty() && f.state.owned.empty(),"no current owner");
    }
    {
        Fixture f; f.cpu.gpr[4]=0x09ffffff; f.rt.memory().store8(0x09ffffff,'a'); f.create();
        check(f.rt.stopped() && f.state.objects.empty(),"truncated name");
    }
    {
        Fixture f; f.cpu.gpr[4]=0x09ffffff; f.rt.memory().store8(0x09ffffff,0);
        check(f.create()==0x3000 && f.state.objects.at(0x3000).name.empty(),"terminated name at RAM edge");
    }
    {
        Fixture f;
        for (unsigned i=0;i<40;++i) f.rt.memory().store8(0x08810000+i,'x');
        check(f.create()==0x3000 && f.state.objects.at(0x3000).name==std::string(31,'x'),"name truncation");
    }
    {
        Fixture f; f.state.next_id=0x4000; f.cpu.gpr[2]=0xfeed;
        check(f.create()==0xfeed && f.rt.stopped() && f.state.objects.empty(),"diagnostic capacity must stop");
    }
    std::cout << "Callback creation metadata, ownership, IDs, guards, register preservation and no-dispatch tests passed\n";
}
