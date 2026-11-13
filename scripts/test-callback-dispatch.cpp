#include "callback-dispatch.hpp"
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
struct Fixture {
    psprecomp::Runtime rt;
    ff4::ThreadServices threads;
    ff4::CallbackServices callbacks;
    ff4::CallbackDispatch dispatch;
    Fixture() {
        auto t=ff4::DormantThread{"owner",0x08810000,0x20,0,0,0x09e00000,0x1000};
        t.running=true; t.started=true; threads.threads.emplace(0x100,t);
        threads.can_handoff=[]{return true;}; callbacks.current_thread=[]{return 0x100;};
        callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"test",0x08810000,0x100,0x1234,2,0x5678});
        callbacks.owned[0x100]={0x3000};
        auto &cpu=rt.cpu(); cpu.gpr[29]=0x09e00f00; cpu.pc=0x08820000;
        cpu.hi=17; cpu.lo=19; cpu.gpr[16]=0x87654321; cpu.set_fpr_bits(0,0x7fc12345);
        cpu.vfpu[0]=std::bit_cast<float>(0x7fc12345u);
        psprecomp::set_runtime_thread_identity(0x100,"owner"); dispatch.bind_return(rt);
        rt.register_function(0x08810000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            check(cpu.gpr[4]==2 && cpu.gpr[5]==0x5678 && cpu.gpr[6]==0x1234,"callback arguments");
            cpu.gpr[16]=0; cpu.hi=0; cpu.lo=0; cpu.fcr31=0xffffffff;
            cpu.set_fpr_bits(0,0); cpu.vfpu[0]=0; cpu.vfpu_ctrl[0]=0;
            cpu.set_gpr(2,0); cpu.pc=cpu.gpr[31];
        },"fixture");
        rt.stop("fixture boundary");
    }
    bool begin() { return dispatch.begin(rt,callbacks,threads,0x3000,"fixture boundary"); }
};
int main() {
    {
        Fixture f; const auto saved=f.rt.cpu();
        check(f.begin() && f.callbacks.objects.at(0x3000).notify_count==0,"in-flight transfer");
        check(f.callbacks.queue_notification(f.rt,0x3000,0x99),"renotify");
        f.rt.run(f.rt.cpu().pc,10);
        check(f.dispatch.finish(f.rt,f.threads) && ff4::ThreadServices::same_context(saved,f.rt.cpu()),"complete CPU restoration including NaNs");
        check(f.callbacks.objects.at(0x3000).notify_count==1 &&
              f.callbacks.objects.at(0x3000).notify_argument==0x99 && f.dispatch.completed==1 && !f.dispatch.active,
              "new notification survives return");
    }
    for (unsigned fault=0;fault<8;++fault) {
        Fixture f;
        if (fault==0) f.callbacks.objects.at(0x3000).owner=0x101;
        if (fault==1) f.callbacks.objects.at(0x3000).entry=0x08830000;
        if (fault==2) f.rt.cpu().gpr[29]=0x09e00080;
        if (fault==3) f.threads.can_handoff=[]{return false;};
        if (fault==4) f.rt.stop("unexpected unsupported import");
        if (fault==5) psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        if (fault==6) f.threads.pending_handoff=ff4::ThreadServices::Handoff{0x100,0x101};
        if (fault==7) f.callbacks.owned.clear();
        const auto before=f.rt.cpu();
        check(!f.begin() && f.callbacks.objects.at(0x3000).notify_count==2 &&
              !f.dispatch.active && ff4::ThreadServices::same_context(before,f.rt.cpu()),"refusal must preserve notification/context");
    }
    {
        Fixture f; check(f.begin(),"begin for nesting refusal");
        check(!f.begin() && f.dispatch.active && f.dispatch.completed==0,"nested dispatch refused");
    }
    {
        Fixture f;
        f.rt.register_function(0x08810000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            rt.invoke_import("UnimplementedCallbackService",0x123,cpu);
        },"unsupported_body_fixture");
        check(f.begin(),"begin actual unsupported-body test");
        f.rt.run(f.rt.cpu().pc,10);
        const auto reason=f.rt.stop_reason(); const auto stopped=f.rt.cpu();
        check(reason.find("Missing HLE import")!=std::string::npos &&
              !f.dispatch.finish(f.rt,f.threads) && f.rt.stop_reason()==reason &&
              ff4::ThreadServices::same_context(stopped,f.rt.cpu()) && f.dispatch.active &&
              f.dispatch.active->count==2 && f.dispatch.completed==0,"actual unsupported import preserves in-flight evidence");
    }
    for (unsigned fault=0;fault<4;++fault) {
        Fixture f; check(f.begin(),"begin failure fixture");
        f.rt.run(f.rt.cpu().pc,10);
        if (fault==0) f.rt.stop("unsupported body import");
        if (fault==1) f.rt.cpu().gpr[2]=1;
        if (fault==2) f.rt.cpu().gpr[29]-=16;
        if (fault==3) psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        const auto before=f.rt.cpu();
        check(!f.dispatch.finish(f.rt,f.threads) && f.dispatch.active && f.dispatch.completed==0 &&
              ff4::ThreadServices::same_context(before,f.rt.cpu()),"failed body/return must remain in-flight without invented continuation");
        if (fault==0) check(f.rt.stop_reason()=="unsupported body import","preserve original failure evidence");
    }
    std::cout << "Callback arguments, notification transfer/renotify, full CPU restoration and boundary/owner/stack/lifecycle refusal tests passed\n";
}
