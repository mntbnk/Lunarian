#include "umd-activation-services.hpp"
#include <iostream>
static void check(bool b) {if (!b) throw std::runtime_error("UMD event test mismatch");}
struct Fixture {
    ff4::ThreadServices threads;ff4::CallbackServices callbacks;ff4::UmdCallbackServices registry{callbacks};
    ff4::VersionServices versions;ff4::UmdActivationServices activation{threads,callbacks,registry,versions};
    psprecomp::Runtime rt;bool irq=true,readable=true;
    Fixture() {
        threads.allow_idle_delay=true;threads.allow_wait_switches=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto id){return callbacks.pending_for(id);};
        threads.virtual_us=3990;threads.timer_serial=1;threads.bind_delay(rt);
        for(unsigned i=0;i<3;++i) {
            const auto pc=0x08820000+4096*i;
            ff4::DormantThread t{"event",pc,0x20+i,0,0,0x09e00000+4096*i,4096};
            t.started=true;t.running=i==0;t.context.pc=pc;t.context.gpr[31]=pc+4;
            t.context.set_fpr_bits(0,0x7fc01234+i);t.context.vfpu[4]=std::bit_cast<float>(0x7fc05678u+i);
            if(i==1)t.waiting_umd=0x20;
            if(i==2){t.delay_until=16684;t.vblank_wait=true;t.timer_order=1;}
            threads.threads.emplace(0x100+i,t);
        }
        callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"umd",0x08840000,0x101,0});
        callbacks.owned[0x101]={0x3000};registry.drive_callback=0x3000;
        callbacks.queue_notification(rt,0x3000,0x32);
        activation.media_present=[]{return true;};activation.readable_backend=[this]{return readable;};
        activation.activation_deadline=4000;activation.requests.push_back({0x101,1,0,0x3000,0x32,0,4000});
        rt.cpu()=threads.threads.at(0x100).context;rt.cpu().gpr[4]=100;psprecomp::set_runtime_thread_identity(0x100,"event");
        rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
    }
};
int main() {
    {
        Fixture f;const auto parked=f.rt.cpu(),disc=f.threads.threads.at(0x101).context;
        const auto event=f.activation.complete_idle_event(f.rt);
        check(event && event->from==0x100 && event->to==0x101 && event->deadline==4200 && f.threads.virtual_us==4000 &&
              f.activation.activated && !f.activation.activation_deadline && f.activation.completions==1 &&
              f.threads.current_id()==0x101 && f.threads.threads.at(0x100).delay_until==4200 &&
              f.threads.timer_serial==2 && f.threads.delays==1 && f.threads.expired_delays==0 && f.threads.expired_vblank_waits==0 &&
              f.threads.threads.at(0x102).delay_until==16684 && !f.threads.threads.at(0x101).waiting_umd &&
              ff4::ThreadServices::same_context(f.rt.cpu(),disc) && ff4::ThreadServices::same_context(f.threads.threads.at(0x100).context,parked) &&
              f.callbacks.objects.at(0x3000).notify_count==1 && f.callbacks.objects.at(0x3000).notify_argument==0x32);
        check(!f.activation.complete_idle_event(f.rt));
    }
    for(unsigned fault=0;fault<13;++fault) {
        Fixture f;const auto before=f.rt.cpu();
        switch(fault) {
            case 0:f.readable=false;break;
            case 1:f.activation.media_present=[]{return false;};break;
            case 2:f.irq=false;break;
            case 3:f.rt.stop("Unknown code");break;
            case 4:f.threads.threads.at(0x102).delay_until=4000;break;
            case 5:f.threads.pending_idle_delay->deadline=4000;break;
            case 6:f.threads.threads.at(0x101).waiting_umd=0x10;break;
            case 7:f.threads.threads.at(0x101).context.pc=0;break;
            case 8:f.activation.requests.back().deadline=4001;break;
            case 9:f.activation.readable_backend=[]()->bool{throw std::runtime_error("Backend read failed");};break;
            case 10:f.activation.requests.back().owner=0x999;break;
            case 11:f.threads.threads.at(0x102).delay_until=3995;break;
            case 12:f.threads.threads.at(0x101).context.gpr[2]=0xfeed;break;
        }
        check(!f.activation.complete_idle_event(f.rt) && !f.activation.activated && f.activation.activation_deadline==4000 &&
              f.threads.virtual_us==3990 && f.threads.current_id()==0x100 && f.threads.pending_idle_delay &&
              !f.threads.threads.at(0x100).delay_until && f.threads.timer_serial==1 &&
              ff4::ThreadServices::same_context(f.rt.cpu(),before) && f.callbacks.objects.at(0x3000).notify_count==1);
        if(fault==9)check(f.rt.stop_reason()=="Backend read failed");
    }
    std::cout << "UMD event ordering, non-CB wake, preserved notification/contexts and backend/state refusal tests passed\n";
}
