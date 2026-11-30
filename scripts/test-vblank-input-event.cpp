#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::ControllerConfigServices config;
    ff4::ControllerSamples samples{config.state,{0,128,128},33367};ff4::ControllerSamplingClock clock{samples,33367};
    bool irq=true;unsigned callbacks=0;
    Fixture(){
        threads.virtual_us=33367;threads.allow_wait_switches=true;threads.allow_idle_delay=true;threads.allow_idle_vblank=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto uid){return callbacks==uid;};threads.bind_vblank(rt);
        for(const auto uid:{0x100u,0x102u,0x109u}){
            ff4::DormantThread thread{"vblank-input",0x08810000+(uid-0x100)*0x100,0x20,0,0,0x09e00000+(uid-0x100)*0x1000,0x1000};
            thread.started=true;thread.running=uid==0x100;thread.context.pc=thread.entry;thread.context.gpr[31]=thread.entry+4;
            thread.context.gpr[29]=thread.stack_base+0xf00;thread.context.set_fpr_bits(3,0x7fc12345);
            if(uid!=0x100){thread.delay_until=uid==0x102?41684:50050;thread.timer_order=uid==0x102?1:2;thread.vblank_wait=uid==0x109;}
            threads.threads.emplace(uid,thread);
        }
        threads.timer_serial=2;rt.cpu()=threads.threads.at(0x100).context;
        rt.invoke_import("sceDisplay",0x46f186c3,rt.cpu());
        check(rt.stop_reason()=="Idle vblank wait pending" && threads.pending_idle_delay && threads.pending_idle_delay->vblank &&
            threads.pending_idle_delay->deadline==50050,"stage actual idle vblank");
    }
    void sample(bool refused=false,std::optional<std::uint64_t> other=50050){
        const auto cpu=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto pending=*threads.pending_idle_delay;
        const auto count=samples.unread();const auto deadline=clock.next_deadline();std::map<unsigned,psprecomp::AllegrexContext> contexts;
        for(const auto &[uid,t]:threads.threads)contexts[uid]=t.context;
        check(clock.sample_idle_at_boundary(rt,threads,{0x4000,9,240},other)!=refused,"vblank sample acceptance");
        check(threads.virtual_us==(refused?33367u:34185u) && samples.unread()==count+unsigned(!refused) &&
            clock.next_deadline()==(refused?deadline:std::optional<std::uint64_t>{50868}) &&
            ff4::ThreadServices::same_context(rt.cpu(),cpu) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            threads.pending_idle_delay->from==pending.from && threads.pending_idle_delay->deadline==pending.deadline &&
            threads.pending_idle_delay->order==pending.order && threads.pending_idle_delay->vblank==pending.vblank &&
            threads.timer_serial==2 && !threads.vblank_waits && !threads.expired_vblank_waits && !threads.delays && !threads.expired_delays &&
            !threads.idle_resumes && !threads.pending_handoff && threads.ready_queue.empty(),"sample preserves CPU/RAM/VRAM/wait and timer accounting");
        for(const auto &[uid,t]:threads.threads)check(ff4::ThreadServices::same_context(t.context,contexts.at(uid)),"all contexts preserved by input event");
    }
};
int main(){try{
    {Fixture f;check(!f.threads.resume_idle_at_next_timer(f.rt,f.clock.next_deadline()),"earlier input prevents timer jump");f.sample();
        auto packet=f.samples.prepare(8,false);check(packet && packet->samples().size()==2 && packet->samples().back().timestamp==34185 &&
            packet->samples().back().buttons==0x4000 && packet->samples().back().x==128 && packet->samples().back().y==128,"supplied button sample retained with configured digital axes");
        const auto module=f.threads.threads.at(0x102).context;const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads,50050);
        check(event && event->to==0x102 && event->from==0x100 && event->wait==ff4::ThreadServices::WaitKind::vblank && event->deadline==50050 &&
            f.threads.virtual_us==41684 && f.threads.threads.at(0x100).delay_until==50050 && f.threads.threads.at(0x100).vblank_wait &&
            f.threads.threads.at(0x109).delay_until==50050 && f.threads.threads.at(0x109).vblank_wait &&
            f.threads.vblank_waits==1 && !f.threads.expired_vblank_waits && !f.threads.delays && f.threads.expired_delays==1 &&
            f.threads.timer_serial==3 && ff4::ThreadServices::same_context(f.rt.cpu(),module),"module timer wins after sample; both vblank waits remain parked");}
    for(unsigned fault=0;fault<14;++fault){Fixture f;std::optional<std::uint64_t> other=50050;
        if(fault==0)f.threads.allow_idle_vblank=false;
        if(fault==1)f.threads.allow_idle_delay=false;
        if(fault==2)f.threads.pending_idle_delay->vblank=false;
        if(fault==3)f.threads.pending_idle_delay->deadline=50051;
        if(fault==4)f.threads.threads.at(0x102).delay_until=34185;
        if(fault==5)other=34185;
        if(fault==6)other=34184;
        if(fault==7)f.irq=false;
        if(fault==8)f.callbacks=0x109;
        if(fault==9)f.rt.cpu().set_gpr(3,1);
        if(fault==10)f.rt.stop("Idle delay pending");
        if(fault==11)f.threads.pending_idle_delay->order=2;
        if(fault==12)f.threads.allow_multiple_timers=false;
        if(fault==13){auto reader=ff4::DormantThread{"reader",0x08814000,0x18,0,0,0x09e14000,0x1000};
            reader.started=true;reader.waiting_controller=true;f.threads.threads.emplace(0x10a,reader);}
        f.sample(true,other);
    }
    std::cout<<"Vblank input: real idle wait, exact earlier sample, retained vblank kind/accounting, following module timer and14 atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
