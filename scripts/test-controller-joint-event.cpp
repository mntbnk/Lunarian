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
    Fixture(unsigned delay=50000,bool extra=false){
        config.state->mode=1;threads->virtual_us=16000;threads->allow_wait_switches=true;threads->allow_idle_delay=true;threads->allow_multiple_timers=true;
        threads->can_handoff=[this]{return irq;};threads->has_pending_callbacks=[this](auto id){return id==callback;};threads->bind_delay(rt);reads.bind(rt);
        for(unsigned i=0;i<(extra?4u:3u);++i){const auto pc=0x08820000+i*0x1000;
            ff4::DormantThread t{"joint-controller-fixture",pc,0x30,0,0,0x09e00000+i*0x1000,0x1000};
            t.started=true;t.running=i==0;t.ready=i==1;t.context.pc=pc;t.context.gpr[31]=pc+4;t.context.gpr[29]=t.stack_base+0xe00;
            t.context.set_fpr_bits(4,0x7fc01234+i);t.context.vfpu[9]=std::bit_cast<float>(0x7fc05678u+i);
            if(i>=2){t.delay_until=17502;t.timer_order=i-1;}
            threads->threads.emplace(0x100+i,t);
        }
        threads->timer_serial=extra?2:1;threads->ready_queue.push_back(0x101);threads->ready_id=0x101;
        rt.cpu()=threads->threads.at(0x100).context;rt.cpu().gpr[4]=0x08002000;rt.cpu().gpr[5]=8;
        psprecomp::set_runtime_thread_identity(0x100,"joint-controller-fixture");
        auto seed=samples->prepare(1,false);check(samples->commit(*seed),"consume explicit seed");
        rt.register_function(0x08820000,[](auto &runtime,auto &cpu){runtime.invoke_import("sceCtrl",0x1f803938,cpu);},"synthetic_reader");
        rt.register_function(0x08820004,[](auto &runtime,auto &cpu){
            check(cpu.gpr[2]==1 && runtime.memory().load32(0x08002000)==17502 && runtime.memory().load32(0x08002004)==0x4000,"reader saw wrong joint result");
            runtime.stop("Joint reader continued");
        },"synthetic_reader_return");
        auto timer_body=+[](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &){
            check(runtime.memory().load32(0x08002004)==0x4000,"timer ran before controller publication");runtime.stop("Joint timer continued");
        };
        rt.register_function(0x08821004,timer_body,"synthetic_peer_return");rt.register_function(0x08822000,timer_body,"synthetic_timer_return");
        if(extra)rt.register_function(0x08823000,timer_body,"synthetic_second_timer_return");
        rt.run(0x08820000,100);check(threads->complete_handoff(rt) && threads->threads.at(0x100).waiting_controller,"park controller reader after unwind");
        rt.cpu().gpr[4]=delay;rt.invoke_import("ThreadManForUser",0x68da9e36,rt.cpu());
        check(rt.stop_reason()=="Idle delay pending" && reads.state->waiting,"stage peer delay");
    }
    void refusal(std::optional<std::uint64_t> other={}){
        const auto cpu=rt.cpu();const auto saved_threads=threads->threads;const auto pending=*threads->pending_idle_delay;const auto request=*reads.state->waiting;
        const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        const auto time=threads->virtual_us,serial=threads->timer_serial;const auto unread=samples->unread();auto valid=samples->prepare(1,true);
        check(!reads.sample_and_resume_idle(rt,clock,{0xff004000,7,249},other),"unsafe joint event accepted");
        check(ff4::ThreadServices::same_context(cpu,rt.cpu()) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) &&
              threads->virtual_us==time && threads->timer_serial==serial && threads->ready_queue.empty() &&
              threads->pending_idle_delay && threads->pending_idle_delay->from==pending.from &&
              threads->pending_idle_delay->deadline==pending.deadline && threads->pending_idle_delay->order==pending.order &&
              !threads->delays && !threads->expired_delays && !threads->idle_resumes && threads->completed_handoffs==1 &&
              clock.next_deadline()==17502 && samples->unread()==unread && samples->commit(*valid) &&
              reads.state->waiting && !reads.state->wakes && !reads.state->reads &&
              reads.state->waiting->owner==request.owner && reads.state->waiting->pointer==request.pointer && reads.state->waiting->count==request.count,
              "joint refusal changed CPU/RAM/event/wait state");
        for(const auto &[id,t]:saved_threads){const auto &now=threads->threads.at(id);
            check(ff4::ThreadServices::same_context(t.context,now.context) && t.running==now.running && t.ready==now.ready &&
                  t.waiting_controller==now.waiting_controller && t.delay_until==now.delay_until && t.timer_order==now.timer_order,"joint refusal changed thread state");}
    }
};
int main(){try{
    for(unsigned winner:{0u,2u}){Fixture f;f.threads->threads.at(0x100+winner).priority=0x10;
        auto expected=f.threads->threads.at(0x100+winner).context;if(!winner)expected.set_gpr(2,1);
        const auto bytes=f.rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        const std::array<std::uint8_t,16> record{0x5e,0x44,0,0,0,0x40,0,0,7,249,0,0,0,0,0,0};std::copy(record.begin(),record.end(),ram.begin()+0x2000);
        const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0xff004000,7,249});
        check(event && event->to==0x100+winner && f.threads->current_id()==0x100+winner &&
              ff4::ThreadServices::same_context(expected,f.rt.cpu()) && std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()) &&
              f.threads->virtual_us==17502 && f.clock.next_deadline()==34185 && !f.samples->unread() && !f.reads.state->waiting &&
              f.reads.state->wakes==1 && f.reads.state->reads==1 && f.threads->threads.at(0x100).context.gpr[2]==1 &&
              f.threads->threads.at(0x101).delay_until==66010 && f.threads->expired_delays==1 && f.threads->delays==1 &&
              f.threads->ready_queue==std::deque<std::uint32_t>{winner?0x100u:0x102u},"joint winner/result/RAM/timers");
        check(!f.reads.sample_and_resume_idle(f.rt,f.clock,{0,0,0}),"duplicate joint event");
        f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()==(winner?"Joint timer continued":"Joint reader continued"),"joint winner native continuation");
    }
    {Fixture f;const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249});
     check(event && event->to==0x100 && f.threads->ready_queue==std::deque<std::uint32_t>{0x102},"equal-priority reader-first policy");}
    for(unsigned winner:{0u,1u,2u}){Fixture f(1492);f.threads->threads.at(0x100+winner).priority=0x10;
        const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249});
        auto expected=std::deque<std::uint32_t>{0x100,0x102,0x101};expected.erase(std::find(expected.begin(),expected.end(),0x100+winner));
        check(event && event->to==0x100+winner && f.threads->ready_queue==expected && f.threads->expired_delays==2 &&
              !f.threads->threads.at(0x101).delay_until && f.threads->completed_handoffs==(winner==1?1u:2u),"owner/read/timer arbitration");
        f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()==(winner?"Joint timer continued":"Joint reader continued"),"owner joint native continuation");
    }
    {Fixture f(50000,true);f.threads->threads.at(0x102).priority=0x10;f.threads->threads.at(0x103).priority=0x10;
     const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249},19000);
     check(event && event->to==0x102 && f.threads->ready_queue==std::deque<std::uint32_t>{0x100,0x103} &&
           f.threads->expired_delays==2,"equal high-priority timers lost existing FIFO order");}
    {Fixture f(50000,true);f.threads->threads.at(0x102).priority=0x20;f.threads->threads.at(0x103).priority=0x10;
     const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249});
     check(event && event->to==0x103 && f.threads->ready_queue==std::deque<std::uint32_t>{0x100,0x102},"later higher-priority timer did not win");
     f.rt.run(f.rt.cpu().pc,10);check(f.rt.stop_reason()=="Joint timer continued","second timer native continuation");}
    {Fixture f;f.threads->threads.at(0x102).delay_until=19000;
     const auto event=f.reads.sample_and_resume_idle(f.rt,f.clock,{0x4000,7,249});
     check(event && event->to==0x100 && !f.threads->expired_delays && f.threads->threads.at(0x102).delay_until==19000 &&
           f.threads->ready_queue.empty(),"joint event without expired timers changed future timer");}
    for(unsigned fault=0;fault<23;++fault){Fixture f;std::optional<std::uint64_t> other;
        switch(fault){
            case 0:f.threads->threads.at(0x102).delay_until=17501;break;
            case 1:other=17502;break;
            case 2:other=17501;break;
            case 3:f.irq=false;break;
            case 4:f.callback=0x100;break;
            case 5:f.config.state->cycle=5555;break;
            case 6:f.reads.state->waiting->pointer=0;break;
            case 7:f.reads.state->waiting->count=65;break;
            case 8:f.threads->threads.at(0x100).context.gpr[3]^=1;break;
            case 9:f.threads->pending_idle_delay->order=1;break;
            case 10:f.rt.stop("Unknown guest function");break;
            case 11:*f.permitted=false;break;
            case 12:f.threads->threads.at(0x102).context.pc=0;break;
            case 13:check(f.samples->append({1,2,3},16001),"preexisting sample fixture");break;
            case 14:f.threads->threads.at(0x102).started=false;break;
            case 15:{auto t=f.threads->threads.at(0x100);f.threads->threads.emplace(0x103,t);break;}
            case 16:f.threads->allow_multiple_timers=false;break;
            case 17:f.threads->threads.at(0x102).timer_order=0;break;
            case 18:f.threads->pending_idle_delay->deadline=17501;break;
            case 19:f.threads->threads.at(0x100).waiting_controller=false;break;
            case 20:f.rt.cpu().gpr[3]^=1;break;
            case 21:f.reads.state->waiting->pointer=0x08003000;break;
            case 22:f.reads.state->waiting->count=4;break;
        }
        f.refusal(other);
    }
    {Fixture f;ff4::ControllerSamples other(f.config.state,{0,128,128},16000);ff4::ControllerSamplingClock wrong(other,16000);
     check(!f.reads.sample_and_resume_idle(f.rt,wrong,{1,2,3}) && !f.samples->unread() && other.unread()==1 &&
           f.clock.next_deadline()==17502 && wrong.next_deadline()==17502 && f.reads.state->waiting,"cross-buffer event accepted");}
    std::cout<<"Joint reader/sample/timer: priority winners, reader-first policy, timer FIFO, owner expiry, native continuation, exact CPU/RAM and atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<"Controller joint event failure: "<<error.what()<<'\n';return 1;}}
