#include "semaphore-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::CallbackServices callbacks;
    ff4::SemaphoreServices semaphores{threads,callbacks,{}};bool irq=true;unsigned callback=0;
    Fixture(){
        threads.allow_wait_switches=true;threads.allow_priority_handoff=true;threads.allow_idle_semaphore=true;threads.allow_multiple_timers=true;
        threads.virtual_us=16800;threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto id){return id==callback;};
        ff4::DormantThread owner{"semaphore-owner",0x08810000,0x10,0,0,0x09e00000,0x1000};owner.started=true;owner.running=true;
        owner.context.pc=0x08810000;owner.context.gpr[31]=0x08810004;owner.context.gpr[29]=0x09e00f00;
        owner.context.set_fpr_bits(8,0x7fc12345);owner.context.vfpu[21]=std::bit_cast<float>(0x7fc54321u);
        threads.threads.emplace(0x106,owner);
        unsigned order=0;for(auto [id,deadline]:{std::pair{0x100u,17684ull},{0x109u,33367ull},{0x102u,41684ull}}){
            auto peer=owner;peer.name="timer-peer";peer.running=false;peer.priority=0x20;
            peer.context.pc=0x08820000+4*order;peer.context.gpr[31]=0x08830004+4*order;peer.delay_until=deadline;peer.timer_order=++order;
            threads.threads.emplace(id,peer);
        }
        threads.timer_serial=order;semaphores.bind(rt);
        constexpr char name[]="idle-gate";for(unsigned i=0;i<sizeof(name);++i)rt.memory().store8(0x08804000+i,name[i]);
        rt.cpu().set_gpr(4,0x08804000);rt.cpu().set_gpr(5,0);rt.cpu().set_gpr(6,0);rt.cpu().set_gpr(7,1);
        rt.invoke_import("ThreadManForUser",0xd6da4ba1,rt.cpu());check(rt.cpu().gpr[2]==0x4000,"actual empty binary semaphore created");
        rt.cpu()=owner.context;rt.cpu().set_gpr(4,0x4000);rt.cpu().set_gpr(5,1);rt.cpu().set_gpr(6,0);
        rt.memory().store32(0x04000000,0x12345678);
    }
    void wait(bool refused=false){
        auto expected=rt.cpu();if(!refused){expected.set_gpr(2,0);expected.pc=expected.gpr[31];}
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto saved=threads.threads.at(0x106).context;
        auto expected_waiters=semaphores.objects.at(0x4000).waiters;expected_waiters.push_back(0x106);
        rt.invoke_import("ThreadManForUser",0x4e3a1105,rt.cpu());
        check(rt.stopped() && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.virtual_us==16800,"idle semaphore CPU/RAM/VRAM and no time jump");
        const auto &sem=semaphores.objects.at(0x4000);
        if(refused)check(!threads.pending_idle_semaphore && sem.waiters.empty() && !sem.count && !semaphores.blocks && ff4::ThreadServices::same_context(saved,threads.threads.at(0x106).context),"idle semaphore refusal atomic");
        else check(rt.stop_reason()=="Idle semaphore wait pending" && threads.pending_idle_semaphore==ff4::ThreadServices::IdleSemaphore{0x106,0x4000} &&
            sem.waiters==expected_waiters && !sem.count && semaphores.blocks==1 && !threads.threads.at(0x106).waiting_semaphore,"token not granted; waiter staged exactly once");
    }
};
int main(){try{
    Fixture f;f.wait();const auto waiter=f.rt.cpu();const auto timer=f.threads.threads.at(0x100).context;
    check(!f.threads.complete_handoff(f.rt),"staged idle wait cannot masquerade as ready-peer handoff");
    check(!f.threads.resume_idle_at_next_timer(f.rt,17502) && f.threads.virtual_us==16800 && f.threads.pending_idle_semaphore && ff4::ThreadServices::same_context(f.rt.cpu(),waiter),"earlier input event cannot be skipped");
    const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
    const auto event=f.threads.resume_idle_at_next_timer(f.rt);
    check(event && event->from==0x106 && event->to==0x100 && event->wait==ff4::ThreadServices::WaitKind::semaphore && event->resource==0x4000 && !event->deadline &&
        f.threads.virtual_us==17684 && f.threads.threads.at(0x106).waiting_semaphore==0x4000 && !f.threads.pending_idle_semaphore &&
        ff4::ThreadServices::same_context(f.rt.cpu(),timer) && f.threads.threads.at(0x109).delay_until==33367 &&
        f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"real park, earliest timer and preserved display/RAM/VRAM");
    f.rt.cpu().set_gpr(4,0x4000);f.rt.cpu().set_gpr(5,1);
    f.rt.invoke_import("ThreadManForUser",0x3f53e640,f.rt.cpu());
    check(f.rt.stop_reason()=="Priority handoff pending" && f.semaphores.objects.at(0x4000).waiters.empty() && !f.semaphores.objects.at(0x4000).count &&
        f.semaphores.wakes==1 && f.semaphores.signals==1 && f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x106 &&
        ff4::ThreadServices::same_context(f.rt.cpu(),waiter) && f.threads.threads.at(0x100).ready,"actual signal grants token once and resumes original waiter context");
    for(unsigned test=0;test<8;++test){Fixture bad;
        if(test==0)bad.threads.allow_idle_semaphore=false;
        if(test==1)bad.irq=false;
        if(test==2)bad.callback=0x106;
        if(test==3)bad.threads.threads.at(0x100).delay_until=16800;
        if(test==4)bad.threads.threads.at(0x109).timer_order=1;
        if(test==5)bad.threads.threads.at(0x100).ready=true;
        if(test==6)bad.rt.cpu().set_gpr(31,0);
        if(test==7)bad.threads.allow_multiple_timers=false;
        bad.wait(true);
    }
    Fixture invalid;invalid.wait();invalid.threads.pending_idle_semaphore->resource=0;
    check(!invalid.threads.resume_idle_at_next_timer(invalid.rt) && invalid.threads.virtual_us==16800,"corrupt staged resource refuses commit");
    Fixture fifo;auto predecessor=fifo.threads.threads.at(0x106);predecessor.running=false;predecessor.priority=0x40;predecessor.waiting_semaphore=0x4000;
    fifo.threads.threads.emplace(0x107,predecessor);fifo.semaphores.objects.at(0x4000).waiters.push_back(0x107);fifo.wait();
    check(fifo.threads.resume_idle_at_next_timer(fifo.rt).has_value(),"FIFO fixture timer selection");
    fifo.rt.cpu().set_gpr(4,0x4000);fifo.rt.cpu().set_gpr(5,1);fifo.rt.invoke_import("ThreadManForUser",0x3f53e640,fifo.rt.cpu());
    check(fifo.semaphores.objects.at(0x4000).waiters==std::deque<unsigned>{0x106} && fifo.threads.threads.at(0x107).ready &&
        fifo.threads.threads.at(0x106).waiting_semaphore==0x4000 && fifo.semaphores.wakes==1,"earlier FIFO waiter receives first real signal");
    std::cout<<"Idle semaphore: actual tokenless queue, atomic park/timer/external ordering, real signal and priority wake, exact saved CPU/RAM/VRAM, eight refusals and corrupt-resource guard passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
