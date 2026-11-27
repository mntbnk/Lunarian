#include "display-mode-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::DisplayModeServices display;bool irq=true;unsigned callback=0;
    Fixture(bool peers=false){
        threads.virtual_us=16684;threads.allow_wait_switches=true;threads.allow_idle_delay=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto id){return id==callback;};
        ff4::DormantThread owner{"display-fixture",0x08810000,0x30,0,0,0x09e00000,0x1000};
        owner.started=true;owner.running=true;owner.context.pc=0x08810000;owner.context.gpr[31]=0x08810004;owner.context.gpr[29]=0x09e00f00;
        owner.context.set_fpr_bits(7,0x7fc12345);owner.context.vfpu[19]=std::bit_cast<float>(0x7fc54321u);
        threads.threads.emplace(0x109,owner);rt.cpu()=owner.context;
        if(peers){unsigned i=0;for(auto deadline:{16800ull,17684ull,41684ull}){auto peer=owner;peer.name="timer-peer";peer.running=false;peer.priority=0x20;
            peer.context.pc=0x08820000+4*i;peer.delay_until=deadline;peer.timer_order=++i;threads.threads.emplace(0x100+i,peer);}
            threads.timer_serial=i;
        }
        display.bind(rt,threads);rt.cpu().set_gpr(4,0);rt.cpu().set_gpr(5,480);rt.cpu().set_gpr(6,272);
        rt.memory().store32(0x04000000,0xaabbccdd);
    }
    void call(bool refused=false){
        const auto before=rt.cpu();auto expected=before;
        if(!refused){expected.set_gpr(2,0);expected.pc=before.gpr[31];}
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto saved=threads.threads.at(0x109).context;
        rt.invoke_import("sceDisplay",0x0e20f177,rt.cpu());
        check(rt.stopped() && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.virtual_us==16684,"display request full CPU/RAM/VRAM and no time jump");
        if(refused)check(!display.state->mode && !display.state->pending && !threads.pending_idle_delay && ff4::ThreadServices::same_context(saved,threads.threads.at(0x109).context),"display refusal atomic");
        else check(rt.stop_reason()=="Idle delay pending" && display.state->mode==ff4::DisplayModeServices::Mode{0,480,272} &&
            display.state->pending==ff4::DisplayModeServices::Wait{0x109,before.gpr[31],33367} && threads.pending_idle_delay->deadline==33367 &&
            ff4::ThreadServices::same_context(rt.cpu(),threads.threads.at(0x109).context),"retained mode and exact next-vblank continuation");
    }
};
int main(){try{
    Fixture earlier(true);earlier.call();check(!earlier.display.complete(earlier.threads,earlier.rt.cpu()),"cannot complete before vblank");
    const auto cpu=earlier.rt.cpu();
    check(!earlier.threads.resume_idle_at_next_timer(earlier.rt,16700) && earlier.threads.virtual_us==16684 && ff4::ThreadServices::same_context(cpu,earlier.rt.cpu()),"external event cannot be skipped");
    const auto event=earlier.threads.resume_idle_at_next_timer(earlier.rt,17502);
    check(event && event->to==0x101 && earlier.threads.virtual_us==16800 && earlier.threads.threads.at(0x109).delay_until==33367 && !earlier.display.complete(earlier.threads,earlier.rt.cpu()),"earlier audio-shaped timer selected before input/vblank");
    Fixture idle;idle.call();check(idle.threads.resume_idle_at_next_timer(idle.rt).has_value() && idle.threads.virtual_us==33367 &&
        idle.display.complete(idle.threads,idle.rt.cpu()) && !idle.display.state->pending && idle.display.state->completions==1,"real timer selects owner and completes once");
    check(!idle.display.complete(idle.threads,idle.rt.cpu()),"no duplicate completion");
    for(unsigned test=0;test<6;++test){Fixture bad(true);
        if(test==0)bad.threads.threads.at(0x101).delay_until=16684;
        if(test==1)bad.threads.threads.at(0x101).timer_order=0;
        if(test==2)bad.threads.threads.at(0x102).timer_order=1;
        if(test==3)bad.threads.threads.at(0x101).ready=true;
        if(test==4)bad.threads.allow_multiple_timers=false;
        if(test==5)bad.callback=0x101;
        bad.call(true);
    }
    for(unsigned test=0;test<7;++test){Fixture bad;
        if(test==0)bad.rt.cpu().set_gpr(4,1);
        if(test==1)bad.rt.cpu().set_gpr(5,640);
        if(test==2)bad.irq=false;
        if(test==3)bad.callback=0x109;
        if(test==4)bad.threads.allow_idle_delay=false;
        if(test==5)bad.threads.timer_serial=UINT64_MAX;
        if(test==6)bad.rt.cpu().set_gpr(31,0);
        bad.call(true);
    }
    std::cout<<"Display mode: retained LCD state, exact vblank wait/resume, earlier timer and external-event ordering, single completion, full CPU/RAM/VRAM and atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
