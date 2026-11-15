#include "psprecomp/runtime.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/common.hpp"
#include <fstream>
#include <iostream>
#include <map>
namespace psprecomp {void register_generated_functions(Runtime &);}
static constexpr unsigned core=0x08b08980,flag=0x08af93f0,stack=0x09fff000,ret=0x09ffe000,output=0x08840000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
    return a.gpr==b.gpr && a.pc==b.pc && a.hi==b.hi && a.lo==b.lo && a.fcr31==b.fcr31 && a.vfpu_ctrl==b.vfpu_ctrl &&
        std::bit_cast<std::array<unsigned,32>>(a.fpr)==std::bit_cast<std::array<unsigned,32>>(b.fpr) &&
        std::bit_cast<std::array<unsigned,128>>(a.vfpu)==std::bit_cast<std::array<unsigned,128>>(b.vfpu);
}
struct Case {
    const char *name;unsigned entry,site,nid;std::vector<unsigned> input,forward;
    std::vector<std::pair<unsigned,unsigned>> saved{{0,31}};unsigned frame=16,uninitialized=0x80420100;
    bool effect=false;
};
int main(int argc,char **argv){try{
    if(argc!=3)throw std::runtime_error("usage: probe-sas-wrappers elf coverage-csv");
    const std::vector<Case> cases{
        {"render",0x08a2775c,0x08a277a0,0xa3589d81,{output},{core,output}},
        {"render_mix",0x08a277b4,0x08a27804,0x50a14dfc,{output,1024,2048},{core,output,1024,2048}},
        {"init",0x08a27818,0x08a27858,0x42778a9f,{512},{core,512,32,0,44100},{{0,16},{4,17},{8,18},{12,19},{16,31}},32,0x80420101},
        {"key_on",0x08a27918,0x08a27940,0x76f01aca,{3},{core,3}},
        {"key_off",0x08a27954,0x08a2797c,0xa0cf2fa4,{3},{core,3}},
        {"pause_query",0x08a27990,0x08a279bc,0x2c8e6ab3,{},{core},{{0,31}},16,0},
        {"volume",0x08a279cc,0x08a27a14,0x440ca7d8,{3,100,200,300,400},{core,3,100,200,300,400}},
        {"pitch",0x08a27a30,0x08a27a6c,0xad84d37f,{3,4096},{core,3,4096}},
        {"vag",0x08a27a80,0x08a27ac0,0x99944089,{3,0x08850000,16,1},{core,3,0x08850000,16,1}},
        {"noise",0x08a27adc,0x08a27b0c,0xb7660a23,{3,8},{core,3,8}},
        {"simple_adsr",0x08a27b28,0x08a27b60,0xcbcd4f79,{3,0x5fc0,15},{core,3,0x5fc0,15}},
        {"end_query",0x08a27b7c,0x08a27ba8,0x68a46b95,{},{core},{{0,31}},16,0},
        {"height_query",0x08a27bb8,0x08a27be0,0x07f58c24,{output},{core,output}},
        {"effect_enable",0x08a27bf4,0x08a27c54,0xf983b186,{1,0},{core,1,0},{{0,16},{4,17},{8,31}},16,0x80420100,true},
        {"effect_volume",0x08a27c88,0x08a27ce8,0xd5a229c9,{512,1024},{core,512,1024},{{0,16},{4,17},{8,31}},16,0x80420100,true},
        {"effect_type",0x08a27d1c,0x08a27d70,0x33d4ab37,{0xffffffff},{core,0xffffffff},{{0,16},{4,31}},16,0x80420100,true},
        {"effect_param",0x08a27da0,0x08a27e00,0x267a6dd2,{10,20},{core,10,20},{{0,16},{4,17},{8,31}},16,0x80420100,true},
        {"clear_flag",0x08a27e34,0,0,{},{},{},0}
    };
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);std::map<unsigned,unsigned> coverage;
    unsigned runs=0,mode_fixture_calls=0;
    auto run=[&](const Case &test,bool enabled,unsigned mode,bool positive_control=false,std::optional<unsigned> forced_return={}){
        ++runs;psprecomp::Runtime rt;auto &memory=rt.memory();auto &cpu=rt.cpu();
        const auto reloc=elf.load_and_relocate(memory);check(!reloc.invalid && !reloc.unsupported,"ELF relocations failed");
        psprecomp::register_generated_functions(rt);
        rt.register_function(ret,[](auto &rt,auto &){rt.stop("Wrapper returned");},"probe_return");
        bool captured=false;unsigned calls=0;std::optional<psprecomp::AllegrexContext> boundary;
        const auto info=elf.find_module_info(memory);check(info.has_value(),"missing module info");
        for(const auto &item:elf.scan_imports(memory,*info))if(item.library=="sceSasCore")
            rt.register_hle(item.library,item.nid,[&,nid=item.nid](auto &rt,auto &ctx){
                ++calls;const auto site=ctx.gpr[31]-8;coverage.insert_or_assign(site,nid);
                check(ctx.gpr[4]==core,"wrapper must pass the actual fixed core pointer");
                if(nid==0xe175ef66){
                    // Explicit branch-testing fixture, never a game binding:
                    // return only the supplied mode, without writing memory.
                    check(test.effect,"unexpected output-mode fixture query");++mode_fixture_calls;
                    const auto before=ctx;ctx.set_gpr(2,mode);auto expected=before;expected.set_gpr(2,mode);
                    check(same_cpu(ctx,expected),"query fixture changes only v0");return;
                }
                check(nid==test.nid && site==test.site,"unexpected first non-query service call");
                for(unsigned i=0;i<test.forward.size();++i)check(ctx.gpr[4+i]==test.forward[i],"wrapper argument forwarding differs");
                const auto before=ctx;boundary=ctx;captured=true;rt.stop("Captured service boundary");
                check(same_cpu(ctx,before),"capture must not fabricate a result");
            });
        for(unsigned i=1;i<32;++i){cpu.gpr[i]=0x12340000+i;cpu.set_fpr_bits(i,0x7fc00000+i);}
        for(unsigned i=0;i<128;++i)cpu.vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
        cpu.hi=0x12345678;cpu.lo=0xabcdef01;cpu.fcr31=0x87654321;
        for(unsigned i=0;i<16;++i)cpu.vfpu_ctrl[i]=0x45670000+i;
        for(unsigned i=0;i<test.input.size();++i)cpu.gpr[4+i]=test.input[i];
        cpu.gpr[29]=positive_control?core+test.frame:stack;cpu.gpr[31]=ret;
        memory.store32(flag,enabled?1:0);std::array<std::uint8_t,3616> poison;poison.fill(0xa5);memory.copy_in(core,poison);
        const auto initial=cpu;const auto bytes=memory.bytes();std::vector<std::uint8_t> expected(bytes.begin(),bytes.end());
        if(positive_control){
            bool trapped=false;try{rt.run(test.entry,2000);}catch(const std::runtime_error &e){trapped=std::string(e.what())=="Direct AOT write to opaque SAS core";}
            check(trapped && !calls && std::equal(expected.begin(),expected.end(),memory.bytes().begin()),"actual guarded cluster must trap before core write/service call");return;
        }
        for(const auto &[offset,reg]:test.saved)for(unsigned b=0;b<4;++b)
            expected[stack-test.frame+offset+b-psprecomp::GuestMemory::kPhysicalBase]=(initial.gpr[reg]>>(b*8))&255;
        if(test.nid==0 && enabled)for(unsigned b=0;b<4;++b)expected[flag-psprecomp::GuestMemory::kPhysicalBase+b]=0;
        rt.run(test.entry,2000);
        if(!std::equal(expected.begin(),expected.end(),memory.bytes().begin()))throw std::runtime_error(std::string(test.name)+": RAM changed beyond exact saved stack slots");
        auto ancillary=cpu;ancillary.gpr=initial.gpr;ancillary.pc=initial.pc;
        check(same_cpu(ancillary,initial),"wrapper must preserve HI/LO and all FPU/VFPU bits/controls");
        const bool should_capture=!forced_return && test.nid && (test.nid==0x42778a9f?!enabled:enabled && (!test.effect || mode==0));
        if(should_capture){
            check(captured && rt.stop_reason()=="Captured service boundary" && calls==(test.effect?2u:1u),"expected captured boundary not reached");
            check(boundary && same_cpu(cpu,*boundary),"stopped service boundary cannot mutate the captured CPU afterward");
        }else{
            const unsigned result=forced_return.value_or(!test.nid && enabled?0:test.effect && enabled?0x80420024:test.uninitialized);
            if(rt.stop_reason()!="Wrapper returned" || cpu.gpr[2]!=result)throw std::runtime_error(std::string(test.name)+": unexpected wrapper guard return");
            check(!captured && calls==(test.effect && enabled?1u:0u) && cpu.gpr[29]==stack && cpu.gpr[31]==ret,"return guard must restore frame without fake service call");
            for(const auto &[offset,reg]:test.saved){(void)offset;check(cpu.gpr[reg]==initial.gpr[reg],"guard return must restore saved registers");}
        }
    };
    for(const auto &test:cases){
        run(test,false,0);run(test,true,0);
        if(test.effect)run(test,true,1);
    }
    // Pointer values are not direct dereferences: capture the API boundary
    // before any host service writes to this deliberately overlapping output.
    auto pointer_case=cases[0];pointer_case.input={core};pointer_case.forward={core,core};run(pointer_case,true,0);
    auto bad_alignment=cases[0];bad_alignment.input={output+1};run(bad_alignment,true,0,false,0x80420005);
    auto null_output=cases[0];null_output.input={0};run(null_output,true,0,false,0x80420005);
    auto bad_mix=cases[1];bad_mix.input[0]=output+1;run(bad_mix,true,0,false,0x80420005);
    auto zero_pitch=cases[7];zero_pitch.input[1]=0;run(zero_pitch,true,0,false,0x80420012);
    run(cases[0],true,0,true);
    std::map<unsigned,unsigned> expected_coverage;
    for(const auto &test:cases)if(test.nid)expected_coverage.emplace(test.site,test.nid);
    for(unsigned site:{0x08a27c78u,0x08a27d0cu,0x08a27d90u,0x08a27e24u})expected_coverage.emplace(site,0xe175ef66);
    check(coverage==expected_coverage,"coverage must match exactly 21 reviewed call sites; three init-loop calls remain untested");
    std::ofstream report(argv[2]);if(!report)throw std::runtime_error("Cannot write private coverage report");
    report<<"call_site,nid\n";for(const auto &[site,nid]:coverage)report<<psprecomp::hex32(site)<<','<<psprecomp::hex32(nid)<<'\n';
    report.flush();if(!report)throw std::runtime_error("Cannot finish private coverage report");
    std::cout<<"Guarded wrapper cluster passed "<<runs<<" scenarios across "<<cases.size()<<" wrapper entries and 21/24 direct service sites; exact forwarding/stack/flag writes and guard returns checked\n";
    std::cout<<"Mode-query fixture calls: "<<mode_fixture_calls<<"; all other service boundaries stop without successful results. Poisoned core bytes remain untouched\n";
    std::cout<<"Isolated evidence only: three init-loop service sites, unknown aliases and normal-boot coverage remain unresolved; no provider/title screen/fallback\n";
}catch(const std::exception &e){std::cerr<<"SAS WRAPPER PROBE FAILURE: "<<e.what()<<'\n';return 1;}}
