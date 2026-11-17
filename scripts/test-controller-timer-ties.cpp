#include "controller-read-services.hpp"
#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::ControllerConfigServices config;
    std::shared_ptr<ff4::ControllerSamples> samples=std::make_shared<ff4::ControllerSamples>(config.state,ff4::ControllerSamples::Input{0,128,128},16000);
    ff4::ControllerSamplingClock clock{*samples,16000};
    ff4::ControllerReadServices reads{samples,[]{return true;}};
    Fixture(unsigned child=17502,unsigned delay=2000){
        config.state->mode=1;threads.virtual_us=16000;threads.allow_idle_delay=true;threads.allow_wait_switches=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[]{return true;};threads.has_pending_callbacks=[](auto){return false;};threads.bind_delay(rt);reads.bind(rt);
        for(unsigned i=0;i<2;++i){const auto pc=0x08820000+i*0x1000;
            ff4::DormantThread t{"sample-timer-tie",pc,0x30,0,0,0x09e00000+i*0x1000,0x1000};
            t.started=true;t.running=i==0;t.context.pc=pc;t.context.gpr[31]=pc+4;t.context.gpr[29]=t.stack_base+0xe00;
            if(i){t.delay_until=child;t.timer_order=1;}
            threads.threads.emplace(0x100+i,t);
        }
        threads.timer_serial=1;rt.cpu()=threads.threads.at(0x100).context;
        psprecomp::set_runtime_thread_identity(0x100,"sample-timer-tie");
        auto seed=samples->prepare(1,false);check(samples->commit(*seed),"consume explicit seed");
        rt.cpu().gpr[4]=delay;rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
        check(rt.stop_reason()=="Idle delay pending","stage actual idle delay");
        rt.register_function(0x08821000,[](auto &runtime,auto &cpu){
            cpu.gpr[4]=0x08002000;cpu.gpr[5]=8;runtime.invoke_import("sceCtrl",0x1f803938,cpu);
            check(!runtime.stopped() && cpu.gpr[2]==1 && runtime.memory().load32(0x08002000)==17502 &&
                  runtime.memory().load32(0x08002004)==0x4000,"timer continuation did not observe same-time sample");
            runtime.stop("Timer continuation consumed sample");
        },"synthetic_timer_return");
    }
    void refusal(std::optional<std::uint64_t> other={}){
        const auto cpu=rt.cpu(),a=threads.threads.at(0x100).context,b=threads.threads.at(0x101).context;
        const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        const auto pending=*threads.pending_idle_delay;auto valid=samples->prepare(1,true);
        check(!clock.sample_idle_with_timers(rt,threads,{0x4000,7,249},other) &&
              threads.virtual_us==16000 && threads.current_id()==0x100 && !threads.delays && !threads.expired_vblank_waits &&
              !threads.expired_delays && threads.timer_serial==1 && threads.pending_idle_delay &&
              threads.pending_idle_delay->deadline==pending.deadline && threads.pending_idle_delay->order==pending.order &&
              threads.ready_queue.empty() && !threads.threads.at(0x100).delay_until && threads.threads.at(0x101).delay_until &&
              ff4::ThreadServices::same_context(cpu,rt.cpu()) && ff4::ThreadServices::same_context(a,threads.threads.at(0x100).context) &&
              ff4::ThreadServices::same_context(b,threads.threads.at(0x101).context) &&
              std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && clock.next_deadline()==17502 &&
              !samples->unread() && samples->commit(*valid),"tie refusal changed sample/thread/CPU/RAM state");
    }
};
int main(){try{
    {Fixture f;const auto child=f.threads.threads.at(0x101).context;
     const auto event=f.clock.sample_idle_with_timers(f.rt,f.threads,{0xff004000,7,249});
     check(event && event->to==0x101 && f.threads.virtual_us==17502 && f.clock.next_deadline()==34185 && f.samples->unread()==1 &&
           !f.threads.expired_vblank_waits && f.threads.expired_delays==1 && f.threads.delays==1 &&
           f.threads.threads.at(0x100).delay_until==18010 && ff4::ThreadServices::same_context(child,f.rt.cpu()),"joint timer/sample transition");
     check(!f.clock.sample_idle_with_timers(f.rt,f.threads,{1,2,3}),"duplicate joint transition");
     f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()=="Timer continuation consumed sample" && !f.samples->unread(),"native same-time reader continuation");}
    for(bool higher:{false,true}){Fixture f(17502,1492);if(higher)f.threads.threads.at(0x100).priority=0x10;
     const auto event=f.clock.sample_idle_with_timers(f.rt,f.threads,{0,128,128});
     check(event && event->to==(higher?0x100u:0x101u) && f.threads.expired_delays==2 && !f.threads.expired_vblank_waits &&
           f.threads.ready_queue==std::deque<std::uint32_t>{higher?0x101u:0x100u} && f.samples->unread()==1,"equal timer FIFO/priority changed");}
    for(unsigned fault=0;fault<12;++fault){Fixture f;std::optional<std::uint64_t> other;
        switch(fault){
            case 0:f.threads.threads.at(0x101).delay_until=17501;break;
            case 1:f.threads.threads.at(0x101).delay_until=17503;break;
            case 2:f.config.state->cycle=5555;break;
            case 3:other=17502;break;
            case 4:other=17501;break;
            case 5:f.threads.can_handoff=[]{return false;};break;
            case 6:f.threads.has_pending_callbacks=[](auto){return true;};break;
            case 7:f.rt.stop("Unknown guest code");break;
            case 8:f.threads.pending_idle_delay->order=1;break;
            case 9:f.threads.threads.at(0x101).context.pc=0;break;
            case 10:{auto t=f.threads.threads.at(0x101);t.delay_until.reset();t.waiting_controller=true;f.threads.threads.emplace(0x102,t);break;}
            case 11:f.threads.threads.at(0x101).started=false;break;
        }
        f.refusal(other);
    }
    {Fixture f;unsigned callbacks=0;const auto cpu=f.rt.cpu();
     check(!f.threads.resume_idle_at_next_timer(f.rt,17502,[&](auto){++callbacks;return true;}) && !callbacks &&
           ff4::ThreadServices::same_context(cpu,f.rt.cpu()),"commit callback ran before timer horizon validation");}
    {Fixture f(16684);f.threads.threads.at(0x101).vblank_wait=true;
     const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads);
     check(event && f.threads.virtual_us==16684 && f.threads.expired_vblank_waits==1 &&
           f.clock.next_deadline()==17502 && !f.samples->unread(),"vblank start must precede end-of-vblank sampling");}
    {Fixture f(16800);const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads);
     check(event && f.threads.virtual_us==16800 && f.clock.next_deadline()==17502 && !f.samples->unread(),"intervening thread timer must precede sample");}
    {Fixture f;check(f.clock.sample_idle_with_timers(f.rt,f.threads,{1,2,3},19000).has_value(),"later external event blocked safe tie");}
    std::cout<<"Controller sample/timer: end-of-vblank phase, sample-before-equal-timer continuation, FIFO/priority and atomic refusal checks passed\n";
}catch(const std::exception &error){std::cerr<<"Controller timer tie failure: "<<error.what()<<'\n';return 1;}}
