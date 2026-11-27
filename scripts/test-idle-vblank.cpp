#include "thread-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;bool irq=true;unsigned callback=0;
    Fixture(){
        threads.allow_wait_switches=true;threads.allow_idle_delay=true;threads.allow_idle_vblank=true;threads.allow_multiple_timers=true;
        threads.virtual_us=18684;threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto uid){return uid==callback;};
        ff4::DormantThread owner{"vblank-owner",0x08810000,0x20,0,0,0x09e00000,0x1000};owner.started=true;owner.running=true;
        owner.context.pc=0x08810000;owner.context.gpr[31]=0x08810004;owner.context.gpr[29]=0x09e00f00;owner.context.set_gpr(2,0xfeed);
        owner.context.set_fpr_bits(4,0x7fc12345);threads.threads.emplace(0x100,owner);rt.cpu()=owner.context;
        unsigned order=0;for(auto [id,deadline]:{std::pair{0x109u,33367ull},{0x102u,41684ull}}){auto peer=owner;peer.running=false;
            peer.context.pc+=0x1000*(order+1);peer.delay_until=deadline;peer.timer_order=++order;threads.threads.emplace(id,peer);}
        auto sound=owner;sound.running=false;sound.waiting_semaphore=0x4000;threads.threads.emplace(0x106,sound);
        threads.timer_serial=order;threads.bind_vblank(rt);rt.memory().store32(0x04000000,0x12345678);
    }
    void stage(bool refused=false){
        auto expected=rt.cpu();if(!refused){expected.set_gpr(2,0);expected.pc=expected.gpr[31];}
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto serial=threads.timer_serial;
        rt.invoke_import("sceDisplay",0x46f186c3,rt.cpu());
        check(rt.stopped() && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            threads.virtual_us==18684 && threads.timer_serial==serial && !threads.delays && !threads.vblank_waits,"idle vblank stage exact CPU/RAM/VRAM/time/counters");
        if(refused)check(!threads.pending_idle_delay && !threads.pending_handoff,"idle vblank refusal atomic");
        else check(rt.stop_reason()=="Idle vblank wait pending" && threads.pending_idle_delay && threads.pending_idle_delay->vblank &&
            threads.pending_idle_delay->deadline==33367 && threads.pending_idle_delay->order==3 &&
            ff4::ThreadServices::same_context(threads.threads.at(0x100).context,expected),"real saved vblank continuation staged");
    }
};
int main(){try{
    for(bool higher_priority:{false,true}){Fixture f;if(higher_priority)f.threads.threads.at(0x100).priority=0x10;
        f.stage();const auto saved=f.rt.cpu(),display=f.threads.threads.at(0x109).context;
        const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
        check(!f.threads.resume_idle_at_next_timer(f.rt,33367) && f.threads.virtual_us==18684 && f.threads.pending_idle_delay,"equal external event cannot be skipped");
        const auto event=f.threads.resume_idle_at_next_timer(f.rt,34185);const auto selected=higher_priority?0x100u:0x109u,other=higher_priority?0x109u:0x100u;
        check(event && event->from==0x100 && event->to==selected && event->wait==ff4::ThreadServices::WaitKind::vblank && event->deadline==33367 &&
            f.threads.virtual_us==33367 && f.threads.ready_queue==std::deque<unsigned>{other} && f.threads.ready_id==other &&
            f.threads.threads.at(0x106).waiting_semaphore==0x4000 && f.threads.threads.at(0x102).delay_until==41684 &&
            ff4::ThreadServices::same_context(f.rt.cpu(),higher_priority?saved:display) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram &&
            f.threads.vblank_waits==1 && f.threads.expired_vblank_waits==1 && !f.threads.delays && f.threads.expired_delays==1 && f.threads.timer_serial==3 &&
            !f.threads.pending_idle_delay && !f.threads.threads.at(0x100).vblank_wait,"same-deadline FIFO/priority with exact contexts and separate vblank accounting");
    }
    {Fixture f;f.threads.threads.at(0x102).delay_until=25000;f.stage();auto event=f.threads.resume_idle_at_next_timer(f.rt);
        check(event && event->to==0x102 && f.threads.virtual_us==25000 && f.threads.threads.at(0x100).delay_until==33367 &&
            f.threads.threads.at(0x100).vblank_wait && f.threads.vblank_waits==1 && !f.threads.expired_vblank_waits && !f.threads.delays,"earlier timer parks actual vblank kind");}
    for(unsigned test=0;test<9;++test){Fixture f;
        if(test==0)f.threads.allow_idle_vblank=false;
        if(test==1)f.threads.allow_idle_delay=false;
        if(test==2)f.irq=false;
        if(test==3)f.callback=0x109;
        if(test==4)f.rt.cpu().gpr[31]=0;
        if(test==5)f.threads.threads.at(0x102).timer_order=1;
        if(test==6)f.threads.threads.at(0x109).delay_until=18684;
        if(test==7)f.threads.timer_serial=UINT64_MAX;
        if(test==8)f.threads.allow_multiple_timers=false;
        f.stage(true);
    }
    {Fixture f;f.stage();f.threads.allow_idle_vblank=false;check(!f.threads.resume_idle_at_next_timer(f.rt) && f.threads.virtual_us==18684,"disabled vblank policy cannot commit staged wait");}
    for(unsigned test=0;test<3;++test){Fixture f;f.stage();const auto cpu=f.rt.cpu();const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
        if(test==0)f.callback=0x106;
        if(test==1)f.threads.pending_idle_delay->deadline=33368;
        if(test==2)f.threads.threads.at(0x102).timer_order=4;
        check(!f.threads.resume_idle_at_next_timer(f.rt) && f.threads.virtual_us==18684 && f.threads.pending_idle_delay &&
            ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram &&
            !f.threads.vblank_waits && f.threads.timer_serial==2,"unsafe pending callback, altered vblank phase or future timer order refuses commit atomically");
    }
    std::cout<<"Idle vblank: exact staged return, same-deadline FIFO/priority, earlier timer park, distinct accounting, external guard, nine stage refusals and four commit refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
