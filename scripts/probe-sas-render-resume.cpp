#include "sas-render-job.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
using S=ff4::SasCoreServices;using J=ff4::SasRenderJob;using E=ff4::SasEnvelope;
static constexpr unsigned core=0x08b08980,flag=0x08af93f0,stack=0x09fff000,ret=0x09ffe000,out=0x08840000,source=0x08850000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
    return a.gpr==b.gpr && a.pc==b.pc && a.hi==b.hi && a.lo==b.lo && a.fcr31==b.fcr31 && a.vfpu_ctrl==b.vfpu_ctrl &&
        std::bit_cast<std::array<unsigned,32>>(a.fpr)==std::bit_cast<std::array<unsigned,32>>(b.fpr) &&
        std::bit_cast<std::array<unsigned,128>>(a.vfpu)==std::bit_cast<std::array<unsigned,128>>(b.vfpu);
}
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("usage: probe-sas-render-resume elf");
    psprecomp::Runtime rt;auto &mem=rt.memory();S service;service.enable_guarded_probe_core();service.bind(rt);J job;
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);const auto reloc=elf.load_and_relocate(mem);
    check(!reloc.invalid && !reloc.unsupported,"ELF relocation failed");psprecomp::register_generated_functions(rt);
    rt.register_function(ret,[](auto &rt,auto &){rt.stop("Render wrapper returned");},"probe_return");
    std::array<std::uint8_t,3616> poison;poison.fill(0xa5);mem.copy_in(core,poison);mem.store32(flag,0);
    auto ram=[&]{return mem.bytes();};
    auto setup=[&](std::vector<unsigned> args){
        auto &cpu=rt.cpu();for(unsigned i=1;i<32;++i)cpu.gpr[i]=0x12340000+i;
        for(unsigned i=0;i<32;++i)cpu.set_fpr_bits(i,0x7fc00000+i);
        for(unsigned i=0;i<128;++i)cpu.vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
        for(unsigned i=0;i<16;++i)cpu.vfpu_ctrl[i]=0x45670000+i;
        cpu.hi=0xabcdef01;cpu.lo=0x23456789;cpu.fcr31=0x87654321;
        for(unsigned i=0;i<args.size();++i)cpu.gpr[4+i]=args[i];
        cpu.gpr[29]=stack;cpu.gpr[31]=ret;
    };
    auto call=[&](unsigned entry,std::vector<unsigned> args){setup(args);rt.run(entry,5000);
        check(rt.stop_reason()=="Render wrapper returned" && !rt.cpu().gpr[2],"actual setup wrapper/import failed");};
    // Real game init/source/key paths; encoded samples alone are synthetic.
    call(0x08a27818,{64});
    check(mem.load32(flag)==1 && service.state->cores.at(core).settings.grain==64,"real init wrapper must set flag/settings");
    std::array<std::uint8_t,32> vag;vag.fill(0x44);vag[0]=vag[16]=0;vag[1]=6;vag[17]=3;mem.copy_in(source,vag);
    call(0x08a279cc,{0,4096,4096,0,0});call(0x08a2f318,{core,0,15,E::maximum,0,0,E::maximum/2});
    call(0x08a2f358,{core,0,E::maximum});call(0x08a27a80,{0,source,32,1});call(0x08a27918,{0});
    const J::Caller owner{0x123,7};std::uint64_t now=100,deadline=500;unsigned calls=0;
    std::optional<psprecomp::AllegrexContext> boundary;
    for(unsigned nid:{0xa3589d81u,0x50a14dfcu})rt.register_hle("sceSasCore",nid,[&,nid](auto &rt,auto &cpu){
        ++calls;boundary=cpu;
        const auto expected_pc=nid==0xa3589d81?0x08a2f398u:0x08a2f350u;
        const auto expected_return=nid==0xa3589d81?0x08a277a8u:0x08a2780cu;
        if(cpu.pc!=expected_pc || cpu.gpr[31]!=expected_return || cpu.gpr[29]!=stack-16 || mem.load32(stack-16)!=ret || cpu.gpr[4]!=core){
            rt.stop("Unreviewed render wrapper continuation");return;
        }
        if(S::overlaps(cpu.gpr[5],256,cpu.gpr[29],16)){rt.stop("Render output overlaps reviewed wrapper frame");return;}
        ff4::SasPcmMixer::Output output{cpu.gpr[5],64};
        if(nid==0x50a14dfc){output.include_input=true;output.input_left=cpu.gpr[6];output.input_right=cpu.gpr[7];}
        try{job.prepare(rt,service,core,owner,output,now,deadline);}
        catch(const std::runtime_error &e){rt.stop(std::string("Render preparation refused: ")+e.what());return;}
        rt.stop("Diagnostic render pending");
    });
    auto run=[&](bool mix){
        if(mix){mem.store16(out,1000);mem.store16(out+2,2000);}
        setup(mix?std::vector<unsigned>{out,2048,1024}:std::vector<unsigned>{out});
        const auto initial=rt.cpu();const auto before=service.state->cores;auto expected=ram();
        for(unsigned b=0;b<4;++b)expected[stack-16+b-psprecomp::GuestMemory::kPhysicalBase]=(ret>>(8*b))&255;
        const auto count=calls;rt.run(mix?0x08a277b4:0x08a2775c,5000);
        check(rt.stop_reason()=="Diagnostic render pending" && calls==count+1 && job.pending() && boundary && same_cpu(rt.cpu(),*boundary),"real wrapper must stop at import without publishing result");
        check(ram()==expected && service.state->cores==before,"pending wrapper must publish only its exact saved RA stack write");
        bool early=false;try{job.complete(owner,deadline-1);}catch(const std::runtime_error &){early=true;}
        check(early && same_cpu(rt.cpu(),*boundary) && ram()==expected && service.state->cores==before,"early completion must preserve exact import boundary");
        const auto resume=rt.cpu().gpr[31];job.complete(owner,deadline);auto completed=*boundary;completed.set_gpr(2,0);
        check(!job.pending() && same_cpu(rt.cpu(),completed),"job completion changes only v0, not continuation PC");
        for(unsigned i=0;i<256;++i)expected[out-psprecomp::GuestMemory::kPhysicalBase+i]=mem.load8(out+i);
        check(ram()==expected && service.state->cores!=before,"completion must commit only real output and voice advancement");
        check(mix?(mem.load16(out)==16884 && mem.load16(out+2)==16884):(!mem.load16(out+32*4) && mem.load16(out+33*4)==16384),"actual render path must produce expected decoded/mixed samples");
        // Explicit single-context test dispatch to the reviewed saved RA.
        // This is not a PSP timer, thread switch, or automatic scheduler resume.
        rt.run(resume,5000);
        check(rt.stop_reason()=="Render wrapper returned" && !rt.cpu().gpr[2] && rt.cpu().gpr[29]==stack && rt.cpu().gpr[31]==ret && calls==count+1 && ram()==expected,"actual AOT epilogue must return once with restored frame and no second job");
        auto ancillary=rt.cpu();ancillary.gpr=initial.gpr;ancillary.pc=initial.pc;
        check(same_cpu(ancillary,initial),"render stop/complete/resume must preserve HI/LO and FPU/VFPU bits");
        now+=1000;deadline+=1000;
    };
    run(false);run(true);
    // Validate visibility through the game's real height-query wrapper.
    call(0x08a27bb8,{out+1024});check(mem.load32(out+1024)==E::maximum,"post-completion query must expose the advanced envelope");
    setup({stack-64});auto before=service.state->cores;auto frame_ram=ram();
    for(unsigned b=0;b<4;++b)frame_ram[stack-16+b-psprecomp::GuestMemory::kPhysicalBase]=(ret>>(8*b))&255;
    rt.run(0x08a2775c,5000);
    check(rt.stop_reason()=="Render output overlaps reviewed wrapper frame" && !job.pending() && service.state->cores==before && ram()==frame_ram && boundary && same_cpu(rt.cpu(),*boundary),"output must not overwrite the saved continuation");
    setup({core,out});const auto direct_ram=ram();rt.run(0x08a2f398,5000);
    check(rt.stop_reason()=="Unreviewed render wrapper continuation" && !job.pending() && service.state->cores==before && ram()==direct_ram && boundary && same_cpu(rt.cpu(),*boundary),"direct import with an unreviewed caller must refuse");
    mem.store8(source,0x50);setup({out});auto expected=ram();
    for(unsigned b=0;b<4;++b)expected[stack-16+b-psprecomp::GuestMemory::kPhysicalBase]=(ret>>(8*b))&255;
    rt.run(0x08a2775c,5000);
    check(rt.stop_reason()=="Render preparation refused: VAG predictor unsupported" && !job.pending() && !service.state->render_pending && service.state->cores==before && ram()==expected && boundary && same_cpu(rt.cpu(),*boundary),"late decode preparation failure must preserve wrapper/core/output state");
    std::cout<<"Guarded FFIV render and mix wrappers passed real staged PCM, early refusal, exact import stop, explicit completion/AOT epilogue resume and real height visibility\n";
    std::cout<<"Output/frame overlap, unreviewed continuation and bad predictor refuse. Caller/deadline/resume remain explicit single-context fixtures; no PSP scheduler, outer mutex caller or Windows sound\n";
}catch(const std::exception &e){std::cerr<<"SAS RENDER RESUME FAILURE: "<<e.what()<<'\n';return 1;}}
