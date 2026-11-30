#include "umd-activation-services.hpp"
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
struct Fixture {
    ff4::ThreadServices threads;
    ff4::CallbackServices callbacks;
    ff4::UmdCallbackServices registry{callbacks};
    ff4::VersionServices versions;
    ff4::UmdActivationServices activation{threads,callbacks,registry,versions};
    psprecomp::Runtime rt;
    Fixture() {
        auto t=ff4::DormantThread{"owner",0x08820000,0x21,0,0,0x09e00000,0x1000};
        t.running=true; t.started=true; threads.threads.emplace(0x100,t);
        psprecomp::set_runtime_thread_identity(0x100,"owner");
        callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"umd",0x08830000,0x100,0});
        callbacks.owned[0x100]={0x3000}; registry.drive_callback=0x3000; versions.sdk=0x06030510;
        activation.media_present=[]{return true;}; activation.bind(rt);
        for (unsigned i=0;i<7;++i) rt.memory().store8(0x08810000+i,"disc0:"[i]);
        rt.cpu().gpr[4]=1; rt.cpu().gpr[5]=0x08810000; rt.cpu().gpr[2]=0xfeed;
        rt.cpu().set_fpr_bits(0,0x7fc12345); ff4::initialize_vfpu_thread(rt.cpu());
    }
    void call() { rt.invoke_import("sceUmdUser",0xc6183d47,rt.cpu()); }
};
int main() {
    {
        Fixture f; auto expected=f.rt.cpu(); expected.gpr[2]=0; f.call();
        check(!f.rt.stopped() && ff4::ThreadServices::same_context(expected,f.rt.cpu()) &&
              f.activation.requests.size()==1 && f.activation.activation_deadline==4000 && !f.activation.activated &&
              f.callbacks.objects.at(0x3000).notify_count==1 && f.callbacks.objects.at(0x3000).notify_argument==0x32 &&
              f.threads.virtual_us==0 && !f.threads.pending_handoff,"accepted request queues notification and future completion only");
        f.threads.virtual_us=123; f.call();
        check(f.activation.activation_deadline==4123 && f.activation.requests.size()==2 &&
              f.callbacks.objects.at(0x3000).notify_count==2 && !f.activation.activated,"repeated request reschedules without completing");
    }
    {
        Fixture f; f.versions.sdk=0; f.call();
        check(f.callbacks.objects.at(0x3000).notify_argument==0x22,"SDK zero notification flags");
    }
    {
        Fixture f; f.registry.drive_callback.reset(); f.call();
        check(!f.rt.stopped() && f.activation.activation_deadline==4000 &&
              f.callbacks.objects.at(0x3000).notify_count==0,"activation without registered callback");
    }
    for (unsigned fault=0;fault<19;++fault) {
        Fixture f;
        if (fault==0) f.rt.cpu().gpr[4]=0;
        if (fault==1) f.rt.cpu().gpr[4]=3;
        if (fault==2) f.rt.cpu().gpr[5]=0;
        if (fault==3) f.rt.cpu().gpr[5]=0x88810000;
        if (fault==4) f.rt.memory().store8(0x08810000,'x');
        if (fault==5) f.rt.cpu().gpr[5]=0x0a000000;
        if (fault==6) f.rt.cpu().gpr[4]=2;
        if (fault==7) f.versions.sdk.reset();
        if (fault==8) f.activation.media_present=[]{return false;};
        if (fault==9) f.activation.media_present=[]{throw std::runtime_error("Backing image failed"); return true;};
        if (fault==10) f.registry.drive_callback=0x3001;
        if (fault==11) f.callbacks.objects.at(0x3000).notify_count=0x7fffffff;
        if (fault==12) f.threads.virtual_us=UINT64_MAX-3999;
        if (fault==13) f.activation.requests.resize(64);
        if (fault==14) psprecomp::set_runtime_thread_identity(0x101,"wrong owner");
        if (fault==15) f.threads.pending_handoff=ff4::ThreadServices::Handoff{0x100,0x101};
        if (fault==16) f.threads.threads.at(0x100).running=false;
        if (fault==17) f.threads.threads.at(0x100).started=false;
        if (fault==18) f.activation.media_present={};
        const auto before=f.rt.cpu(); const auto count=f.callbacks.objects.at(0x3000).notify_count;
        const auto records=f.activation.requests.size(); const auto time=f.threads.virtual_us;
        f.call(); auto expected=before;
        if (fault<5) { expected.gpr[2]=0x80010016; check(!f.rt.stopped(),"invalid argument result"); }
        else check(f.rt.stopped(),"unsupported request must stop");
        check(ff4::ThreadServices::same_context(expected,f.rt.cpu()) &&
              f.callbacks.objects.at(0x3000).notify_count==count &&
              f.callbacks.objects.at(0x3000).notify_argument==0 && !f.activation.activation_deadline &&
              f.activation.requests.size()==records && !f.activation.activated && f.threads.virtual_us==time,
              "failure must preserve notifications/context/request/deadline state");
        if (fault==9) check(f.rt.stop_reason()=="Backing image failed","preserve actual backend failure");
    }
    {
        Fixture f; f.activation.activated=true;
        const auto before=f.rt.cpu(); const auto count=f.callbacks.objects.at(0x3000).notify_count;
        f.call();
        check(f.rt.stopped() && f.rt.stop_reason()=="UMD activation already completed" &&
              ff4::ThreadServices::same_context(before,f.rt.cpu()) &&
              f.callbacks.objects.at(0x3000).notify_count==count &&
              !f.activation.activation_deadline && f.activation.requests.empty(),
              "post-completion activation stops without queueing uncompletable deadline");
    }
    {
        Fixture f; const unsigned near_end=0x09fffffb;
        const char short_name[]="ms0:";
        for (unsigned i=0;i<5;++i) f.rt.memory().store8(near_end+i,static_cast<unsigned char>(short_name[i]));
        f.rt.cpu().gpr[5]=near_end; f.call();
        check(!f.rt.stopped() && f.rt.cpu().gpr[2]==0x80010016 && f.activation.requests.empty(),
              "short non-disc0 string near end of RAM returns EINVAL instead of stopping");
    }
    std::cout << "UMD activation arguments, SDK flags, pending/rescheduled completion, notification and atomic refusal tests passed\n";
}
