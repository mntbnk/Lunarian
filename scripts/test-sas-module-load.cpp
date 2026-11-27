#include "utility-module-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::UtilityModuleServices modules;bool irq=true;unsigned callback=0;
    Fixture(){
        threads.virtual_us=41684;threads.timer_serial=2;threads.allow_idle_delay=true;threads.allow_wait_switches=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return irq;};threads.has_pending_callbacks=[this](auto uid){return callback==uid;};
        for(const auto uid:{0x100u,0x102u,0x109u}){
            ff4::DormantThread t{"sas-load",0x08810000+(uid-0x100)*0x100,0x20,0,0,0x09e00000+(uid-0x100)*0x1000,0x1000};
            t.started=true;t.running=uid==0x102;t.context.pc=t.entry;t.context.gpr[31]=t.entry+4;t.context.gpr[29]=t.stack_base+0xf00;
            if(uid!=0x102){t.delay_until=50050;t.vblank_wait=true;t.timer_order=uid==0x100?1:2;}
            threads.threads.emplace(uid,t);
        }
        rt.cpu()=threads.threads.at(0x102).context;rt.cpu().set_gpr(2,0x301);rt.cpu().set_gpr(4,0x301);rt.cpu().set_fpr_bits(2,0x7fc12345);
        modules.enable_sascore_load_state();modules.bind_timed(rt,threads,25000);
    }
    void call(bool refused=false,unsigned result=0){
        const auto before=rt.cpu();auto expected=before;if(!refused){expected.set_gpr(2,result);expected.pc=before.gpr[31];}
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto loaded=modules.state->loaded;
        rt.invoke_import("sceUtility",0x2a2b3de0,rt.cpu());
        check(ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            threads.virtual_us==41684 && threads.timer_serial==2 && !threads.delays && !threads.expired_delays && !threads.vblank_waits &&
            !threads.pending_handoff && threads.current_id()==0x102 && modules.state->backends.empty(),"load exact CPU/RAM/VRAM/time and no guest-core initialization");
        if(refused)check(rt.stop_reason()=="Utility module timed wait unsupported: 0x00000301" && !threads.pending_idle_delay &&
            modules.state->loaded==loaded && !modules.state->loads && !modules.state->duplicates,"unsafe load atomic refusal");
        else check(rt.stop_reason()=="Idle delay pending" && threads.pending_idle_delay && threads.pending_idle_delay->deadline==66684 &&
            threads.pending_idle_delay->from==0x102 && !threads.pending_idle_delay->vblank && threads.pending_idle_delay->order==3 &&
            modules.state->loaded.contains(0x301),"real load state and exact-duration staged result");
    }
};
struct Backend:ff4::UtilityModuleBackend {bool initialize()override{return true;}};
int main(){try{
    {Fixture f;f.call();check(f.modules.state->loads==1 && f.modules.state->loaded==std::set<unsigned>{0x301},"SAS module has no AVCODEC dependency");
        check(!f.threads.resume_idle_at_next_timer(f.rt,50050) && f.threads.virtual_us==41684 && f.threads.pending_idle_delay,
            "coincident external framebuffer blocks skipping its event");
        const auto cpu=f.rt.cpu();const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();
        f.rt.invoke_import("sceSasCore",0x42778a9f,f.rt.cpu());
        check(f.rt.stop_reason().starts_with("Missing HLE import sceSasCore::") && ff4::ThreadServices::same_context(f.rt.cpu(),cpu) &&
            f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"load state does not silently bind or initialize a SAS core");}
    {Fixture f;f.modules.state->loaded.insert(0x301);f.call(false,ff4::UtilityModuleServices::already_loaded);
        check(!f.modules.state->loads && f.modules.state->duplicates==1,"duplicate retains delayed already-loaded result");}
    for(unsigned fault=0;fault<10;++fault){Fixture f;
        if(fault==0)f.irq=false;
        if(fault==1)f.callback=0x109;
        if(fault==2)f.threads.allow_idle_delay=false;
        if(fault==3)f.threads.allow_multiple_timers=false;
        if(fault==4)f.rt.cpu().set_gpr(31,3);
        if(fault==5)f.threads.allow_wait_switches=false;
        if(fault==6)f.threads.threads.at(0x100).timer_order=2;
        if(fault==7)f.threads.threads.at(0x100).delay_until=41684;
        if(fault==8)f.threads.threads.at(0x109).started=false;
        if(fault==9)f.threads.threads.at(0x109).sleeping=true;
        f.call(true);
    }
    {Fixture f;bool refused=false;try{f.modules.enable_sascore_load_state();}catch(const std::runtime_error &){refused=true;}check(refused,"duplicate contract refused");
        refused=false;try{f.modules.provide(0x301,std::make_shared<Backend>());}catch(const std::runtime_error &){refused=true;}check(refused,"contract/provider conflict refused");
        ff4::UtilityModuleServices other;other.provide(0x301,std::make_shared<Backend>());refused=false;
        try{other.enable_sascore_load_state();}catch(const std::runtime_error &){refused=true;}check(refused,"provider/contract conflict refused");}
    {Fixture f;ff4::UtilityModuleServices unavailable;unavailable.enable_sascore_load_state();unavailable.bind(f.rt);const auto cpu=f.rt.cpu();
        f.rt.invoke_import("sceUtility",0x2a2b3de0,f.rt.cpu());check(f.rt.stop_reason()=="Utility module load timing unavailable: 0x00000301" &&
            ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && unavailable.state->loaded.empty(),"load state requires timing");}
    std::cout<<"SASCORE load state: real ownership/duplicate, last-thread25000us wait, external framebuffer guard, no SAS-core APIs and10 atomic scheduling refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
