#include "sas-core-services.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
using S=ff4::SasCoreServices;using E=ff4::SasEnvelope;
static constexpr unsigned core=0x08b08980,flag=0x08af93f0,stack=0x09fff000,ret=0x09ffe000,source=0x08850000,out=0x08840000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("usage: probe-sas-playback elf");
    psprecomp::Runtime rt;S service;service.enable_guarded_probe_core();service.bind(rt);
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);const auto relocation=elf.load_and_relocate(rt.memory());
    check(!relocation.invalid && !relocation.unsupported,"ELF relocation failed");psprecomp::register_generated_functions(rt);
    rt.register_function(ret,[](auto &rt,auto &){rt.stop("Playback probe returned");},"probe_return");
    rt.cpu().hi=0xabcdef01;rt.cpu().lo=0x23456789;rt.cpu().fcr31=0x12345678;
    for(unsigned i=0;i<32;++i)rt.cpu().set_fpr_bits(i,0x7fc00000+i);
    for(unsigned i=0;i<128;++i)rt.cpu().vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
    for(unsigned i=0;i<16;++i)rt.cpu().vfpu_ctrl[i]=0x45670000+i;
    auto &mem=rt.memory();std::array<std::uint8_t,3616> poison;poison.fill(0xa5);mem.copy_in(core,poison);mem.store32(flag,0);
    auto ram=[&]{const auto bytes=mem.bytes();return std::vector<std::uint8_t>(bytes.begin(),bytes.end());};
    auto host=[&]() -> S::Core & {return service.state->cores.at(core);};
    // Setup uses only synthetic encoded data. Every source/key/pause operation
    // below goes through actual generated game wrappers or import stubs.
    std::array<std::uint8_t,32> vag;vag.fill(0x44);vag[0]=vag[16]=0;vag[1]=6;vag[17]=3;mem.copy_in(source,vag);
    auto call=[&](unsigned entry,std::vector<unsigned> args,unsigned result,bool wrapper=false,bool no_change=false){
        auto &cpu=rt.cpu();for(unsigned i=1;i<32;++i)cpu.gpr[i]=0x12340000+i;
        for(unsigned i=0;i<args.size();++i)cpu.gpr[4+i]=args[i];
        cpu.gpr[29]=stack;cpu.gpr[31]=ret;
        const auto before=cpu;const auto states=service.state->cores;auto expected=ram();
        if(wrapper)for(unsigned b=0;b<4;++b)expected[stack-16+b-psprecomp::GuestMemory::kPhysicalBase]=(ret>>(b*8))&255;
        rt.run(entry,5000);check(rt.stop_reason()=="Playback probe returned" && cpu.gpr[2]==result,"playback call/result mismatch");
        check(cpu.gpr[29]==stack && cpu.gpr[31]==ret && ram()==expected,"playback call changed unexpected stack/core/source RAM");
        auto ancillary=cpu;ancillary.gpr=before.gpr;ancillary.pc=before.pc;
        check(ancillary.hi==before.hi && ancillary.lo==before.lo && ancillary.fcr31==before.fcr31 && ancillary.vfpu_ctrl==before.vfpu_ctrl &&
            std::bit_cast<std::array<unsigned,32>>(ancillary.fpr)==std::bit_cast<std::array<unsigned,32>>(before.fpr) &&
            std::bit_cast<std::array<unsigned,128>>(ancillary.vfpu)==std::bit_cast<std::array<unsigned,128>>(before.vfpu),"playback changed ancillary CPU state");
        if(no_change)check(service.state->cores==states,"invalid/no-op playback call changed host state");
        if(!wrapper){auto expected_cpu=before;expected_cpu.set_gpr(2,result);check(cpu.gpr==expected_cpu.gpr,"direct import changed registers beyond v0");}
    };
    // Use the direct real init import: the prior probe checks FFIV's init wrapper.
    call(0x08a2f340,{core,64,32,0,44100},0);mem.store32(flag,1);
    call(0x08a279cc,{31,4096,4096,0,0},0,true);
    call(0x08a2f318,{core,31,15,E::maximum,0,0,E::maximum/2},0);
    call(0x08a2f358,{core,31,E::maximum},0);
    call(0x08a2f378,{core,0x80000000,2},0); // Every nonzero pause value means true.
    call(0x08a27a80,{31,source,32,1},0,true);
    check(host().vag_sources[31] && host().mixer.status(31).configured && !host().mixer.status(31).playing && host().mixer.status(31).paused,"source setup lost pause or auto-started VAG");
    check(host().mixer.envelope_status(31).configured,"source setup did not apply stored envelope");
    call(0x08a27a80,{31,source,32,1},0,true,true); // Inactive, paused, identical.
    call(0x08a27990,{},0x80000000,true,true);
    call(0x08a27918,{31},0x80420016,true,true);
    call(0x08a2f378,{core,0x80000000,0},0);
    call(0x08a27954,{31},0x80420016,true,true);
    call(0x08a27918,{31},0,true);
    const auto freshly_started=host().mixer;
    call(0x08a27a80,{31,source,32,1},0,true,true); // Pending start delay.
    call(0x08a27918,{31},0x80420016,true,true);
    call(0x08a27b7c,{},0x7fffffff,true,true);
    // Render is explicitly a backend call: PSP render/timing/output remains unbound.
    host().mixer.render_enveloped(mem,{out,64});
    check(!mem.load16(out+32*4) && mem.load16(out+33*4)==16384 && mem.load16(out+63*4)==16384,"real source/key ABI failed to produce expected VAG PCM");
    call(0x08a27a80,{31,source,32,1},0,true,true); // Buffered source/loop history.
    call(0x08a2f378,{core,0x80000000,0xffffffff},0);
    const auto paused=host().mixer;host().mixer.render_enveloped(mem,{out,64});
    call(0x08a27a80,{31,source,32,1},0,true,true); // Paused during playback.
    check(host().mixer==paused,"pause advanced source, decoder or envelope");
    for(unsigned i=0;i<256;++i)check(!mem.load8(out+i),"paused render must be silent");
    call(0x08a27954,{31},0x80420016,true,true);
    call(0x08a2f378,{core,0x80000000,0},0);
    call(0x08a27954,{31},0,true);call(0x08a27954,{31},0x80420016,true,true);
    call(0x08a27a80,{31,source,32,1},0,true,true); // Release must remain release.
    auto refusal=[&](unsigned entry,std::vector<unsigned> args,const std::string &reason,bool wrapper=false){
        for(unsigned i=0;i<args.size();++i)rt.cpu().gpr[4+i]=args[i];
        rt.cpu().gpr[29]=stack;rt.cpu().gpr[31]=ret;
        const auto before=rt.cpu();const auto states=service.state->cores;auto expected=ram();
        if(wrapper)for(unsigned b=0;b<4;++b)expected[stack-16+b-psprecomp::GuestMemory::kPhysicalBase]=(ret>>(b*8))&255;
        rt.run(entry,5000);check(rt.stop_reason()==reason && ram()==expected && service.state->cores==states,"unsupported playback mutated RAM/host state or wrong reason");
        if(!wrapper)check(rt.cpu().gpr==before.gpr,"unsupported direct import changed registers");
    };
    call(0x08a2f378,{core,0x80000000,1},0);
    call(0x08a27918,{31},0x80420016,true,true); // Paused release must not restart.
    call(0x08a2f378,{core,0x80000000,0},0);
    call(0x08a27918,{31},0,true);
    check(host().mixer==freshly_started,"actual wrapper retrigger must reset complete decoder/envelope/start state");
    call(0x08a27918,{31},0x80420016,true,true);
    host().mixer.render_enveloped(mem,{out,64});
    check(!mem.load16(out+32*4) && mem.load16(out+33*4)==16384,"retrigger must really repeat startup and source PCM");
    call(0x08a2f318,{core,31,8,0xffffffff,0xffffffff,0xffffffff,E::maximum/4096},0);
    call(0x08a27954,{31},0,true);host().mixer.render_enveloped(mem,{out,64});
    check(host().mixer.envelope_status(31).phase==E::Phase::release && host().mixer.envelope_status(31).raw_height>0 &&
        host().mixer.envelope_status(31).raw_height<E::maximum,"wrapper test must be partway through release");
    call(0x08a27918,{31},0,true);
    call(0x08a2f318,{core,31,8,0xffffffff,0xffffffff,0xffffffff,E::maximum/2},0);
    check(host().mixer==freshly_started,"mid-fade wrapper restart failed to reset hidden state");
    host().mixer.render_enveloped(mem,{out,64});check(mem.load16(out+33*4)==16384,"mid-fade restart did not repeat real PCM");
    call(0x08a27954,{31},0,true);
    call(0x08a27a80,{31,source,32,1},0,true,true);
    const auto releasing_envelope=host().mixer.envelope_status(31);
    call(0x08a27a80,{31,source,16,1},0,true);
    call(0x08a27a80,{31,source,32,0},0,true);
    call(0x08a27a80,{31,source|0x40000000,32,1},0,true);
    check(host().mixer.envelope_status(31)==releasing_envelope && !host().mixer.status(31).keyed && host().mixer.status(31).playing,
        "changed active source must preserve release/key state");
    host().mixer.render_enveloped(mem,{out,64});
    check(mem.load16(out)==16384 && mem.load16(out+4)==8192 && !mem.load16(out+8) && !host().mixer.status(31).playing,"actual key-off did not produce real release fade");
    call(0x08a27b7c,{},0xffffffff,true,true);call(0x08a27918,{31},0,true);
    host().mixer.render_enveloped(mem,{out,64});check(mem.load16(out+33*4)==16384,"restart failed to reset decoder/envelope");
    call(0x08a2f378,{core,0,1},0,false,true);
    call(0x08a2f380,{core,32,source,32,0},0x80420010,false,true);
    call(0x08a2f370,{core,0xffffffff},0x80420010,false,true);
    call(0x08a2f390,{core,32},0x80420010,false,true);
    call(0x08a2f378,{core+1,1,1},0x80420005,false,true);
    call(0x08a2f378,{core+0x2000,1,1},0x80420100,false,true);
    call(0x08a27a80,{2,source,0,0},0x80420014,true,true);
    call(0x08a27a80,{2,source,17,0},0x80420014,true,true);
    call(0x08a27a80,{2,source,32,2},0x80420015,true,true);
    refusal(0x08a2f380,{core,2,source+1,32,0},"SAS VAG source domain unavailable");
    refusal(0x08a2f380,{core,2,0x09fffff0,32,0},"SAS VAG source domain unavailable");
    refusal(0x08a2f380,{core,2,source,0xfffffff0,0},"SAS VAG source domain unavailable");
    refusal(0x08a2f380,{core,2,core|0x40000000,32,0},"SAS source overlaps core storage");
    refusal(0x08a2f380,{core,2,core-16,32,0},"SAS source overlaps core storage");
    refusal(0x08a27918,{2},"SAS playback source unavailable",true);
    refusal(0x08a2775c,{out},"Missing HLE import sceSasCore::0xA3589D81",true);
    // Inactive replacement preserves controls and pause; nonlooping EOF permits restart.
    call(0x08a2f378,{core,4,1},0);call(0x08a27a80,{2,source,16,0},0,true);
    check(host().mixer.status(2).paused,"inactive source setup lost pause");
    call(0x08a2f378,{core,4,0},0);call(0x08a27918,{2},0,true);
    host().mixer.render_enveloped(mem,{out,64,ff4::SasPcmMixer::Layout::raw_four_planes});
    check(!host().mixer.status(2).playing && host().mixer.status(2).ended,"nonlooping source did not end");
    call(0x08a27a80,{2,source,16,0},0,true,true); // Preserve real EOF/cursor.
    const auto controls=host().controls[2];
    call(0x08a27a80,{2,source|0x40000000,16,0},0,true);
    check(host().controls[2]==controls,"inactive replacement lost stored controls");
    call(0x08a27918,{2},0,true);
    // Predictor-dependent continuity through the actual source wrapper. This
    // must preserve partially buffered history, not merely the public cursor.
    auto history_vag=vag;history_vag.fill(0x01);history_vag[0]=history_vag[16]=0x10;
    history_vag[1]=6;history_vag[17]=3;mem.copy_in(source+256,history_vag);
    call(0x08a279cc,{4,2048,0xfffffc00,0,0},0,true);
    call(0x08a2f318,{core,4,15,E::maximum,0,0,E::maximum/2},0);
    call(0x08a2f358,{core,4,E::maximum},0);
    call(0x08a27a80,{4,source+256,32,1},0,true);call(0x08a27918,{4},0,true);
    host().mixer.render_enveloped(mem,{out,64,ff4::SasPcmMixer::Layout::raw_four_planes});
    check(host().mixer.status(4).cursor==31,"identity continuity case must have partly buffered predictor data");
    auto uninterrupted=host().mixer;call(0x08a27a80,{4,source+256,32,1},0,true,true);
    host().mixer.render_enveloped(mem,{out,64,ff4::SasPcmMixer::Layout::raw_four_planes});
    uninterrupted.render_enveloped(mem,{out+4096,64,ff4::SasPcmMixer::Layout::raw_four_planes});
    for(unsigned i=0;i<512;++i)check(mem.load8(out+i)==mem.load8(out+4096+i),"identical source setup changed subsequent predictor PCM");
    check(host().mixer==uninterrupted,"identical source setup changed subsequent hidden state");
    auto replacement_vag=vag;replacement_vag.fill(0xff);replacement_vag[0]=replacement_vag[16]=0x10;
    replacement_vag[1]=6;replacement_vag[17]=3;mem.copy_in(source+512,replacement_vag);
    const auto before_replacement=host();const auto old_envelope=host().mixer.envelope_status(4);
    call(0x08a27a80,{4,source+512,32,1},0,true);
    check(host().controls==before_replacement.controls && host().mixer.envelope_status(4)==old_envelope && host().mixer.status(4).keyed &&
        host().mixer.status(4).cursor==0,"actual source wrapper must preserve controls/envelope/key and reset source cursor");
    host().mixer.render_enveloped(mem,{out,64,ff4::SasPcmMixer::Layout::raw_four_planes});
    // Voice 31 contributes +16384 dry L/R. Voice 4's new source contributes
    // -2048/+1024 at its stored channel gains. Other voices are off here.
    check(std::bit_cast<std::int16_t>(mem.load16(out))==14336 && std::bit_cast<std::int16_t>(mem.load16(out+128))==17408,
        "changed source must produce new PCM without startup silence or envelope reset");
    call(0x08a2f378,{core,16,1},0);const auto paused_replacement=host().mixer.envelope_status(4);
    call(0x08a27a80,{4,source+256,32,1},0,true);
    check(host().mixer.status(4).paused && host().mixer.envelope_status(4)==paused_replacement,"actual paused replacement must preserve pause/envelope");
    call(0x08a2f378,{core,16,0},0);
    // An automatic sustain-to-release transition is not an explicit key-off.
    // Arrange it at the last frame of a grain so the distinction is observable.
    call(0x08a279cc,{6,4096,4096,0,0},0,true);
    call(0x08a2f388,{core,6,15,0,1,5,1},0);
    call(0x08a2f318,{core,6,15,(E::maximum+29)/30,E::maximum,0,0},0);
    call(0x08a2f358,{core,6,1},0);
    call(0x08a27a80,{6,source,32,1},0,true);call(0x08a27918,{6},0,true);
    host().mixer.render_enveloped(mem,{out,64,ff4::SasPcmMixer::Layout::raw_four_planes});
    check(host().mixer.status(6).playing && host().mixer.status(6).keyed && host().mixer.envelope_status(6).phase==E::Phase::release,"automatic release must keep key state at a live release boundary");
    call(0x08a27918,{6},0x80420016,true,true);
    call(0x08a27954,{6},0,true);call(0x08a27918,{6},0,true);
    host().mixer.render_enveloped(mem,{out,128,ff4::SasPcmMixer::Layout::raw_four_planes});
    check(!host().mixer.status(6).playing && !host().mixer.status(6).keyed,"automatic completion must clear playing and key state");
    call(0x08a27954,{6},0x80420016,true,true);call(0x08a27918,{6},0,true);
    refusal(0x08a27a80,{6,source+256,32,1},"SAS active VAG replacement backend unavailable",true); // Pending startup.
    // Identical parameters do not confer adapter ownership on a manual fixture.
    host().mixer.configure_vag(mem,5,source+256,32,true);
    host().mixer.envelope(5,host().controls[5].envelope);host().mixer.start(5);
    refusal(0x08a27a80,{5,source+256,32,1},"SAS active source replacement unavailable",true);
    // Registration validates the buffer, not every encoded block. Unsupported
    // content must still fail transactionally at the point of decoding.
    mem.store8(source+128,0x50);mem.store8(source+129,0);
    call(0x08a27a80,{3,source+128,16,0},0,true);call(0x08a27918,{3},0,true);
    const auto before_decode=service.state->cores;const auto before_ram=ram();bool decode_refused=false;
    try{host().mixer.render_enveloped(mem,{out,64,ff4::SasPcmMixer::Layout::raw_four_planes});}
    catch(const std::runtime_error &e){decode_refused=std::string(e.what())=="VAG predictor unsupported";}
    check(decode_refused && service.state->cores==before_decode && ram()==before_ram,"bad encoded content must not become EOF or partially commit a render");
    std::cout<<"Guarded VAG playback passed actual FFIV source/key wrappers, identical-source preservation, release retrigger/full state reset, real release PCM, pause masks/bit31, EOF/restart and transactional errors/refusals\n";
    std::cout<<"Encoded data is synthetic; active VAG changes preserve established envelopes. PSP render/timing, PCM setup and startup source handover remain unsupported; normal boot unchanged\n";
}catch(const std::exception &e){std::cerr<<"SAS PLAYBACK PROBE FAILURE: "<<e.what()<<'\n';return 1;}}
