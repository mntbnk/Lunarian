#include "controller-read-services.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ControllerConfigServices config;
    std::shared_ptr<ff4::ThreadServices> threads=std::make_shared<ff4::ThreadServices>();
    std::shared_ptr<ff4::ControllerSamples> samples=std::make_shared<ff4::ControllerSamples>(config.state,ff4::ControllerSamples::Input{0,128,128},16000);
    ff4::ControllerSamplingClock clock{*samples,16000};
    std::shared_ptr<bool> permitted=std::make_shared<bool>(true);
    ff4::ControllerReadServices reads{samples,[p=permitted]{return *p;},threads};
    bool irq=true;unsigned callback=0;
    Fixture(std::initializer_list<std::uint64_t> timers={}){
        config.state->mode=1;threads->virtual_us=16000;threads->allow_wait_switches=true;threads->allow_idle_delay=true;
        threads->allow_idle_controller=true;threads->allow_multiple_timers=true;
        threads->can_handoff=[this]{return irq;};threads->has_pending_callbacks=[this](auto id){return id==callback;};
        threads->bind_delay(rt);reads.bind(rt);
        for(unsigned i=0;i<=timers.size();++i){const auto pc=0x08820000+i*0x1000;
            ff4::DormantThread t{"idle-controller-fixture",pc,0x30,0,0,0x09e00000+i*0x1000,0x1000};
            t.started=true;t.running=i==0;t.context.pc=pc;t.context.gpr[31]=pc+4;t.context.gpr[29]=t.stack_base+0xe00;
            t.context.set_fpr_bits(4,0x7fc01234+i);t.context.vfpu[9]=std::bit_cast<float>(0x7fc05678u+i);
            if(i){t.delay_until=*(timers.begin()+i-1);t.timer_order=i;}
            threads->threads.emplace(0x100+i,t);
        }
        threads->timer_serial=timers.size();rt.cpu()=threads->threads.at(0x100).context;
        rt.cpu().gpr[4]=0x08002000;rt.cpu().gpr[5]=8;psprecomp::set_runtime_thread_identity(0x100,"idle-controller-fixture");
        auto seed=samples->prepare(1,false);check(samples->commit(*seed),"consume explicit seed");
        rt.register_function(0x08820000,[](auto &runtime,auto &cpu){runtime.invoke_import("sceCtrl",0x1f803938,cpu);},"synthetic_idle_read");
        rt.register_function(0x08820004,[](auto &runtime,auto &cpu){
            check(cpu.gpr[2]==1 && runtime.memory().load32(0x08002000)==17502 && runtime.memory().load32(0x08002004)==0x4000,"idle reader result/publication");
            runtime.stop("Idle reader continued");
        },"synthetic_idle_read_return");
        for(unsigned i=1;i<=timers.size();++i)rt.register_function(0x08820000+i*0x1000,[](auto &runtime,auto &){
            check(runtime.memory().load32(0x08002004)==0x4000,"timer ran before idle reader record was published");runtime.stop("Idle timer continued");
        },"synthetic_idle_timer");
    }
    void stage(){
        auto expected=rt.cpu();expected.set_gpr(2,0);expected.pc=expected.gpr[31];
        const auto serial=threads->timer_serial;const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        rt.run(0x08820000,100);
        check(rt.stop_reason()=="Idle controller read pending" && threads->pending_idle_controller==0x100 && reads.state->waiting &&
              !threads->pending_idle_delay && !threads->pending_idle_sleep && !threads->pending_handoff &&
              threads->current_id()==0x100 && !threads->threads.at(0x100).waiting_controller &&
              threads->virtual_us==16000 && threads->timer_serial==serial && !threads->completed_handoffs &&
              ff4::ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"stage last-thread read CPU/RAM/request");
    }
    void refuse_event(std::optional<std::uint64_t> other={}){
        const auto cpu=rt.cpu(),saved=reads.state->waiting->context;const auto before=threads->threads;
        const auto owner=threads->pending_idle_controller;const auto delay=threads->pending_idle_delay;const auto sleep=threads->pending_idle_sleep;
        const auto serial=threads->timer_serial,time=threads->virtual_us;const auto unread=samples->unread();
        const auto reason=rt.stop_reason();const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());auto valid=samples->prepare(1,true);
        check(!reads.sample_and_resume_idle(rt,clock,{0xff004000,7,249},other) && threads->pending_idle_controller==owner &&
              threads->pending_idle_delay.has_value()==delay.has_value() && threads->pending_idle_sleep==sleep &&
              threads->virtual_us==time && threads->timer_serial==serial && threads->ready_queue.empty() &&
              !threads->delays && !threads->idle_resumes && !threads->expired_delays && !threads->completed_handoffs &&
              !reads.state->wakes && reads.state->waiting && ff4::ThreadServices::same_context(saved,reads.state->waiting->context) &&
              ff4::ThreadServices::same_context(cpu,rt.cpu()) && reason==rt.stop_reason() &&
              std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && clock.next_deadline()==17502 &&
              samples->unread()==unread && samples->commit(*valid),"idle-event refusal changed CPU/RAM/wait/clock state");
        for(const auto &[id,t]:before){const auto &now=threads->threads.at(id);
            check(ff4::ThreadServices::same_context(t.context,now.context) && t.running==now.running && t.ready==now.ready &&
                  t.delay_until==now.delay_until && t.waiting_controller==now.waiting_controller && t.timer_order==now.timer_order,"idle-event refusal changed thread");}
    }
};
int main(){try{
    {Fixture f;f.stage();auto expected=f.reads.state->waiting->context;expected.set_gpr(2,1);
     check(!f.clock.resume_idle_before_sample(f.rt,*f.threads),"empty timer set synthesized a wake");
     const auto bytes=f.rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
     const std::array<std::uint8_t,16> record{0x5e,0x44,0,0,0,0x40,0,0,7,249,0,0,0,0,0,0};std::copy(record.begin(),record.end(),ram.begin()+0x2000);
     const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0xff004000,7,249});
     check(event && event->from==0x100 && event->to==0x100 && event->wait==ff4::ThreadServices::WaitKind::controller && !event->deadline &&
           !f.threads->pending_idle_controller && !f.reads.state->waiting && !f.samples->unread() &&
           f.threads->virtual_us==17502 && !f.threads->timer_serial && !f.threads->delays && !f.threads->completed_handoffs &&
           f.threads->idle_resumes==1 && ff4::ThreadServices::same_context(expected,f.rt.cpu()) &&
           std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()),"last reader sample completion full CPU/RAM");
     f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()=="Idle reader continued","last-reader native continuation");}
    for(bool timer_wins:{false,true}){Fixture f({17502});f.stage();f.threads->threads.at(timer_wins?0x101:0x100).priority=0x10;
     check(!f.clock.resume_idle_before_sample(f.rt,*f.threads) && !f.clock.sample_idle_with_timers(f.rt,*f.threads,{1,2,3}),"non-joint path bypassed pending idle reader");
     const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249});
     check(event && event->to==(timer_wins?0x101u:0x100u) && f.threads->expired_delays==1 && f.threads->timer_serial==1 && !f.threads->delays &&
           f.threads->ready_queue==std::deque<std::uint32_t>{timer_wins?0x100u:0x101u} && f.threads->threads.at(0x100).context.gpr[2]==1,
           "idle reader/timer priority arbitration");
     f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()==(timer_wins?"Idle timer continued":"Idle reader continued"),"idle joint native continuation");}
    {Fixture f({17502,17502});f.stage();f.threads->threads.at(0x101).priority=0x10;f.threads->threads.at(0x102).priority=0x10;
     const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{1,2,3});
     check(event && event->to==0x101 && f.threads->ready_queue==std::deque<std::uint32_t>{0x100,0x102} && f.threads->expired_delays==2,"idle timer FIFO");}
    {Fixture f({16800});f.stage();unsigned calls=0;const auto cpu=f.rt.cpu();
     check(!f.threads->resume_idle_at_next_timer(f.rt,17502,[&](auto){++calls;return true;}) && !calls &&
           !f.threads->valid_switch_call(f.rt,f.rt.cpu()) && !f.threads->complete_handoff(f.rt) &&
           f.threads->pending_idle_controller==0x100 && f.threads->virtual_us==16000 &&
           ff4::ThreadServices::same_context(cpu,f.rt.cpu()),"pending idle reader allowed an unrelated transition/callback");}
    {Fixture f({16800});f.stage();f.rt.stop("Unknown guest code");const auto cpu=f.rt.cpu();
     check(!f.clock.resume_idle_before_sample(f.rt,*f.threads) && f.threads->virtual_us==16000 &&
           f.threads->pending_idle_controller==0x100 && !f.threads->threads.at(0x100).waiting_controller &&
           ff4::ThreadServices::same_context(cpu,f.rt.cpu()),"unknown stop advanced idle reader timer");}
    {Fixture f({16684,16800});f.threads->threads.at(0x101).vblank_wait=true;f.stage();
     auto event=f.clock.resume_idle_before_sample(f.rt,*f.threads);
     check(event && event->to==0x101 && event->wait==ff4::ThreadServices::WaitKind::controller && f.threads->virtual_us==16684 &&
           !f.threads->pending_idle_controller && f.threads->threads.at(0x100).waiting_controller && !f.samples->unread(),"earlier vblank timer did not preserve reader");
     f.rt.cpu().gpr[4]=50000;f.rt.invoke_import("ThreadManForUser",0x68da9e36,f.rt.cpu());
     event=f.clock.resume_idle_before_sample(f.rt,*f.threads);
     check(event && event->to==0x102 && f.threads->virtual_us==16800 && f.threads->threads.at(0x100).waiting_controller &&
           f.threads->threads.at(0x101).delay_until==66694 && !f.samples->unread(),"second earlier timer skipped or reader resumed");
     f.rt.cpu().gpr[4]=50000;f.rt.invoke_import("ThreadManForUser",0x68da9e36,f.rt.cpu());
     event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249});
     check(event && event->to==0x100 && f.threads->virtual_us==17502 && f.threads->threads.at(0x101).delay_until==66694 &&
           f.threads->threads.at(0x102).delay_until==66810 && f.threads->expired_vblank_waits==1 && f.threads->expired_delays==1 &&
           f.threads->completed_handoffs==3 && f.threads->timer_serial==4,"sample wake after earlier timers lost requests");
     f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()=="Idle reader continued","reader continuation after timer chain");}
    for(unsigned fault=0;fault<12;++fault){Fixture f({17000,18000});
        switch(fault){
            case 0:f.threads->allow_idle_controller=false;break;case 1:f.irq=false;break;case 2:f.callback=0x100;break;
            case 3:f.rt.cpu().gpr[31]=0;break;case 4:f.threads->threads.at(0x100).started=false;break;
            case 5:f.threads->threads.at(0x101).delay_until=16000;break;case 6:f.threads->threads.at(0x101).timer_order=0;break;
            case 7:f.threads->threads.at(0x101).timer_order=3;break;case 8:f.threads->ready_id=0x101;break;
            case 9:*f.permitted=false;break;case 10:f.threads->allow_multiple_timers=false;break;
            case 11:{auto t=f.threads->threads.at(0x100);t.running=false;t.waiting_controller=true;f.threads->threads.emplace(0x200,t);break;}
        }
        const auto cpu=f.rt.cpu();auto valid=f.samples->prepare(1,true);f.rt.invoke_import("sceCtrl",0x1f803938,f.rt.cpu());
        check(f.rt.stopped() && !f.reads.state->waiting && !f.threads->pending_idle_controller && !f.threads->pending_handoff &&
              ff4::ThreadServices::same_context(cpu,f.rt.cpu()) && f.samples->commit(*valid),"unsafe idle read staged partially");
    }
    for(unsigned fault=0;fault<20;++fault){Fixture f({19000});f.stage();std::optional<std::uint64_t> other;
        switch(fault){
            case 0:f.threads->allow_idle_controller=false;break;case 1:f.rt.stop("Unknown guest code");break;
            case 2:f.irq=false;break;case 3:f.callback=0x100;break;case 4:f.config.state->cycle=5555;break;
            case 5:f.reads.state->waiting->pointer=0;break;case 6:f.reads.state->waiting->pointer=0x08003000;break;
            case 7:f.reads.state->waiting->count=4;break;case 8:f.threads->threads.at(0x100).context.gpr[3]^=1;break;
            case 9:f.rt.cpu().gpr[3]^=1;break;case 10:f.threads->pending_idle_controller=0x999;break;
            case 11:f.threads->pending_idle_sleep=0x100;break;
            case 12:f.threads->pending_idle_delay=ff4::ThreadServices::IdleDelay{0x100,66010,2};break;
            case 13:f.threads->threads.at(0x101).delay_until=17501;break;
            case 14:other=17502;break;case 15:other=17501;break;case 16:f.reads.state->waiting->count=0;break;
            case 17:f.threads->threads.at(0x100).started=false;break;
            case 18:check(f.samples->append({1,2,3},16001),"unread sample fixture");break;
            case 19:f.threads->threads.at(0x101).timer_order=2;break;
        }
        f.refuse_event(other);
    }
    {Fixture f;f.threads->timer_serial=UINT64_MAX;f.stage();check(f.reads.sample_and_resume_idle(f.rt,f.clock,{1,2,3}).has_value() &&
         f.threads->timer_serial==UINT64_MAX,"controller-only wake must not allocate a timer order");}
    std::cout<<"Last-thread controller read: idle staging, timed wake, earlier vblank/software timers, joint priority, native continuations and atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<"Idle controller failure: "<<error.what()<<'\n';return 1;}}
