#include "sas-render-job.hpp"
#include <iostream>
using S=ff4::SasCoreServices;using J=ff4::SasRenderJob;using E=ff4::SasEnvelope;using M=ff4::SasPcmMixer;
static constexpr unsigned core=0x08b08980,source=0x08850000,out=0x08840000,lock=0x08860000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
template<class F>static void rejects(F action,const char *why){bool threw=false;try{action();}catch(const std::runtime_error &){threw=true;}check(threw,why);}
static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
    return a.gpr==b.gpr && a.pc==b.pc && a.hi==b.hi && a.lo==b.lo && a.fcr31==b.fcr31 && a.vfpu_ctrl==b.vfpu_ctrl &&
        std::bit_cast<std::array<unsigned,32>>(a.fpr)==std::bit_cast<std::array<unsigned,32>>(b.fpr) &&
        std::bit_cast<std::array<unsigned,128>>(a.vfpu)==std::bit_cast<std::array<unsigned,128>>(b.vfpu);
}
int main(){try{
    psprecomp::Runtime rt;S service;service.enable_guarded_probe_core();service.bind(rt);auto &mem=rt.memory();
    auto invoke=[&](unsigned nid,std::vector<unsigned> args){
        for(unsigned i=0;i<args.size();++i)rt.cpu().gpr[4+i]=args[i];
        rt.invoke_import("sceSasCore",nid,rt.cpu());
    };
    invoke(0x42778a9f,{core,64,32,0,44100});check(!rt.stopped() && rt.cpu().gpr[2]==0,"actual host init failed");
    std::array<std::uint8_t,32> vag;vag.fill(0x44);vag[0]=vag[16]=0;vag[1]=6;vag[17]=3;mem.copy_in(source,vag);
    invoke(0x440ca7d8,{core,0,4096,4096,0,0});
    invoke(0x019b25eb,{core,0,15,E::maximum,0,0,E::maximum/2});invoke(0x5f9529f6,{core,0,E::maximum});
    invoke(0x99944089,{core,0,source,32,1});invoke(0x76f01aca,{core,0});
    check(!rt.stopped() && rt.cpu().gpr[2]==0,"actual source/key setup failed");
    // Explicit caller/lock/deadline fixtures. No PSP wait or mutex creation is
    // fabricated: completion must preserve these bytes, not pretend ownership.
    mem.store32(lock,1);mem.store32(lock+4,0x123);mem.store32(out-4,0x12345678);mem.store32(out+256,0x87654321);
    for(unsigned i=0;i<32;++i)rt.cpu().set_fpr_bits(i,0x7fc00000+i);
    for(unsigned i=0;i<128;++i)rt.cpu().vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
    rt.cpu().hi=0xabcdef01;rt.cpu().lo=0x23456789;rt.cpu().gpr[2]=0xdeadbeef;rt.cpu().pc=0x08810000;
    auto ram=[&]{return mem.bytes();};auto &states=service.state->cores;
    const auto cpu=rt.cpu();
    const auto before=states;const auto memory=ram();const J::Caller caller{0x123,7};J job,other;
    job.prepare(rt,service,core,caller,{out,64},100,500);check(job.pending() && service.state->render_pending,"job must acquire exclusive lease");
    check(states==before && ram()==memory && same_cpu(rt.cpu(),cpu),"preparation must not publish output, voice time or result");
    const auto serial=service.state->render_serial;
    auto refusal=[&](J::Caller who,unsigned now){const auto saved=states;const auto bytes=ram();const auto context=rt.cpu();
        rejects([&]{job.complete(who,now);},"invalid completion must refuse");
        check(job.pending() && service.state->render_pending && service.state->render_serial==serial && states==saved && ram()==bytes && same_cpu(rt.cpu(),context),"refusal must preserve job/core/CPU/RAM");};
    refusal(caller,499);refusal({0x124,7},500);refusal({0x123,8},500);refusal({0x123,7,false,false},500);
    rejects([&]{other.prepare(rt,service,core,caller,{out,64},100,500);},"second job must refuse");
    for(unsigned nid:{0x42778a9fu,0x68a46b95u,0x440ca7d8u,0x99944089u}){
        const auto saved_cpu=rt.cpu();rt.invoke_import("sceSasCore",nid,rt.cpu());
        check(rt.stop_reason()=="SAS render completion pending" && same_cpu(rt.cpu(),saved_cpu) && states==before && ram()==memory,"pending lease must block init/query/control/source without mutation");
    }
    rt.cpu().gpr[8]^=1;refusal(caller,500);rt.cpu()=cpu;
    rt.cpu().set_fpr_bits(3,0x7fc09999);refusal(caller,500);rt.cpu()=cpu;
    for(unsigned address:{source,out,lock}){const auto byte=mem.load8(address);mem.store8(address,byte^1);refusal(caller,500);mem.store8(address,byte);}
    states.at(core).mixer.pause(0,true);refusal(caller,500);states=before;
    ++service.state->render_serial;
    rejects([&]{job.complete(caller,500);},"stale lease serial must refuse");service.state->render_serial=serial;
    job.complete(caller,500);auto expected_cpu=cpu;expected_cpu.set_gpr(2,0);
    check(!job.pending() && !service.state->render_pending && same_cpu(rt.cpu(),expected_cpu),"completion publishes only v0 in saved context");
    check(states.at(core).mixer.status(0).cursor==31 && !mem.load16(out+32*4) && mem.load16(out+33*4)==16384,"completion must commit real decoded PCM and source time");
    auto expected=memory;for(unsigned i=0;i<256;++i)expected[out-psprecomp::GuestMemory::kPhysicalBase+i]=mem.load8(out+i);
    check(ram()==expected && mem.load32(lock)==1 && mem.load32(lock+4)==caller.thread,"completion must preserve held-lock fixture and unrelated RAM");
    rejects([&]{job.complete(caller,500);},"completion cannot repeat");
    const auto completed=states;const auto completed_ram=ram();const auto completed_cpu=rt.cpu();
    job.prepare(rt,service,core,caller,{out,64},500,900);job.cancel();
    check(!job.pending() && !service.state->render_pending && states==completed && ram()==completed_ram && same_cpu(rt.cpu(),completed_cpu),"cancel must publish no output/state/result");
    // Preparation failures must not take a lease or advance its serial.
    auto prepare_refusal=[&](M::Output output,J::Caller who=J::Caller{0x123,7}){const auto generation=service.state->render_serial;
        rejects([&]{job.prepare(rt,service,core,who,output,500,900);},"unsupported preparation must refuse");
        check(!job.pending() && !service.state->render_pending && service.state->render_serial==generation && states==completed && ram()==completed_ram && same_cpu(rt.cpu(),completed_cpu),"prepare refusal must preserve all state");};
    prepare_refusal({core,64});prepare_refusal({core|0x40000000,64});prepare_refusal({source,64});prepare_refusal({out,128});prepare_refusal({0x09fffff0,64});
    prepare_refusal({out,64},{0x123,7,true,true});prepare_refusal({out,64},{0x123,7,false,false});prepare_refusal({out,64},{0,7});
    rejects([&]{job.prepare(rt,service,core,caller,{out,64},900,900);},"nonfuture deadline must refuse");
    {psprecomp::Runtime unrelated;rejects([&]{job.prepare(unrelated,service,core,caller,{out,64},500,900);},"services from another runtime must refuse");}
    const auto old_serial=service.state->render_serial;service.state->render_serial=UINT64_MAX;
    rejects([&]{job.prepare(rt,service,core,caller,{out,64},500,900);},"lease serial overflow must refuse");service.state->render_serial=old_serial;
    states.at(core).effects.type=0;const auto effect_state=states;
    rejects([&]{job.prepare(rt,service,core,caller,{out,64},500,900);},"unsupported effects must refuse preparation");
    check(states==effect_state && !service.state->render_pending && ram()==completed_ram,"effect refusal changes nothing");states=completed;
    states.at(core).mixer.configure(mem,31,source,1,0);states.at(core).mixer.start(31);const auto manual=states;
    rejects([&]{job.prepare(rt,service,core,caller,{out,64},500,900);},"unowned active source must refuse preparation");
    check(states==manual && !service.state->render_pending && ram()==completed_ram,"ownership refusal changes nothing");states=completed;
    // Corrupt encoded content and effects are separate backend gaps, not EOF.
    const auto old=mem.load8(source);mem.store8(source,0x50);
    rejects([&]{job.prepare(rt,service,core,caller,{out,64},500,900);},"unsupported predictor must refuse preparation");mem.store8(source,old);
    check(states==completed && ram()==completed_ram && !service.state->render_pending,"decode preparation rollback");
    {J scoped;scoped.prepare(rt,service,core,caller,{out,64},500,900);}
    check(!service.state->render_pending && states==completed && ram()==completed_ram,"destroying an uncompleted job cancels its lease");
    mem.store16(out,1000);mem.store16(out+2,2000);const auto before_mix=ram();
    job.prepare(rt,service,core,caller,{out,64,M::Layout::stereo_dry,true,2048,1024},500,900);
    check(ram()==before_mix && states==completed,"input-mix preparation must not overwrite existing samples");
    job.complete(caller,900);
    check(mem.load16(out)==16884 && mem.load16(out+2)==16884,"completion must mix existing input samples at requested gains");
    {
        // Default voice volumes (including nonzero wet sends) must render cleanly
        // in stereo-dry mode when effects.wet is false, and re-setting the same
        // VAG (source, bytes, loop) must reset decoder cursor instead of no-oping.
        psprecomp::Runtime dry_rt;ff4::SasCoreServices dry_svc;dry_svc.enable_guarded_probe_core();dry_svc.bind(dry_rt);
        auto &dm=dry_rt.memory();dm.store8(source,0);dm.store8(source+1,3);for(unsigned i=2;i<16;++i)dm.store8(source+i,0x44);
        auto invoke=[&](unsigned nid,std::array<unsigned,5> args){
            for(unsigned i=0;i<5;++i)dry_rt.cpu().set_gpr(4+i,args[i]);
            dry_rt.invoke_import("sceSasCore",nid,dry_rt.cpu());
            check(!dry_rt.stopped() && dry_rt.cpu().gpr[2]==0,"M5 dry SAS call");
        };
        invoke(0x42778a9f,{core,64,32,0,44100});
        invoke(0x99944089,{core,0,source,16,1}); // default volumes {0x1000,0x1000,0x1000,0x1000}
        invoke(0x019b25eb,{core,0,15,E::maximum,0});
        invoke(0x5f9529f6,{core,0,E::maximum,0,0});
        invoke(0x76f01aca,{core,0,0,0,0});
        J dry_job;dry_job.prepare(dry_rt,dry_svc,core,caller,{out,64},0,400);dry_job.complete(caller,400);
        check(dry_svc.state->cores.at(core).mixer.status(0).cursor==31,"default voice volumes render in stereo-dry when wet is disabled");
        invoke(0x99944089,{core,0,source,16,1});
        check(dry_svc.state->cores.at(core).mixer.status(0).cursor==0,"sceSasSetVoice with same (source,bytes,loop) resets voice decoder");
    }
    std::cout<<"Exclusive SAS render-job tests passed: real staged VAG PCM, deadline/owner/context guards, pending service refusals, exact output/voice/CPU commit, rollback/cancel\n";
    std::cout<<"Caller, held-lock bytes and deadline are explicit fixtures. No PSP scheduler/render import, automatic resume, Windows audio or normal-boot advance\n";
}catch(const std::exception &e){std::cerr<<"SAS RENDER JOB FAILURE: "<<e.what()<<'\n';return 1;}}
