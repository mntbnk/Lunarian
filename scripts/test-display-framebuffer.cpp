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
    for(unsigned test=0;test<13;++test){Fixture f;
        if(test==0)f.mode.state->mode.reset();
        if(test==1)f.mode.state->pending=ff4::DisplayModeServices::Wait{0x109,0x08810004,50050};
        if(test==2)f.irq=false;
        if(test==3)f.rt.cpu().gpr[31]=0;
        if(test==4)f.rt.cpu().gpr[4]=0;
        if(test==5)f.rt.cpu().gpr[4]=0x04088001;
        if(test==6)f.rt.cpu().gpr[4]=0x041ffff0;
        if(test==7)f.rt.cpu().gpr[4]=0x08888000;
        if(test==8)f.rt.cpu().gpr[5]=448;
        if(test==9)f.rt.cpu().gpr[5]=513;
        if(test==10)f.rt.cpu().gpr[6]=0;
        if(test==11)f.rt.cpu().gpr[7]=0;
        if(test==12)f.service.state->pending=ff4::DisplayFramebufferServices::Pending{{0x04000000,512,3},{0,480,272},33367};
        f.call(true);
    }
    std::cout<<"Deferred framebuffer: actual pending state, replacement/alias, no immediate visibility, exact latch, CPU/RAM/VRAM preservation and 13 atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
