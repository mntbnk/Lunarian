#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;bool irq=true;unsigned callback=0;
    std::shared_ptr<ff4::ControllerConfigServices::State> config=std::make_shared<ff4::ControllerConfigServices::State>();
    ff4::ControllerSamples samples{config,{0,128,128},0};ff4::ControllerSamplingClock clock{samples,0};
    Fixture(){
        config->mode=1;threads.virtual_us=16800;threads.allow_wait_switches=true;threads.allow_idle_semaphore=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto id){return id==callback;};
        ff4::DormantThread owner{"semaphore-input",0x08810000,0x10,0,0,0x09e00000,0x1000};owner.started=true;owner.running=true;
        owner.context.pc=0x08810000;owner.context.gpr[31]=0x08810004;owner.context.gpr[29]=0x09e00f00;owner.context.set_fpr_bits(3,0x7fc12345);
        threads.threads.emplace(0x106,owner);rt.cpu()=owner.context;
        unsigned order=0;for(auto [id,deadline]:{std::pair{0x100u,17684ull},{0x109u,33367ull}}){auto peer=owner;peer.running=false;
            peer.context.pc+=0x1000*(order+1);peer.delay_until=deadline;peer.timer_order=++order;threads.threads.emplace(id,peer);}
        threads.timer_serial=order;check(samples.commit(*samples.prepare(1,false)),"explicit initialization record consumed");
        check(threads.request_wait(rt,rt.cpu(),ff4::ThreadServices::WaitKind::semaphore,0x4000),"stage opaque scheduler resource wait");
        rt.memory().store32(0x04000000,0x12345678);
    }
    void sample(bool refused=false,std::optional<std::uint64_t> other={}){
        const auto cpu=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto pending=threads.pending_idle_semaphore;
        check(clock.sample_idle_at_boundary(rt,threads,{0x4000,10,240},other)!=refused,"sample accepted/refused");
        check(ff4::ThreadServices::same_context(cpu,rt.cpu()) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            threads.pending_idle_semaphore==pending && threads.timer_serial==2,"sample preserves staged wait/CPU/RAM/VRAM/timer order");
        check(threads.virtual_us==(refused?16800:17502) && clock.next_deadline()==(refused?17502:34185) && samples.unread()==unsigned(!refused),"one exact sample/time or atomic refusal");
    }
};
int main(){try{
    Fixture f;f.sample();const auto transfer=f.samples.prepare(1,false);const auto &sample=transfer->samples()[0];
    check(sample.timestamp==17502 && sample.buttons==0x4000 && sample.x==10 && sample.y==240,"exact supplied input record");
    const auto next=f.threads.threads.at(0x100).context;const auto event=f.threads.resume_idle_at_next_timer(f.rt,f.clock.next_deadline());
    check(event && event->to==0x100 && event->wait==ff4::ThreadServices::WaitKind::semaphore && f.threads.virtual_us==17684 &&
        f.threads.threads.at(0x106).waiting_semaphore==0x4000 && f.threads.threads.at(0x109).delay_until==33367 &&
        ff4::ThreadServices::same_context(next,f.rt.cpu()) && f.samples.unread()==1,"input precedes real timer selection; packet not consumed for game");
    for(unsigned test=0;test<10;++test){Fixture bad;std::optional<std::uint64_t> other;
        if(test==0)bad.threads.threads.at(0x100).delay_until=17501;
        if(test==1)bad.threads.threads.at(0x100).delay_until=17502;
        if(test==2)other=17502;
        if(test==3)bad.irq=false;
        if(test==4)bad.callback=0x100;
        if(test==5)bad.config->cycle=5555;
        if(test==6)bad.rt.cpu().set_gpr(3,1);
        if(test==7)bad.threads.pending_idle_semaphore->resource=0;
        if(test==8)bad.threads.allow_idle_semaphore=false;
        if(test==9)bad.threads.pending_idle_delay=ff4::ThreadServices::IdleDelay{0x106,33367,3};
        bad.sample(true,other);
    }
    std::cout<<"Semaphore idle input event: exact supplied packet/time, preserved wait and full CPU/RAM/VRAM, input-before-timer ordering and ten atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
