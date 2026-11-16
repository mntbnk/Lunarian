#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;
    ff4::ControllerConfigServices config;
    ff4::ControllerSamples samples{config.state,{0,128,128},16000};
    ff4::ControllerSamplingClock clock{samples,16000};
    Fixture(unsigned child_deadline){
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
        rt.cpu().gpr[4]=2000;rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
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
              std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && clock.next_deadline()==16684 && samples.commit(*plan),"refusal changed CPU/RAM/thread/clock/buffer state");
    }
};
int main(){try{
    {Fixture f(16683);const auto child=f.threads.threads.at(0x101).context;auto plan=f.samples.prepare(1,false);
     const auto event=f.clock.resume_idle_before_sample(f.rt,f.threads);
     check(event && event->to==0x101 && f.threads.virtual_us==16683 && f.threads.expired_delays==1 && f.threads.delays==1 &&
           f.threads.threads.at(0x100).delay_until==18010 && ff4::ThreadServices::same_context(f.rt.cpu(),child) &&
           f.clock.next_deadline()==16684 && f.samples.commit(*plan),"earlier thread timer did not run first");}
    for(unsigned deadline:{16684u,16685u}){Fixture f(deadline);f.refused();}
    {Fixture f(16683);f.refused(16682);}
    {Fixture f(16683);f.rt.stop("Untranslated guest function");f.refused();}
    std::cout<<"Controller sampling horizon: earlier timer resumes, equal/later timers and earlier external event refuse atomically; unknown stop remains stopped\n";
}catch(const std::exception &error){std::cerr<<"Controller scheduling failure: "<<error.what()<<'\n';return 1;}}
