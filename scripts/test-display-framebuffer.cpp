#include "display-framebuffer-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::DisplayModeServices mode;
    ff4::DisplayFramebufferServices service{mode.state};bool irq=true;
    Fixture(){
        mode.state->mode=ff4::DisplayModeServices::Mode{0,480,272};threads.virtual_us=33367;threads.can_handoff=[this]{return irq;};
        ff4::DormantThread owner{"framebuffer",0x08810000,0x20,0,0,0x09e00000,0x1000};owner.started=true;owner.running=true;
        owner.context.pc=owner.entry;owner.context.gpr[31]=owner.entry+4;owner.context.gpr[29]=0x09e00f00;threads.threads.emplace(0x109,owner);rt.cpu()=owner.context;
        rt.cpu().set_gpr(2,0xfeed);rt.cpu().set_gpr(4,0x04088000);rt.cpu().set_gpr(5,512);rt.cpu().set_gpr(6,3);rt.cpu().set_gpr(7,1);
        rt.cpu().set_fpr_bits(3,0x7fc12345);rt.memory().store32(0x04088000,0x12345678);service.bind(rt,threads);
    }
    void call(bool refused=false){
        auto expected=rt.cpu();if(!refused)expected.set_gpr(2,0);const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();
        const auto current=service.state->current;const auto pending=service.state->pending;
        const auto requests=service.state->requests,latches=service.state->latches,failures=service.state->refused;
        rt.invoke_import("sceDisplay",0x289d82fe,rt.cpu());
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            service.state->current==current && service.state->latches==latches && threads.virtual_us==33367,"framebuffer exact CPU/RAM/VRAM and no implicit wait/latch");
        if(refused)check(service.state->pending==pending && service.state->requests==requests && service.state->refused==failures+1,"framebuffer refusal atomic");
        else check(service.state->pending && service.state->pending->deadline==50050 && service.state->requests==requests+1 && service.state->refused==failures,"real deferred request retained");
    }
};
int main(){try{
    {Fixture f;f.call();check(!f.service.state->current && f.service.state->pending->buffer==ff4::DisplayFramebufferServices::Buffer{0x04088000,512,3},"not visible before latch");
        f.rt.cpu().set_gpr(4,0x44000000);f.call();check(f.service.state->pending->buffer.address==0x44000000,"same-vblank replacement retains alias");
        f.rt.stop("Framebuffer boundary fixture");const auto cpu=f.rt.cpu();const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
        check(!f.service.latch_at_boundary(f.rt,f.threads),"early latch refused");f.threads.virtual_us=50051;check(!f.service.latch_at_boundary(f.rt,f.threads),"late latch refused");
        f.threads.virtual_us=50050;check(f.service.latch_at_boundary(f.rt,f.threads) && !f.service.state->pending && f.service.state->current->address==0x44000000 &&
            f.service.state->latches==1 && ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram &&
            !f.service.latch_at_boundary(f.rt,f.threads),"exact host-state latch once without CPU or pixels being manufactured");}
    {Fixture f;f.irq=false;f.call();check(!f.rt.stopped() && f.service.state->pending && f.service.state->requests==1,"non-blocking framebuffer accepts suspended interrupts");}
    {Fixture f;f.service.state->pending=ff4::DisplayFramebufferServices::Pending{{0x04000000,512,3},{0,480,272},33367};
        f.rt.cpu().set_gpr(4,0x04088000);f.rt.invoke_import("sceDisplay",0x289d82fe,f.rt.cpu());
        check(!f.rt.stopped() && f.service.state->current==ff4::DisplayFramebufferServices::Buffer{0x04000000,512,3} &&
              f.service.state->latches==1 && f.service.state->pending && f.service.state->pending->buffer.address==0x04088000 &&
              f.service.state->pending->deadline==50050,"overdue pending framebuffer auto-latches on next request");}
    for(unsigned test=0;test<12;++test){Fixture f;
        if(test==0)f.mode.state->mode.reset();
        if(test==1)f.mode.state->pending=ff4::DisplayModeServices::Wait{0x109,0x08810004,50050};
        if(test==2)f.threads.pending_handoff=ff4::ThreadServices::Handoff{0x109,0x100};
        if(test==3)f.rt.cpu().gpr[31]=0;
        if(test==4)f.rt.cpu().gpr[4]=0;
        if(test==5)f.rt.cpu().gpr[4]=0x04088001;
        if(test==6)f.rt.cpu().gpr[4]=0x041ffff0;
        if(test==7)f.rt.cpu().gpr[4]=0x08888000;
        if(test==8)f.rt.cpu().gpr[5]=448;
        if(test==9)f.rt.cpu().gpr[5]=513;
        if(test==10)f.rt.cpu().gpr[6]=0;
        if(test==11)f.rt.cpu().gpr[7]=0;
        f.call(true);
    }
    // Two real timer waiters at the framebuffer deadline, loader waiting later.
    for(unsigned test=0;test<9;++test){Fixture f;f.call();f.threads.virtual_us=41684;
        f.threads.allow_idle_delay=true;f.threads.allow_wait_switches=true;f.threads.allow_multiple_timers=true;
        f.threads.has_pending_callbacks=[](auto){return false;};f.threads.timer_serial=2;
        for(const auto uid:{0x100u,0x102u}){ff4::DormantThread t{"latch-waiter",0x08820000+(uid-0x100)*0x100,uid==0x102?0x10u:0x20u,0,0,0x09d00000+(uid-0x100)*0x1000,0x1000};
            t.started=true;t.context.pc=t.entry;t.context.gpr[31]=t.entry+4;t.context.gpr[29]=t.stack_base+0xf00;
            t.delay_until=50050;t.vblank_wait=true;t.timer_order=uid==0x100?1:2;f.threads.threads.emplace(uid,t);}
        check(f.threads.request_idle_timed_result(f.rt,f.rt.cpu(),25000,0),"stage actual loader idle wait");
        std::optional<std::uint64_t> external=50868;
        if(test==1)external=50050;
        if(test==2)external=50049;
        if(test==3)f.threads.threads.at(0x100).delay_until=45000;
        if(test==4)f.irq=false;
        if(test==5)f.mode.state->mode=ff4::DisplayModeServices::Mode{0,480,270};
        if(test==6)f.threads.has_pending_callbacks=[](auto){return true;};
        if(test==7)f.threads.pending_idle_delay->order=2;
        if(test==8)f.rt.stop("Unknown boundary");
        const auto cpu=f.rt.cpu();const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
        const auto pending=f.service.state->pending;const auto loader=f.threads.pending_idle_delay;
        const auto selected=f.threads.threads.at(0x102).context;
        const auto event=f.service.resume_idle_at_latch(f.rt,f.threads,external);
        check(f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"latch does not manufacture pixels or guest stores");
        if(test==0)check(event && event->from==0x109 && event->to==0x102 && event->deadline==66684 &&
            event->wait==ff4::ThreadServices::WaitKind::delay && f.threads.virtual_us==50050 &&
            ff4::ThreadServices::same_context(f.rt.cpu(),selected) && f.threads.threads.at(0x109).delay_until==66684 &&
            f.threads.ready_queue==std::deque<unsigned>{0x100} && f.threads.expired_vblank_waits==2 && f.threads.delays==1 &&
            f.threads.timer_serial==3 && !f.service.state->pending && f.service.state->current==pending->buffer &&
            f.service.state->latches==1 && !f.service.resume_idle_at_latch(f.rt,f.threads,external),"exact one-time latch and actual priority/FIFO timer selection");
        else check(!event && f.threads.virtual_us==41684 && ff4::ThreadServices::same_context(f.rt.cpu(),cpu) &&
            f.service.state->pending==pending && !f.service.state->current && !f.service.state->latches &&
            f.threads.pending_idle_delay && f.threads.pending_idle_delay->deadline==loader->deadline &&
            f.threads.pending_idle_delay->order==loader->order && f.threads.timer_serial==2 && !f.threads.delays &&
            !f.threads.expired_vblank_waits && f.threads.ready_queue.empty(),"joint latch refusal leaves buffer/time/CPU/waits unpublished");
    }
    std::cout<<"Deferred framebuffer: actual pending state, replacement/alias, no immediate visibility, exact latch, CPU/RAM/VRAM preservation and 13 atomic refusals passed\n";
    std::cout<<"Joint vblank framebuffer latch: actual idle timer commit, priority/FIFO selection, preserved pixels and8 atomic refusal cases passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
