#include "utility-module-services.hpp"
#include <iostream>
#include <tuple>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static bool same_blocks(const ff4::UserMemory &a,const ff4::UserMemory &b){
    if(a.begin!=b.begin || a.end!=b.end || a.blocks.size()!=b.blocks.size())return false;
    for(const auto &[at,block]:a.blocks){const auto found=b.blocks.find(at);
        if(found==b.blocks.end() || found->second.size!=block.size || found->second.owner!=block.owner)return false;}
    return true;
}
static bool same_thread(const ff4::DormantThread &a,const ff4::DormantThread &b){
    return ff4::ThreadServices::same_context(a.context,b.context) &&
        std::tie(a.ready,a.running,a.sleeping,a.started,a.waiting_semaphore,a.waiting_umd,a.waiting_controller,a.delay_until,a.vblank_wait,a.timer_order,a.wakeup_count)==
        std::tie(b.ready,b.running,b.sleeping,b.started,b.waiting_semaphore,b.waiting_umd,b.waiting_controller,b.delay_until,b.vblank_wait,b.timer_order,b.wakeup_count);
}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::UtilityModuleServices modules;bool irq=true;unsigned callback=0;
    Fixture(){
        threads.memory=ff4::UserMemory{0x08820000,0x08840000};
        check(threads.memory.reserve(0x08820000,0x2000,"game partition"),"fixture occupied range");
        threads.virtual_us=66684;threads.timer_serial=2;threads.allow_idle_delay=true;threads.allow_wait_switches=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto id){return callback==id;};
        for(const auto id:{0x100u,0x102u,0x109u}){
            ff4::DormantThread t{"atrac-load",0x08810000+(id-0x100)*0x100,0x20,0,0,0x09e00000+(id-0x100)*0x1000,0x1000};
            t.started=true;t.running=id==0x102;t.context.pc=t.entry;t.context.gpr[31]=t.entry+4;t.context.gpr[29]=t.stack_base+0xf00;
            if(id!=0x102){t.delay_until=66734;t.timer_order=id==0x109?1:2;t.vblank_wait=id==0x100;}
            threads.threads.emplace(id,t);
        }
        rt.cpu()=threads.threads.at(0x102).context;rt.cpu().set_gpr(4,0x302);rt.cpu().set_gpr(2,0xcafebabe);
        rt.cpu().set_fpr_bits(2,0x7fc12345);rt.cpu().vfpu_ctrl[0]=0x4567;
        std::vector<std::uint8_t> dirty(0x20000,0xa5);rt.memory().copy_in(0x08820000,dirty);
        modules.state->loaded={0x300,0x301};modules.enable_atrac_load_state();modules.bind_timed(rt,threads,25000);
        rt.register_function(rt.cpu().pc,[](auto &runtime,auto &cpu){runtime.invoke_import("sceUtility",0x2a2b3de0,cpu);},"ATRAC load fixture");
    }
    void call(){rt.run(0x08810200,1);}
    void reset_fixture_wait(){ // Synthetic caller reset, never used by the game host.
        threads.pending_idle_delay.reset();threads.pending_handoff.reset();rt.cpu()=threads.threads.at(0x102).context;
        rt.cpu().pc=0x08810200;rt.cpu().set_gpr(2,0xcafebabe);rt.cpu().set_gpr(4,0x302);
    }
    void refuse(const std::string &reason){
        const auto cpu=rt.cpu();const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto prior=threads;
        const auto loaded=modules.state->loaded;const auto record=modules.state->atrac;
        const auto loads=modules.state->loads,duplicates=modules.state->duplicates;
        call();
        check(rt.stop_reason()==reason && ff4::ThreadServices::same_context(rt.cpu(),cpu) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,
            "atomic refusal CPU/RAM/VRAM");
        check(same_blocks(threads.memory,prior.memory) && modules.state->loaded==loaded && modules.state->atrac==record &&
            modules.state->loads==loads && modules.state->duplicates==duplicates && threads.virtual_us==prior.virtual_us && threads.timer_serial==prior.timer_serial &&
            threads.delays==prior.delays && threads.expired_delays==prior.expired_delays && threads.vblank_waits==prior.vblank_waits &&
            threads.idle_resumes==prior.idle_resumes && threads.completed_handoffs==prior.completed_handoffs && threads.completed_wait_switches==prior.completed_wait_switches &&
            threads.ready_queue==prior.ready_queue && threads.ready_id==prior.ready_id && !threads.pending_idle_delay && !threads.pending_handoff,
            "refusal retains allocation/module/scheduler state");
        for(const auto &[id,t]:threads.threads)check(same_thread(t,prior.threads.at(id)),"refusal retains every thread context and wait");
    }
};
struct Backend:ff4::UtilityModuleBackend{bool initialize()override{return true;}};
int main(){try{
    {Fixture f;auto expected=f.rt.cpu();expected.set_gpr(2,0);expected.pc=expected.gpr[31];
        auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();
        std::fill(ram.begin()+0x08822000-psprecomp::GuestMemory::kPhysicalBase,ram.begin()+0x08822600-psprecomp::GuestMemory::kPhysicalBase,0);
        f.call();
        check(f.rt.stop_reason()=="Idle delay pending" && ff4::ThreadServices::same_context(f.rt.cpu(),expected) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,
            "load clears only six contexts and returns exact delayed CPU");
        check(f.modules.state->atrac==ff4::UtilityModuleServices::AtracLoadRecord{0x08822000} && f.modules.state->loaded==std::set<unsigned>{0x300,0x301,0x302} &&
            f.modules.state->loads==1 && f.modules.state->backends.empty() && f.threads.memory.blocks.at(0x08822000).size==0x8000 &&
            f.threads.memory.blocks.at(0x08822000).owner==ff4::UtilityModuleServices::atrac_owner && f.threads.memory.blocks.size()==2 &&
            f.threads.virtual_us==66684 && f.threads.timer_serial==2 && !f.threads.delays && f.threads.pending_idle_delay &&
            f.threads.pending_idle_delay->deadline==91684 && f.threads.pending_idle_delay->order==3,"real allocation/metadata and25000us wait");
        check(!f.threads.resume_idle_at_next_timer(f.rt,66734) && f.threads.virtual_us==66684,"external display boundary prevents timer leap");
        const auto event=f.threads.resume_idle_at_next_timer(f.rt,67552);
        check(event && event->from==0x102 && event->to==0x109 && f.threads.virtual_us==66734 && f.threads.threads.at(0x102).delay_until==91684 &&
            f.threads.ready_queue==std::deque<unsigned>{0x100} && f.threads.expired_delays==1 && f.threads.expired_vblank_waits==1 &&
            f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"earlier display/Main timers release before loader and input");
        const auto cpu=f.rt.cpu();
        for(const auto nid:{0x0e2a73abu,0x36faabfbu,0x61eb33f5u,0x6a8c3cd5u,0x780f88d1u,0x868120b5u,0x9ae849a7u,0xa2bba8beu,0xb3b5d042u,0xeca32a99u}){
            f.rt.invoke_import("sceAtrac3plus",nid,f.rt.cpu());
            check(f.rt.stop_reason().starts_with("Missing HLE import sceAtrac3plus::") && ff4::ThreadServices::same_context(f.rt.cpu(),cpu) &&
                f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"module load does not fabricate any of FFIV's ten ATRAC APIs");}
        f.rt.invoke_import("sceUtility",0xe49bfe92,f.rt.cpu());
        check(f.rt.stop_reason().starts_with("Missing HLE import sceUtility::"),"unload remains explicit unsupported");}
    {Fixture f;f.call();f.reset_fixture_wait();f.rt.memory().store32(0x08822000,0x12345678);
        const auto ram=f.rt.memory().bytes();const auto memory=f.threads.memory;f.call();
        check(f.rt.cpu().gpr[2]==ff4::UtilityModuleServices::already_loaded && f.rt.stop_reason()=="Idle delay pending" &&
            f.rt.memory().bytes()==ram && same_blocks(memory,f.threads.memory) && f.modules.state->loads==1 && f.modules.state->duplicates==1 &&
            f.threads.pending_idle_delay->deadline==91684,"duplicate preserves live context bytes and never reallocates");}
    {Fixture f;f.call();f.reset_fixture_wait();f.irq=false;f.refuse("Utility module timed wait unsupported: 0x00000302");}
    {Fixture f;f.threads.threads.at(0x100).delay_until.reset();f.threads.threads.at(0x100).vblank_wait=false;f.threads.threads.at(0x100).timer_order=0;
        f.threads.threads.at(0x100).ready=true;f.threads.ready_queue={0x100};f.threads.ready_id=0x100;f.call();
        check(f.rt.stop_reason()=="Thread wait switch pending" && f.threads.pending_handoff && f.threads.pending_handoff->to==0x100 &&
            f.threads.pending_handoff->deadline==91684 && f.threads.delays==1 && f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100 &&
            f.threads.threads.at(0x102).delay_until==91684 && f.threads.virtual_us==66684,"ready-peer timed-result handoff");}
    for(unsigned fault=0;fault<12;++fault){Fixture f;
        if(fault==0)f.irq=false;
        if(fault==1)f.callback=0x109;
        if(fault==2)f.threads.allow_idle_delay=false;
        if(fault==3)f.threads.allow_multiple_timers=false;
        if(fault==4)f.rt.cpu().set_gpr(31,3);
        if(fault==5)f.threads.allow_wait_switches=false;
        if(fault==6)f.threads.threads.at(0x100).timer_order=1;
        if(fault==7)f.threads.threads.at(0x109).delay_until=66684;
        if(fault==8)f.threads.threads.at(0x109).started=false;
        if(fault==9)f.threads.threads.at(0x109).sleeping=true;
        if(fault==10)f.threads.ready_id=0x100;
        if(fault==11)f.threads.timer_serial=UINT64_MAX;
        f.refuse("Utility module timed wait unsupported: 0x00000302");}
    {Fixture f;f.modules.state->loaded.erase(0x300);f.refuse("Utility module dependency unavailable: 0x00000300");}
    {Fixture f;f.threads.memory=ff4::UserMemory{0x08820000,0x08821000};f.refuse("ATRAC module allocation unavailable");}
    {Fixture f;f.threads.memory=ff4::UserMemory{0x1000,0x11000};f.refuse("ATRAC module allocation unavailable");}
    {Fixture f;f.threads.memory=ff4::UserMemory{0x04000000,0x04010000};f.refuse("ATRAC module allocation unavailable");}
    {Fixture f;f.threads.memory=ff4::UserMemory{0x48820000,0x48840000};f.refuse("ATRAC module allocation unavailable");}
    {Fixture f;f.modules.bind(f.rt);f.refuse("ATRAC module shared allocator unavailable");}
    for(unsigned fault=0;fault<6;++fault){Fixture f;f.call();f.reset_fixture_wait();
        if(fault==0)f.modules.state->atrac.reset();
        if(fault==1)f.modules.state->loaded.erase(0x302);
        if(fault==2)f.modules.state->atrac->version=0x101;
        if(fault==3)f.threads.memory.blocks.at(0x08822000).owner="someone else";
        if(fault==4)f.threads.memory.release(0x08822000);
        if(fault==5)f.threads.memory.end=0x08823000;
        f.refuse("ATRAC module load state inconsistent");}
    {Fixture f;bool refused=false;try{f.modules.enable_atrac_load_state();}catch(const std::runtime_error &){refused=true;}check(refused,"duplicate opt-in refused");
        refused=false;try{f.modules.provide(0x302,std::make_shared<Backend>());}catch(const std::runtime_error &){refused=true;}check(refused,"conflicting provider refused");
        ff4::UtilityModuleServices other;other.provide(0x302,std::make_shared<Backend>());refused=false;
        try{other.enable_atrac_load_state();}catch(const std::runtime_error &){refused=true;}check(refused,"existing provider blocks load contract");}
    std::cout<<"ATRAC module load: shared32KiB ownership, version/BSS, exact1536-byte clear, timed idle/peer/duplicate, earlier display timers, ten unbound FFIV APIs and25 atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
