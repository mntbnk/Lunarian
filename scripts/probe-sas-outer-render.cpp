#include "sas-idle-render.hpp"
#include "sas-vag-timing.hpp"
#include "lwmutex-services.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
using S=ff4::SasCoreServices;using J=ff4::SasRenderJob;using E=ff4::SasEnvelope;
static constexpr unsigned core=0x08b08980,flag=0x08af93f0,ret=0x09ffe000,out=0x08840000,source=0x08850000;
static unsigned stack=0x09fff000;
static constexpr unsigned mutex=0x08af7f24,busy=0x08af7f20,count=0x08af720c,rows=0x08af7220,state=0x08af1830;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char **argv){try{
    if(argc<2 || argc>3 || (argc==3 && std::string(argv[2])!="--idle" && std::string(argv[2])!="--timing222"))throw std::runtime_error("usage: probe-sas-outer-render elf [--idle|--timing222]");
    const bool idle=argc==3;
    const bool timing222=idle && std::string(argv[2])=="--timing222";
    psprecomp::Runtime rt;auto &mem=rt.memory();S service;service.enable_guarded_probe_core();service.bind(rt);J job;
    ff4::ThreadServices threads;ff4::SasIdleRender idle_driver(threads);
    bool dispatch=true,pending_callback=false;std::optional<std::uint64_t> test_latency=400;
    std::optional<ff4::SasUnityVagTiming::Clock> test_clock=ff4::SasUnityVagTiming::Clock{222,222,111};
    if(idle){
        threads.allow_user_workers=true;threads.allow_wait_switches=true;
        threads.can_handoff=[&]{return dispatch;};threads.has_pending_callbacks=[&](auto){return pending_callback;};
        threads.bind(rt);threads.bind_start(rt);
        idle_driver.latency=[&](const auto &){return test_latency;};
        if(timing222){
            idle_driver.latency=[&](const auto &c){return ff4::SasUnityVagTiming::estimate(c,test_clock);};
            idle_driver.latency_identity=[&]{return ff4::SasUnityVagTiming::profile_token(test_clock);};
        }
    }
    ff4::LwMutexServices locks;locks.current_thread=[&] {return idle?threads.current_id().value_or(0):0x123u;};locks.bind(rt);
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);const auto reloc=elf.load_and_relocate(mem);
    check(!reloc.invalid && !reloc.unsupported,"ELF relocation failed");psprecomp::register_generated_functions(rt);
    rt.register_function(ret,[](auto &rt,auto &){rt.stop("Outer caller returned");},"probe_return");
    std::array<std::uint8_t,3616> poison;poison.fill(0xa5);mem.copy_in(core,poison);mem.store32(flag,0);
    auto ram=[&]{return mem.bytes();};
    auto setup=[&](std::vector<unsigned> args){
        auto &cpu=rt.cpu();for(unsigned i=1;i<32;++i)cpu.gpr[i]=0x12340000+i;
        for(unsigned i=0;i<32;++i)cpu.set_fpr_bits(i,0x7fc00000+i);
        for(unsigned i=0;i<args.size();++i)cpu.gpr[4+i]=args[i];
        cpu.gpr[29]=stack;cpu.gpr[31]=ret;
    };
    auto call=[&](unsigned entry,std::vector<unsigned> args){setup(args);rt.run(entry,10000);
        check(rt.stop_reason()=="Outer caller returned" && !rt.cpu().gpr[2],"real setup call failed");};
    call(0x08a27818,{64});
    std::array<std::uint8_t,32> vag;vag.fill(0x44);vag[0]=vag[16]=0;vag[1]=6;vag[17]=3;mem.copy_in(source,vag);
    call(0x08a279cc,{0,4096,4096,0,0});call(0x08a2f318,{core,0,15,E::maximum,0,0,E::maximum/2});
    call(0x08a2f358,{core,0,E::maximum});call(0x08a27a80,{0,source,32,1});call(0x08a27918,{0});
    mem.store32(out+2048,0x74736574);mem.store8(out+2052,0);
    J::Caller owner{0x123,7};
    if(idle){
        setup({out+2048,0x08a212e0,0x20,0x4000,0,0});rt.run(0x08a2f7d0,10000);
        const auto id=rt.cpu().gpr[2];check(rt.stop_reason()=="Outer caller returned" && threads.threads.contains(id),"modeled PSP thread creation failed");
        call(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"modeled thread activation failed");
        psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);
        stack=threads.threads.at(id).context.gpr[29];owner={id,psprecomp::runtime_thread_switch_generation()};
    }
    call(0x08a2f848,{mutex,out+2048,0,0,0});check(locks.creates==1 && !mem.load32(mutex),"real mutex creation failed");
    // Explicit sound-manager fixture: valid state and two inactive control
    // rows. The actual update helper runs its skip paths; active updates are
    // not supplied with fabricated helper implementations.
    mem.store32(state,0);mem.store32(count,2);
    std::array<std::uint8_t,0xd0> table;table.fill(0xa5);table[1]=table[0x69]=0;mem.copy_in(rows,table);
    bool mixing=false;unsigned render_calls=0;std::uint64_t now=100,deadline=500;
    auto pending=[&]{return idle?idle_driver.pending():job.pending();};
    for(unsigned nid:{0xa3589d81u,0x50a14dfcu})rt.register_hle("sceSasCore",nid,[&,nid](auto &rt,auto &cpu){
        ++render_calls;const auto frame=mixing?0xa0u:0x90u;
        check(nid==(mixing?0x50a14dfcu:0xa3589d81u) && cpu.gpr[29]==stack-frame-16 &&
            cpu.gpr[31]==(mixing?0x08a2780cu:0x08a277a8u) && mem.load32(cpu.gpr[29])==(mixing?0x08a21414u:0x08a21330u),"unreviewed nested wrapper continuation");
        check(mem.load32(mutex)==1 && mem.load32(mutex+4)==owner.thread && mem.load32(busy)==1,"actual caller must hold registered lock while rendering");
        if(S::overlaps(cpu.gpr[5],256,stack-frame-48,frame+48) || S::overlaps(cpu.gpr[5],256,mutex,32)){
            rt.stop("Outer render output overlaps protected caller/lock");return;
        }
        ff4::SasPcmMixer::Output output{cpu.gpr[5],64};
        if(mixing){output.include_input=true;output.input_left=cpu.gpr[6];output.input_right=cpu.gpr[7];}
        if(idle){idle_driver.request(rt,service,core,output);return;}
        job.prepare(rt,service,core,owner,output,now,deadline);rt.stop("Outer diagnostic render pending");
    });
    auto put=[](auto &bytes,unsigned address,unsigned value){for(unsigned b=0;b<4;++b)bytes[address-psprecomp::GuestMemory::kPhysicalBase+b]=(value>>(8*b))&255;};
    auto run=[&](bool mix){
        mixing=mix;mem.store32(busy,1);if(mix){mem.store16(out,1000);mem.store16(out+2,2000);}
        setup(mix?std::vector<unsigned>{out,2048,1024}:std::vector<unsigned>{out});
        const auto initial=rt.cpu();const auto before=service.state->cores;auto expected=ram();
        const auto frame=mix?0xa0u:0x90u,base=stack-frame;
        for(unsigned reg:{16u,17u})put(expected,base+0x80+(reg-16)*4,initial.gpr[reg]);
        if(mix){put(expected,base+0x88,initial.gpr[18]);put(expected,base+0x8c,initial.gpr[19]);}
        put(expected,base+(mix?0x90:0x88),ret);
        put(expected,base-32,initial.gpr[16]);put(expected,base-28,out);
        put(expected,base-24,mix?2048:initial.gpr[18]);put(expected,base-20,mix?1024:initial.gpr[19]);
        put(expected,base-16,mix?0x08a21414:0x08a21330);put(expected,mutex,1);put(expected,mutex+4,owner.thread);
        const auto old_locks=locks.locks,old_unlocks=locks.unlocks,old_calls=render_calls;
        const auto old_time=threads.virtual_us;const auto expected_delay=timing222?174u:400u;
        rt.run(mix?0x08a213ac:0x08a212e0,10000);
        check(rt.stop_reason()==(idle?"SAS exclusive idle render pending":"Outer diagnostic render pending") && pending() && render_calls==old_calls+1 &&
            locks.locks==old_locks+1 && locks.unlocks==old_unlocks && ram()==expected && service.state->cores==before,"actual caller must stop with exact stack/lock writes and no output/voice advance");
        const auto continuation=rt.cpu().gpr[31];
        if(idle){
            check(!threads.current_id() && !threads.threads.at(owner.thread).running && threads.threads.at(owner.thread).delay_until==old_time+expected_delay &&
                threads.virtual_us==old_time,"actual scheduler record must wait without early clock/output advance");
            if(timing222){
                test_clock.reset();const auto context=rt.cpu();const auto memory=ram();
                check(!idle_driver.resume() && pending() && threads.virtual_us==old_time && ram()==memory && service.state->cores==before && ff4::ThreadServices::same_context(rt.cpu(),context),
                    "unknown clock while pending must not complete an estimated job");
                test_clock=ff4::SasUnityVagTiming::Clock{333,333,166};
                check(!idle_driver.resume() && pending() && threads.virtual_us==old_time && ram()==memory && service.state->cores==before && ff4::ThreadServices::same_context(rt.cpu(),context),
                    "unsupported changed clock must not complete an estimated job");
                test_clock=ff4::SasUnityVagTiming::Clock{222,222,111};
            }
            check(idle_driver.resume() && threads.current_id()==owner.thread && threads.virtual_us==old_time+expected_delay &&
                !threads.threads.at(owner.thread).delay_until && rt.cpu().pc==continuation,"idle completion must expire event and restore checked caller PC");
            check(!idle_driver.resume(),"idle completion cannot repeat");
        }else job.complete(owner,deadline);
        check(mem.load32(mutex)==1 && mem.load32(mutex+4)==owner.thread && mem.load32(busy)==1,"job completion must not unlock the caller's mutex");
        for(unsigned i=0;i<256;++i)expected[out-psprecomp::GuestMemory::kPhysicalBase+i]=mem.load8(out+i);
        check(mix?(mem.load16(out)==16884):mem.load16(out+33*4)==16384,"outer caller job must render actual decoded/input-mixed samples");
        // Explicit fixture dispatch resumes the inner wrapper, which returns
        // into the real outer caller: unlock, height query/copy and epilogue.
        rt.run(continuation,10000);
        put(expected,mutex,0);put(expected,mutex+4,0);put(expected,busy,0);
        put(expected,base-16,mix?0x08a2143c:0x08a21358);
        for(unsigned voice=0;voice<32;++voice)put(expected,base+voice*4,voice?0:E::maximum);
        put(expected,rows+4,E::maximum);put(expected,rows+0x68+4,0);
        check(rt.stop_reason()=="Outer caller returned" && !rt.cpu().gpr[2] && rt.cpu().gpr[29]==stack && rt.cpu().gpr[31]==ret &&
            locks.unlocks==old_unlocks+1 && render_calls==old_calls+1 && ram()==expected,"real outer unlock/query/height-copy/epilogue must match exact expected writes");
        for(unsigned reg=16;reg<=23;++reg)check(rt.cpu().gpr[reg]==initial.gpr[reg],"outer caller must restore callee-saved registers");
        check(mem.load32(rows+4)==E::maximum && !mem.load32(rows+0x6c),"real height-copy rows must show completed voice and inactive voice");
        now+=1000;deadline+=1000;
    };
    run(false);run(true);
    setup({out});rt.cpu().gpr[29]=core+0x90;const auto guard_ram=ram();const auto guard_calls=render_calls,guard_locks=locks.locks;
    bool trapped=false;try{rt.run(0x08a212e0,10000);}catch(const std::runtime_error &e){trapped=std::string(e.what())=="Direct AOT write to opaque SAS core";}
    check(trapped && ram()==guard_ram && render_calls==guard_calls && locks.locks==guard_locks && !pending(),"actual outer prologue must trap before opaque-core write or service call");
    mem.store32(state,0xffffffff);const auto old_calls=render_calls,old_locks=locks.locks;
    setup({out});rt.run(0x08a212e0,10000);
    check(rt.stop_reason()=="Outer caller returned" && rt.cpu().gpr[2]==0xffffffff && render_calls==old_calls && locks.locks==old_locks,"invalid manager guard must not invent render or lock success");
    if(idle)check(idle_driver.requests==2 && idle_driver.completions==2 && threads.idle_resumes==2 && !threads.delays && !threads.expired_delays,
        "sound completion must count its own events, not fabricate DelayThread calls");
    std::cout<<"Guarded outer FFIV render/mix callers passed actual helper skip, registered lock held across real staged render, AOT unlock/query/height-copy and restored return frames\n";
    if(idle)std::cout<<(timing222?"Estimated mode: explicit 222/222/111 clock profile, unity VAG reference estimate 174us, pending clock guard and actual event/resume path passed; no local hardware timing claim\n":
        "Idle mode: modeled PSP create/start thread, actual waiting/running transitions, virtual event expiry and checked continuation passed. Latency is an explicit 400us test policy, not PSP timing\n");
    std::cout<<"Manager/two inactive rows remain fixtures. Multi-thread/events, active controls, contention, calibrated PSP timing and Windows audio remain unsupported; normal boot unchanged\n";
}catch(const std::exception &e){std::cerr<<"SAS OUTER RENDER FAILURE: "<<e.what()<<'\n';return 1;}}
