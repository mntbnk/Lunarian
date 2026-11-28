#include "display-mode-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::DisplayModeServices display;bool irq=true;unsigned callback=0;
    explicit Fixture(bool optin=true){
        threads.virtual_us=50050;threads.allow_wait_switches=true;threads.allow_idle_delay=true;threads.allow_idle_sleep=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto id){return id==callback;};threads.bind_sleep(rt);
        ff4::DormantThread worker{"display",0x08810000,0x20,0,0,0x09e00000,0x1000};worker.started=true;worker.running=true;
        worker.context.pc=worker.entry;worker.context.set_gpr(2,0xfeed);worker.context.set_gpr(29,0x09e00f00);worker.context.set_gpr(31,worker.entry+4);
        worker.context.set_fpr_bits(7,0x7fc12345);worker.context.vfpu[19]=std::bit_cast<float>(0x7fc54321u);
        threads.threads.emplace(0x109,worker);auto main=worker;main.name="Main";main.running=false;main.ready=true;main.context.pc=0x08820000;main.context.set_gpr(31,0x08820004);
        threads.threads.emplace(0x100,main);threads.ready_queue={0x100};threads.ready_id=0x100;
        auto loader=worker;loader.name="loader";loader.running=false;loader.delay_until=66684;loader.timer_order=1;loader.context.pc=0x08830000;loader.context.set_gpr(31,0x08830004);
        threads.threads.emplace(0x102,loader);threads.timer_serial=1;rt.cpu()=worker.context;rt.cpu().set_gpr(4,0);rt.cpu().set_gpr(5,480);rt.cpu().set_gpr(6,272);
        display.state->mode=ff4::DisplayModeServices::Mode{0,480,272};display.state->requests=1;display.state->completions=1;
        display.allow_ready_peer=optin;display.bind(rt,threads);rt.memory().store32(0x04088000,0x1234abcd);
    }
    psprecomp::AllegrexContext stage(){
        auto expected=rt.cpu();expected.set_gpr(2,0);expected.pc=expected.gpr[31];const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto main=threads.threads.at(0x100).context;
        rt.invoke_import("sceDisplay",0x0e20f177,rt.cpu());
        check(rt.stop_reason()=="Thread wait switch pending" && ff4::ThreadServices::same_context(rt.cpu(),expected) && ff4::ThreadServices::same_context(threads.threads.at(0x109).context,expected) &&
            ff4::ThreadServices::same_context(threads.threads.at(0x100).context,main) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"staged ready-peer result exact CPU/saved contexts/RAM/VRAM");
        check(threads.pending_handoff && threads.pending_handoff->from==0x109 && threads.pending_handoff->to==0x100 && threads.pending_handoff->wait==ff4::ThreadServices::WaitKind::delay &&
            !threads.pending_handoff->resource && threads.pending_handoff->deadline==66734 && !threads.pending_idle_delay && threads.current_id()==0x109 && threads.ready_queue==std::deque<unsigned>{0x100} &&
            threads.virtual_us==50050 && threads.timer_serial==1 && threads.delays==1,"exact staged handoff without early switch/time advance");
        check(display.state->pending==ff4::DisplayModeServices::Wait{0x109,expected.pc,66734} && display.state->requests==2 && display.state->completions==1 && !display.state->refused &&
            !display.complete(threads,rt.cpu()),"retained request and no premature display completion");return expected;
    }
};
int main(){try{
    Fixture f;const auto expected=f.stage();check(f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100 && f.threads.threads.at(0x109).delay_until==66734 && f.threads.timer_serial==2,"real handoff selects Main and parks display owner");
    f.rt.invoke_import("ThreadManForUser",0x82826f70,f.rt.cpu());
    check(!f.threads.resume_idle_at_next_timer(f.rt,50868) && f.threads.virtual_us==50050 && !f.display.complete(f.threads,f.rt.cpu()),"earlier external input horizon cannot be skipped");
    const auto loader=f.threads.resume_idle_at_next_timer(f.rt,66685);check(loader && loader->to==0x102 && f.threads.virtual_us==66684 && !f.display.complete(f.threads,f.rt.cpu()),"earlier loader timer selected before display deadline");
    f.rt.invoke_import("ThreadManForUser",0x82826f70,f.rt.cpu());const auto owner=f.threads.resume_idle_at_next_timer(f.rt);
    check(owner && owner->to==0x109 && f.threads.virtual_us==66734 && ff4::ThreadServices::same_context(f.rt.cpu(),expected) && f.display.complete(f.threads,f.rt.cpu()) &&
        !f.display.state->pending && f.display.state->completions==2 && !f.display.complete(f.threads,f.rt.cpu()),"real owner wake and exactly-once display completion");
    for(unsigned test=0;test<18;++test){Fixture bad(test!=5);
        if(test==0)bad.irq=false;
        if(test==1)bad.callback=0x109;
        if(test==2)bad.threads.timer_serial=UINT64_MAX;
        if(test==3)bad.threads.ready_queue.push_back(0x100);
        if(test==4)bad.threads.threads.at(0x100).ready=false;
        if(test==6)bad.threads.allow_wait_switches=false;
        if(test==7)bad.threads.threads.at(0x102).delay_until=50050;
        if(test==8)bad.rt.cpu().set_gpr(31,0);
        if(test==9)bad.display.state->pending=ff4::DisplayModeServices::Wait{0x109,0x08810004,66734};
        if(test==10)bad.threads.threads.at(0x100).waiting_semaphore=0x4000;
        if(test==11)bad.rt.cpu().set_gpr(5,640);
        if(test==12)bad.threads.allow_multiple_timers=false;
        if(test==13)bad.threads.ready_id=0x102;
        if(test==14)bad.threads.threads.at(0x100).started=false;
        if(test==15)bad.threads.threads.at(0x102).timer_order=0;
        if(test==16)bad.threads.threads.at(0x109).running=false;
        if(test==17){auto duplicate=bad.threads.threads.at(0x102);duplicate.delay_until=66685;bad.threads.threads.emplace(0x104,duplicate);}
        const auto cpu=bad.rt.cpu();const auto ram=bad.rt.memory().bytes(),vram=bad.rt.memory().vram_bytes();const auto mode=bad.display.state->mode;const auto wait=bad.display.state->pending;
        const auto serial=bad.threads.timer_serial;std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:bad.threads.threads)contexts.emplace(id,t.context);
        bad.rt.invoke_import("sceDisplay",0x0e20f177,bad.rt.cpu());
        check(bad.rt.stopped() && ff4::ThreadServices::same_context(bad.rt.cpu(),cpu) && bad.rt.memory().bytes()==ram && bad.rt.memory().vram_bytes()==vram &&
            bad.threads.virtual_us==50050 && bad.threads.timer_serial==serial && !bad.threads.delays && !bad.threads.pending_handoff && !bad.threads.pending_idle_delay &&
            bad.display.state->mode==mode && bad.display.state->pending==wait && bad.display.state->requests==1 && bad.display.state->completions==1 && bad.display.state->refused==1,"atomic malformed/disabled ready-peer refusal");
        for(const auto &[id,t]:bad.threads.threads)check(ff4::ThreadServices::same_context(t.context,contexts.at(id)),"refused request preserves every saved context");
    }
    std::cout<<"Display mode ready-peer wait:exact staged handoff, Main selection, earlier input/loader ordering, owner wake, single completion and18 atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}}
