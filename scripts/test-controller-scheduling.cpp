#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;
    ff4::ControllerConfigServices config;
    ff4::ControllerSamples samples{config.state,{0,128,128},16000};
    ff4::ControllerSamplingClock clock{samples,16000};
    Fixture(unsigned child_deadline,unsigned usec=2000){
        threads.virtual_us=16000;threads.allow_idle_delay=true;threads.allow_wait_switches=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[] {return true;};threads.has_pending_callbacks=[](auto){return false;};threads.bind_delay(rt);
        for(unsigned i=0;i<2;++i){
            const auto pc=0x08820000+i*0x1000;
            ff4::DormantThread t{"sample-timer-fixture",pc,0x30,0,0,0x09e00000+i*0x1000,0x1000};
            t.started=true;t.running=i==0;t.context.pc=pc;t.context.gpr[31]=pc+4;t.context.gpr[29]=t.stack_base+0xe00;
            if(i){t.delay_until=child_deadline;t.timer_order=1;}
            threads.threads.emplace(0x100+i,t);
        }
        threads.timer_serial=1;rt.cpu()=threads.threads.at(0x100).context;
        psprecomp::set_runtime_thread_identity(0x100,"sample-timer-fixture");
        rt.cpu().gpr[4]=usec;rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
        check(rt.stop_reason()=="Idle delay pending" && threads.pending_idle_delay,"stage actual idle-delay service");
    }
    void refused(std::optional<std::uint64_t> other={}){
        const auto cpu=rt.cpu(),owner=threads.threads.at(0x100).context,child=threads.threads.at(0x101).context;
        const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        const auto pending=threads.pending_idle_delay;auto plan=samples.prepare(1,false);
        check(!clock.resume_idle_before_sample(rt,threads,other),"crossed controller/other event");
        check(threads.virtual_us==16000 && threads.current_id()==0x100 && !threads.delays && !threads.expired_delays &&
              !threads.idle_resumes && threads.timer_serial==1 && threads.pending_idle_delay &&
              threads.pending_idle_delay->deadline==pending->deadline && threads.pending_idle_delay->order==pending->order &&
              threads.ready_queue.empty() && !threads.threads.at(0x100).delay_until && threads.threads.at(0x101).timer_order==1 &&
              ff4::ThreadServices::same_context(cpu,rt.cpu()) && ff4::ThreadServices::same_context(owner,threads.threads.at(0x100).context) &&
              ff4::ThreadServices::same_context(child,threads.threads.at(0x101).context) &&
              std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && clock.next_deadline()==17502 && samples.commit(*plan),"refusal changed CPU/RAM/thread/clock/buffer state");
    }
};
int main(){try{
    {Fixture f(17501);const auto child=f.threads.threads.at(0x101).context;auto plan=f.samples.prepare(1,false);
     const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads);
     check(event && event->to==0x101 && f.threads.virtual_us==17501 && f.threads.expired_delays==1 && f.threads.delays==1 &&
           f.threads.threads.at(0x100).delay_until==18010 && ff4::ThreadServices::same_context(f.rt.cpu(),child) &&
           f.clock.next_deadline()==17502 && f.samples.commit(*plan),"earlier thread timer did not run first");}
    for(unsigned deadline:{17502u,17503u}){Fixture f(deadline);f.refused();}
    {Fixture f(17501);f.refused(16682);}
    {Fixture f(17501);f.rt.stop("Untranslated guest function");f.refused();}
    {Fixture f(17503);const auto cpu=f.rt.cpu(),parent=f.threads.threads.at(0x100).context;
     const auto pending=*f.threads.pending_idle_delay;auto stale=f.samples.prepare(1,true);
     check(f.clock.sample_idle_at_boundary(f.rt,f.threads,{0x4000,10,20}) && f.threads.virtual_us==17502 &&
           f.clock.next_deadline()==34185 && f.threads.pending_idle_delay->deadline==pending.deadline &&
           f.threads.pending_idle_delay->order==pending.order && f.threads.current_id()==0x100 &&
           f.threads.threads.at(0x101).delay_until==17503 && !f.threads.delays && !f.threads.expired_delays &&
           ff4::ThreadServices::same_context(cpu,f.rt.cpu()) && ff4::ThreadServices::same_context(parent,f.threads.threads.at(0x100).context) &&
           !f.samples.commit(*stale),"idle sample delivery must retain staged wait and CPU");
     auto sample=f.samples.prepare(1,true);check(sample->samples()[0].timestamp==17502 && sample->samples()[0].buttons==0x4000,"delivered supplied sample");
     const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads);
     check(event && event->to==0x101 && f.threads.virtual_us==17503 && f.threads.threads.at(0x100).delay_until==18010,"timer following sample resumes normally");}
    for(unsigned fault=0;fault<12;++fault){
        Fixture f(17503);std::optional<std::uint64_t> other;
        switch(fault){
            case 0:f.threads.threads.at(0x101).delay_until=17501;break;
            case 1:f.threads.threads.at(0x101).delay_until=17502;break;
            case 2:other=17502;break;
            case 3:f.threads.pending_idle_delay->deadline=17502;break;
            case 4:f.threads.can_handoff=[] {return false;};break;
            case 5:f.threads.has_pending_callbacks=[](auto){return true;};break;
            case 6:f.config.state->cycle=5555;break;
            case 7:f.threads.pending_idle_delay->order=1;break;
            case 8:f.rt.stop("Untranslated guest function");break;
            case 9:f.rt.cpu().gpr[3]^=1;break;
            case 10:f.threads.allow_multiple_timers=false;break;
            case 11:other=17501;break;
        }
        const auto cpu=f.rt.cpu();const auto pending=*f.threads.pending_idle_delay;
        const auto bytes=f.rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());auto valid=f.samples.prepare(1,true);
        check(!f.clock.sample_idle_at_boundary(f.rt,f.threads,{1,2,3},other) && f.threads.virtual_us==16000 &&
              f.clock.next_deadline()==17502 && f.threads.pending_idle_delay->deadline==pending.deadline &&
              f.threads.pending_idle_delay->order==pending.order && !f.threads.delays && !f.threads.expired_delays &&
              ff4::ThreadServices::same_context(cpu,f.rt.cpu()) && std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()) &&
              f.samples.commit(*valid),"unsafe sample delivery mutated state");
    }
    {Fixture f(70000,50000);auto seed=f.samples.prepare(1,false);check(f.samples.commit(*seed),"consume initialization before event sequence");
     for(const auto deadline:{17502ull,34185ull,50868ull}){
         check(f.clock.sample_idle_at_boundary(f.rt,f.threads,{std::uint32_t(deadline),128,128}) &&
               f.threads.virtual_us==deadline && f.threads.pending_idle_delay->deadline==66010,"multiple idle events preserve original delay");
     }
     auto records=f.samples.prepare(8,false);check(records->samples().size()==3 && records->samples()[0].timestamp==17502 && records->samples()[2].timestamp==50868,"no skipped or duplicate event samples");
     check(!f.clock.sample_idle_at_boundary(f.rt,f.threads,{0,128,128}),"sample cannot skip intervening owner timer");
     const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads);
     check(event && event->to==0x100 && f.threads.virtual_us==66010 && f.clock.next_deadline()==67552 &&
           f.samples.commit(*records),"owner timer resumes after three sample events");}
    std::cout<<"Controller sampling: timer horizons, idle sample delivery, repeated events, retained waits and atomic unsafe-event refusals passed\n";
}catch(const std::exception &error){std::cerr<<"Controller scheduling failure: "<<error.what()<<'\n';return 1;}}
