#include "thread-attribute-services.hpp"
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
struct Fixture {
    ff4::ThreadServices threads;
    ff4::ThreadAttributeServices attributes{threads};
    psprecomp::Runtime rt;
    Fixture(std::uint32_t attr) {
        auto t=ff4::DormantThread{"owner",0x08810000,0x20,attr,0,0x09e00000,0x1000};
        t.started=true; t.running=true; threads.threads.emplace(0x100,t);
        attributes.bind(rt); psprecomp::set_runtime_thread_identity(0x100,"owner");
        rt.cpu().gpr[2]=0xfeed; rt.cpu().gpr[16]=0x1234;
        ff4::initialize_vfpu_thread(rt.cpu());
        rt.cpu().vfpu[17]=std::bit_cast<float>(0x7fc12345u); rt.cpu().vfpu_ctrl[3]=0x11;
        rt.memory().store32(0x08820000,0x87654321);
    }
    void call(unsigned clear,unsigned set) {
        rt.cpu().gpr[4]=clear; rt.cpu().gpr[5]=set;
        rt.invoke_import("ThreadManForUser",0xea748e31,rt.cpu());
    }
};
int main() {
    for (auto attr:{0u,0x4000u,0x80000000u,0x80004000u})
        for (auto clear:{0u,0x4000u}) for (auto set:{0u,0x4000u}) {
            Fixture f(attr); auto before=f.rt.cpu(); before.gpr[4]=clear; before.gpr[5]=set;
            const bool unchanged=((attr&~clear)|set)==attr;
            f.call(clear,set);
            if (unchanged) {
                before.set_gpr(2,0);
                check(!f.rt.stopped() && f.attributes.requests.size()==1 &&
                      f.attributes.requests[0].before==attr && f.attributes.requests[0].after==attr,
                      "accepted unchanged attributes with preserved unrelated bits");
            } else check(f.rt.stopped() && f.rt.stop_reason()=="Thread VFPU permission transition unimplemented" &&
                         f.attributes.requests.empty(),"actual permission toggle must stop");
            check(ff4::ThreadServices::same_context(before,f.rt.cpu()) && f.threads.threads.at(0x100).attributes==attr &&
                  f.rt.memory().load32(0x08820000)==0x87654321 && f.threads.virtual_us==0 &&
                  !f.threads.pending_handoff && f.threads.ready_queue.empty(),"CPU/vector/memory/scheduler preservation");
        }
    for (auto bad:{1u,0x80000000u,0xffffffffu}) {
        Fixture f(0x4000); f.threads.threads.clear(); // mask rejection precedes owner lookup
        f.call(bad,0);
        check(!f.rt.stopped() && f.rt.cpu().gpr[2]==0x80020191 && f.attributes.requests.empty(),"invalid clear mask");
        f.call(0,bad); check(f.rt.cpu().gpr[2]==0x80020191,"invalid set mask");
    }
    for (unsigned fault=0;fault<9;++fault) {
        Fixture f(0x4000);
        if (fault==0) f.threads.threads.at(0x100).running=false;
        if (fault==1) f.threads.threads.at(0x100).sleeping=true;
        if (fault==2) f.threads.threads.at(0x100).started=false;
        if (fault==3) psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        if (fault==4) f.threads.pending_handoff=ff4::ThreadServices::Handoff{0x100,0x101};
        if (fault==5) f.threads.pending_idle_sleep=0x100;
        if (fault==6) f.threads.pending_idle_delay=ff4::ThreadServices::IdleDelay{0x100,1000,1};
        if (fault==7) f.threads.pending_idle_controller=0x100;
        if (fault==8) f.threads.pending_idle_semaphore=ff4::ThreadServices::IdleSemaphore{0x100,0x4000};
        f.call(0,0x4000);
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && f.attributes.requests.empty() &&
              f.threads.threads.at(0x100).attributes==0x4000,"unknown/inconsistent owner refusal");
    }
    {
        Fixture f(0x4000); f.attributes.requests.resize(64); f.call(0,0x4000);
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && f.attributes.requests.size()==64,"bounded trace refusal");
    }
    {
        ff4::ThreadServices threads; psprecomp::Runtime rt;
        auto t=ff4::DormantThread{"owner",0x08810000,0x20,0x4000,0,0x09e00000,0x1000};
        t.started=true; t.running=true; threads.threads.emplace(0x100,t);
        std::shared_ptr<ff4::ThreadAttributeServices::State> retained;
        { ff4::ThreadAttributeServices temporary{threads}; retained=temporary.state; temporary.bind(rt); }
        psprecomp::set_runtime_thread_identity(0x100,"owner");
        rt.cpu().gpr[4]=0; rt.cpu().gpr[5]=0x4000; rt.cpu().gpr[2]=0xfeed;
        rt.invoke_import("ThreadManForUser",0xea748e31,rt.cpu());
        check(!rt.stopped() && rt.cpu().gpr[2]==0 && retained->requests.size()==1,"handler survives service object destruction");
    }
    std::cout << "Thread attribute masks, existing VFPU request, complete vector/context preservation and permission/owner/capacity refusal tests passed\n";
}
