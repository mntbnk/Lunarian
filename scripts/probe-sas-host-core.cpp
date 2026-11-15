#include "sas-core-services.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
using S=ff4::SasCoreServices;using E=ff4::SasEnvelope;using C=E::Curve;
static constexpr unsigned core=0x08b08980,flag=0x08af93f0,stack=0x09fff000,ret=0x09ffe000,out=0x08840000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
struct Saved {unsigned offset,reg;};
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("usage: probe-sas-host-core elf");
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);psprecomp::Runtime rt;
    const auto reloc=elf.load_and_relocate(rt.memory());check(!reloc.invalid && !reloc.unsupported,"ELF relocation failure");
    psprecomp::register_generated_functions(rt);S service;service.enable_guarded_probe_core();service.bind(rt);
    rt.register_function(ret,[](auto &rt,auto &){rt.stop("Host-core probe returned");},"probe_return");
    auto &mem=rt.memory();std::array<std::uint8_t,3616> poison;poison.fill(0xa5);mem.copy_in(core,poison);mem.store32(flag,0);
    auto ram=[&]{const auto bytes=mem.bytes();return std::vector<std::uint8_t>(bytes.begin(),bytes.end());};
    auto setup=[&](std::vector<unsigned> args){
        auto &cpu=rt.cpu();for(unsigned i=1;i<32;++i){cpu.gpr[i]=0x12340000+i;cpu.set_fpr_bits(i,0x7fc00000+i);}
        for(unsigned i=0;i<args.size();++i)cpu.gpr[4+i]=args[i];
        cpu.gpr[29]=stack;cpu.gpr[31]=ret;
    };
    auto call=[&](unsigned entry,std::vector<unsigned> args,unsigned result,std::vector<Saved> saved,unsigned frame=16,bool flag_write=false,bool heights=false){
        setup(args);const auto initial=rt.cpu();auto expected=ram();
        for(const auto &slot:saved)for(unsigned b=0;b<4;++b)expected[stack-frame+slot.offset+b-psprecomp::GuestMemory::kPhysicalBase]=(initial.gpr[slot.reg]>>(b*8))&255;
        if(flag_write)expected[flag-psprecomp::GuestMemory::kPhysicalBase]=1;
        if(heights)for(unsigned i=0;i<128;++i)expected[out-psprecomp::GuestMemory::kPhysicalBase+i]=0;
        rt.run(entry,5000);
        check(rt.stop_reason()=="Host-core probe returned" && rt.cpu().gpr[2]==result,"actual recompiled call/result mismatch");
        check(rt.cpu().gpr[29]==stack && rt.cpu().gpr[31]==ret,"actual wrapper return frame mismatch");
        check(ram()==expected,"host core call changed RAM beyond exact wrapper/API writes");
        for(const auto &slot:saved)check(rt.cpu().gpr[slot.reg]==initial.gpr[slot.reg],"actual wrapper failed to restore saved register");
    };
    call(0x08a27818,{512},0,{{0,16},{4,17},{8,18},{12,19},{16,31}},32,true);
    check(service.state->cores.size()==1 && !service.state->layout,"host initialization must not install a layout fixture");
    auto host=[&]() -> S::Core & {return service.state->cores.at(core);};
    check(host().settings==ff4::SasCoreSettings{512,32,0,44100},"host settings do not match real game call");
    const auto histogram=rt.hle_histogram();
    check(histogram.size()==1 && histogram[0].second==1,"ordinary init must call only SAS init, without forcing post-init setters");
    const E::Parameters defaults{{C::increase,0},{C::decrease,0},{C::increase,0},{C::decrease,0},0x100};
    for(unsigned voice=0;voice<32;++voice){
        check(host().controls[voice].pitch==4096 && host().controls[voice].volumes==ff4::SasPcmMixer::Volumes{4096,4096,4096,4096} &&
            host().controls[voice].envelope==defaults && !host().mixer.status(voice).configured && !host().mixer.status(voice).playing,"API-visible default controls mismatch");
    }
    const auto &effects=host().effects;
    check(effects.type==-1 && effects.delay==0 && effects.feedback==0 && effects.left==0 && effects.right==0 && effects.dry && !effects.wet,"reference effect defaults mismatch");
    call(0x08a27818,{512},0x80420101,{{0,16},{4,17},{8,18},{12,19},{16,31}},32);
    call(0x08a27b7c,{},0xffffffff,{{0,31}});call(0x08a27990,{},0,{{0,31}});
    mem.store32(out-4,0x12345678);mem.store32(out+128,0x87654321);std::array<std::uint8_t,128> prior;prior.fill(0xcc);mem.copy_in(out,prior);
    call(0x08a27bb8,{out},0,{{0,31}},16,false,true);
    call(0x08a279cc,{5,2048,0xfffff800,0,0},0,{{0,31}});
    check(host().controls[5].volumes==ff4::SasPcmMixer::Volumes{2048,-2048,0,0},"six-register volume control not stored");
    call(0x08a27b28,{5,0x5fc0,15},0,{{0,31}});
    check(host().controls[5].envelope==E::decode_simple(0x5fc0,15),"real packed control not stored");
    call(0x08a27a30,{5,4096},0,{{0,31}});
    auto unchanged=service.state->cores;
    call(0x08a279cc,{5,100,200,300,0x80000000},0x80420018,{{0,31}});
    check(service.state->cores==unchanged,"late invalid volume must not partially mutate any host state");
    call(0x08a27b28,{5,0,0x2000},0x80420013,{{0,31}});
    check(service.state->cores==unchanged,"reserved packed control must preserve all host state");
    call(0x08a279cc,{0xffffffff,100,200,0,0},0x80420010,{{0,31}});
    call(0x08a2f348,{core+0x2000,5,100,200,0,0},0x80420100,{},0);
    call(0x08a2f3a0,{core,5,0},0x80420012,{},0);
    call(0x08a2f388,{core,5,9,2,0,0,2},0x80420013,{},0);
    check(service.state->cores==unchanged,"invalid voice/core/pitch/late mode must preserve all host state");
    call(0x08a2f318,{core,5,9,123,0xffffffff,0xffffffff,0xffffffff},0x80420019,{},0);
    check(service.state->cores==unchanged,"late invalid selected release rate partially mutated controls");
    call(0x08a2f318,{core,5,8,0xffffffff,0xffffffff,0xffffffff,7},0,{},0);
    check(host().controls[5].envelope.release.rate==7,"masked ABI control did not ignore unselected arguments");
    call(0x08a2f388,{core,5,8,0xffffffff,0xffffffff,0xffffffff,0x80000005},0,{},0);
    check(host().controls[5].envelope.release.curve==C::direct,"masked mode sign-bit handling mismatch");
    call(0x08a2f358,{core,5,0x10000000},0,{},0);
    check(host().controls[5].envelope.sustain_level==0x10000000,"sustain control did not persist");
    call(0x08a2f3b0,{core},512,{},0);call(0x08a2f3d0,{core},0,{},0);
    // Explicit synthetic source fixture: source/key-on PSP bindings remain
    // missing. Exercise real live control synchronization with the tested DSP.
    constexpr unsigned source=0x08850000;mem.store16(source,16384);
    host().mixer.configure(mem,5,source,1,0);host().mixer.envelope(5,host().controls[5].envelope);
    call(0x08a2f388,{core,5,15,0,1,1,1},0,{},0);
    call(0x08a2f318,{core,5,15,E::maximum,0,0,E::maximum/4},0,{},0);
    call(0x08a2f358,{core,5,0},0,{},0);
    call(0x08a279cc,{5,4096,4096,0,0},0,{{0,31}});host().mixer.start(5);
    host().mixer.render_enveloped(mem,{out+1024,64});check(mem.load16(out+1024+33*4)==16384,"synthetic source must really render");
    auto expected_mixer=host().mixer;expected_mixer.volume(5,{2048,2048,0,0});
    call(0x08a279cc,{5,2048,2048,0,0},0,{{0,31}});
    check(host().mixer==expected_mixer,"real volume ABI must preserve full live decoder/envelope state");
    host().mixer.render_enveloped(mem,{out+1024,64});check(mem.load16(out+1024)==8192,"stored live volume must change actual PCM");
    expected_mixer=host().mixer;expected_mixer.envelope_rates(5,8,{0xffffffff,0xffffffff,0xffffffff,E::maximum/2});
    call(0x08a2f318,{core,5,8,0xffffffff,0xffffffff,0xffffffff,E::maximum/2},0,{},0);
    check(host().mixer==expected_mixer,"masked ABI update must preserve current source/envelope time");
    host().mixer.release(5);host().mixer.render_enveloped(mem,{out+1024,64});
    check(mem.load16(out+1024)==8192 && mem.load16(out+1028)==4096 && !mem.load16(out+1032) && host().mixer.status(5).ended,"live ABI release rate must affect actual fade/completion");
    auto refusal=[&](unsigned entry,std::vector<unsigned> args,const std::string &reason,std::vector<Saved> saved={},unsigned frame=0){
        setup(args);auto expected=ram();const auto states=service.state->cores;
        for(const auto &slot:saved)for(unsigned b=0;b<4;++b)expected[stack-frame+slot.offset+b-psprecomp::GuestMemory::kPhysicalBase]=(rt.cpu().gpr[slot.reg]>>(b*8))&255;
        const auto before=rt.cpu();rt.run(entry,5000);
        check(rt.stop_reason()==reason && ram()==expected && service.state->cores==states,"unsupported service must preserve host state and unrelated RAM");
        if(saved.empty())check(rt.cpu().gpr==before.gpr,"direct unsupported import must preserve CPU registers");
    };
    refusal(0x08a2f3a0,{core,5,2048},"SAS pitch resampling unavailable");
    refusal(0x08a2f358,{core,5,0xffffffff},"SAS sustain domain unavailable");
    refusal(0x08a2f340,{core+0x2000,512,32,0,44100},"SAS guarded core address unavailable");
    host().mixer.configure(mem,6,source,1,0);host().mixer.start(6);
    const auto before_noop=service.state->cores;
    call(0x08a2f318,{core,6,0xfffffff0,0xffffffff,0xffffffff,0xffffffff,0xffffffff},0,{},0);
    call(0x08a2f388,{core,6,0,0xffffffff,0xffffffff,0xffffffff,0xffffffff},0,{},0);
    check(service.state->cores==before_noop,"zero effective mask must not attach an envelope or change backend ownership");
    refusal(0x08a2f318,{core,6,8,0xffffffff,0xffffffff,0xffffffff,7},"SAS live control backend unavailable");
    refusal(0x08a27918,{5},"Missing HLE import sceSasCore::0x76F01ACA",{{0,31}},16);
    refusal(0x08a27d1c,{0xffffffff},"Missing HLE import sceSasCore::0x33D4AB37",{{0,16},{4,31}},16);
    // Reinitialization uses the real import and resets host controls while
    // leaving opaque guest bytes untouched. It does not claim firmware mirroring.
    call(0x08a2f340,{core|0x40000000,512,1,0,44100},0,{},0);
    check(host().controls[5]==S::VoiceControl{} && !host().mixer.status(5).playing,"alias reinitialization did not reset host defaults");
    check(!service.state->layout && service.state->guarded_probe_core,"unexpected firmware layout/provider installed");
    std::cout<<"Guarded host core passed actual FFIV init success/flag return, 32 voice defaults, real queries and stored volume/packed/masked controls without modifying opaque bytes\n";
    std::cout<<"Host-core cases use no layout/query fixtures. A synthetic source tests live DSP control sync; PSP playback/effects/pitch gaps still stop\n";
    std::cout<<"Probe-only compile opt-in; preceding wrapper-fixture suite is separate. Normal game/module gate unchanged\n";
}catch(const std::exception &e){std::cerr<<"GUARDED HOST CORE FAILURE: "<<e.what()<<'\n';return 1;}}
