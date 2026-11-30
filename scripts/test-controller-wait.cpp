#include "controller-read-services.hpp"
#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    inline static Fixture *active=nullptr;
    psprecomp::Runtime rt;ff4::ControllerConfigServices config;
    std::shared_ptr<ff4::ThreadServices> threads=std::make_shared<ff4::ThreadServices>();
    std::shared_ptr<ff4::ControllerSamples> samples=std::make_shared<ff4::ControllerSamples>(config.state,ff4::ControllerSamples::Input{0,128,128},16000);
    ff4::ControllerSamplingClock clock{*samples,16000};
    std::shared_ptr<bool> permitted=std::make_shared<bool>(true);
    ff4::ControllerReadServices service{samples,[p=permitted]{return *p;},threads};
    bool irq=true;unsigned callback=0;bool unwound=false,resumed=false;
    Fixture(){
        active=this;
        config.state->mode=1;threads->virtual_us=16000;threads->allow_wait_switches=true;threads->allow_idle_delay=true;
        threads->allow_multiple_timers=true;threads->can_handoff=[this]{return irq;};
        threads->has_pending_callbacks=[this](auto id){return id==callback;};threads->bind_delay(rt);threads->bind_wakeup(rt);service.bind(rt);
        for(unsigned i=0;i<2;++i){const auto pc=0x08820000+i*0x1000;
            ff4::DormantThread t{"controller-wait-fixture",pc,0x30,0,0,0x09e00000+i*0x1000,0x1000};
            t.started=true;t.running=i==0;t.ready=i==1;t.context.pc=pc;t.context.gpr[31]=pc+4;t.context.gpr[29]=t.stack_base+0xe00;
            t.context.set_fpr_bits(4,0x7fc01234+i);t.context.vfpu[9]=std::bit_cast<float>(0x7fc05678u+i);
            threads->threads.emplace(0x100+i,t);
        }
        threads->ready_queue.push_back(0x101);threads->ready_id=0x101;rt.cpu()=threads->threads.at(0x100).context;
        rt.cpu().gpr[4]=0x08002000;rt.cpu().gpr[5]=8;
        rt.memory().zero(0x08002000,128);auto seed=samples->prepare(1,false);check(samples->commit(*seed),"consume explicit seed");
        psprecomp::set_runtime_thread_identity(0x100,"controller-wait-fixture");
        rt.register_function(0x08820000,[](auto &runtime,auto &cpu){
            runtime.invoke_import("sceCtrl",0x1f803938,cpu);
            check(active->threads->current_id()==0x100 && !active->threads->threads.at(0x100).waiting_controller,"switched inside native frame");active->unwound=true;
        },"synthetic_controller_read");
        rt.register_function(0x08820004,[](auto &runtime,auto &cpu){
            check(cpu.gpr[2]==1 && cpu.gpr[4]==0x08002000 && cpu.gpr[5]==8 &&
                  runtime.memory().load32(0x08002004)==0x4000,"reader continuation saw wrong result or record");
            active->resumed=true;runtime.stop("Controller reader fixture resumed");
        },"synthetic_controller_return");
        rt.register_function(0x08821000,[](auto &runtime,auto &cpu){cpu.gpr[4]=50000;runtime.invoke_import("ThreadManForUser",0x68da9e36,cpu);},"synthetic_peer_delay");
    }
    void park(){
        auto expected=rt.cpu();expected.set_gpr(2,0);expected.pc=expected.gpr[31];
        const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());rt.run(0x08820000,100);
        check(unwound && rt.stop_reason()=="Thread wait switch pending" && threads->pending_handoff &&
              threads->pending_handoff->wait==ff4::ThreadServices::WaitKind::controller && service.state->waiting &&
              ff4::ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"stage read context/RAM");
        check(threads->complete_handoff(rt) && threads->current_id()==0x101 && threads->threads.at(0x100).waiting_controller &&
              !threads->threads.at(0x100).sleeping && !threads->threads.at(0x100).waiting_semaphore &&
              !threads->threads.at(0x100).delay_until,"distinct controller wait handoff");
    }
    void idle(){park();rt.run(0x08821000,100);check(rt.stop_reason()=="Idle delay pending" && threads->pending_idle_delay->deadline==66010,"peer delay staged");}
    void deliver(){check(clock.sample_idle_at_boundary(rt,*threads,{0xff004000,7,249}),"deliver actual fixture event");}
    void unchanged_wake_refusal(){
        const auto cpu=rt.cpu(),reader=threads->threads.at(0x100).context,peer=threads->threads.at(0x101).context;
        const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        const auto unread=samples->unread(),waits=service.state->waits;auto valid=samples->prepare(1,true);
        const auto time=threads->virtual_us,serial=threads->timer_serial;const auto pending=*threads->pending_idle_delay;
        const auto flag=threads->threads.at(0x100).waiting_controller;
        check(!service.complete_idle_wait(rt) && ff4::ThreadServices::same_context(cpu,rt.cpu()) &&
              ff4::ThreadServices::same_context(reader,threads->threads.at(0x100).context) &&
              ff4::ThreadServices::same_context(peer,threads->threads.at(0x101).context) &&
              std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && samples->unread()==unread &&
              samples->commit(*valid) && service.state->waits==waits && !service.state->wakes && !threads->delays &&
              service.state->waiting && threads->pending_idle_delay && threads->virtual_us==time && threads->timer_serial==serial &&
              threads->pending_idle_delay->from==pending.from && threads->pending_idle_delay->deadline==pending.deadline &&
              threads->pending_idle_delay->order==pending.order && threads->threads.at(0x100).waiting_controller==flag,"wake refusal changed state");
    }
};
int main(){try{
    {Fixture f;f.idle();auto expected=f.service.state->waiting->context;expected.set_gpr(2,1);
     f.deliver();const auto bytes=f.rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
     const std::array<std::uint8_t,16> record{0x5e,0x44,0,0,0,0x40,0,0,7,249,0,0,0,0,0,0};
     std::copy(record.begin(),record.end(),ram.begin()+0x2000);
     check(f.service.complete_idle_wait(f.rt) && f.threads->current_id()==0x100 &&
           ff4::ThreadServices::same_context(f.rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()) &&
           !f.threads->threads.at(0x100).waiting_controller && !f.service.state->waiting && !f.samples->unread() &&
           f.threads->threads.at(0x101).delay_until==66010 && f.threads->threads.at(0x101).timer_order==1 &&
           f.threads->virtual_us==17502 && f.threads->completed_handoffs==2 && f.threads->completed_wait_switches==2 &&
           f.threads->idle_resumes==1 && f.threads->delays==1 && f.service.state->waits==1 && f.service.state->wakes==1 &&
           f.service.state->reads==1 && !f.threads->threads.at(0x100).wakeup_count,"complete read wake exact CPU/RAM/thread state");
     check(!f.service.complete_idle_wait(f.rt) && f.service.state->wakes==1,"duplicate completion");
     f.rt.run(f.rt.cpu().pc,10);check(f.resumed && f.rt.stop_reason()=="Controller reader fixture resumed","native reader continuation did not execute");}
    for(unsigned fault=0;fault<14;++fault){Fixture f;f.idle();if(fault!=0)f.deliver();
        switch(fault){
            case 1:f.service.state->waiting->pointer=0;break;
            case 2:f.threads->threads.at(0x100).context.gpr[3]^=1;break;
            case 3:f.irq=false;break;
            case 4:f.callback=0x100;break;
            case 5:f.threads->pending_idle_delay->deadline=f.threads->virtual_us;break;
            case 6:*f.permitted=false;break;
            case 7:f.rt.stop("Untranslated guest function");break;
            case 8:f.service.state->waiting->count=0;break;
            case 9:check(f.samples->append({1,2,3},17503),"second sample fixture");break;
            case 10:f.threads->pending_idle_delay->from=0x999;break;
            case 11:f.threads->threads.at(0x100).waiting_controller=false;break;
            case 12:f.service.state->waiting->pointer=0x08003000;break;
            case 13:f.service.state->waiting->count=4;break;
        }
        f.unchanged_wake_refusal();
    }
    {Fixture f;f.service.state->can_read=[t=f.threads](std::uint32_t reader){return reader==0x100 && t->can_handoff && t->can_handoff();};
     f.idle();f.deliver();
     check(f.threads->current_id()==0x101 && f.service.complete_idle_wait(f.rt) && f.threads->current_id()==0x100 &&
           f.service.state->wakes==1,"reader-scoped can_read wakes parked reader while peer is current_id");}
    {Fixture f;f.park();f.rt.cpu().gpr[4]=0x100;const auto before=f.rt.cpu();
     f.rt.invoke_import("ThreadManForUser",0xd59ead2f,f.rt.cpu());
     check(f.rt.stop_reason()=="Unsupported wake credit target state" && ff4::ThreadServices::same_context(before,f.rt.cpu()) &&
           f.threads->threads.at(0x100).waiting_controller && !f.threads->threads.at(0x100).wakeup_count,"WakeupThread incorrectly woke controller wait");}
    {Fixture f;f.idle();f.deliver();f.rt.cpu().gpr[4]=0x08003000;f.rt.cpu().gpr[5]=1;
     const auto before=f.rt.cpu();auto valid=f.samples->prepare(1,true);
     f.rt.invoke_import("sceCtrl",0x1f803938,f.rt.cpu());
     check(f.rt.stop_reason()=="Controller reader wake pending" && ff4::ThreadServices::same_context(before,f.rt.cpu()) &&
           f.samples->unread()==1 && f.samples->commit(*valid) && f.service.state->waiting,"peer stole pending reader's sample");}
    {Fixture f;f.park();const auto before=f.rt.cpu();
     check(!f.threads->wake_semaphore_waiter(f.rt,f.rt.cpu(),0x100,0x123) &&
           ff4::ThreadServices::same_context(before,f.rt.cpu()) && f.threads->threads.at(0x100).waiting_controller,
           "semaphore wake incorrectly woke controller reader");}
    for(unsigned fault=0;fault<5;++fault){Fixture f;
        switch(fault){
            case 0:f.threads->ready_queue.clear();f.threads->ready_id.reset();f.threads->threads.at(0x101).ready=false;break;
            case 1:f.irq=false;break;
            case 2:f.callback=0x100;break;
            case 3:f.rt.cpu().gpr[31]=0;break;
            case 4:*f.permitted=false;break;
        }
        const auto cpu=f.rt.cpu();auto valid=f.samples->prepare(1,true);f.rt.invoke_import("sceCtrl",0x1f803938,f.rt.cpu());
        check(f.rt.stopped() && !f.service.state->waiting && !f.threads->pending_handoff &&
              ff4::ThreadServices::same_context(cpu,f.rt.cpu()) && f.samples->commit(*valid),"unsafe read wait staged partially");
    }
    std::cout<<"Controller wait: native unwind/peer handoff, distinct wait state, timed one-record wake, exact CPU/RAM, unsafe-stage/wake refusals and WakeupThread isolation passed\n";
}catch(const std::exception &error){std::cerr<<"Controller wait failure: "<<error.what()<<'\n';return 1;}}
