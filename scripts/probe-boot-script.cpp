#include "psprecomp/runtime.hpp"
#include "psprecomp/elf32.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
    return a.gpr==b.gpr&&a.pc==b.pc&&a.hi==b.hi&&a.lo==b.lo&&a.fcr31==b.fcr31&&a.vfpu_ctrl==b.vfpu_ctrl&&
        std::bit_cast<std::array<unsigned,32>>(a.fpr)==std::bit_cast<std::array<unsigned,32>>(b.fpr)&&
        std::bit_cast<std::array<unsigned,128>>(a.vfpu)==std::bit_cast<std::array<unsigned,128>>(b.vfpu);
}
int main(int argc,char **argv){try{
    check(argc==3||argc==4,"usage: probe-boot-script elf privately-decoded-reference [input-budget]");
    const unsigned budget=argc==4?static_cast<unsigned>(std::stoul(argv[3])):459;
    check(budget>=5&&budget<=459,"Unreviewed decoder input budget");
    constexpr unsigned workspace=0x08850000,data=0x08852000,context=0x08854000,records=0x08855000;
    constexpr unsigned source=0x08ab5e80,stack=0x09fff000,ret=0x09ffe000,size=1270;
    std::ifstream input(argv[2],std::ios::binary);check(bool(input),"Missing private reference data");
    std::vector<unsigned char> reference((std::istreambuf_iterator<char>(input)),{});
    check(reference.size()==size,"Unexpected boot reference size");
    psprecomp::Runtime rt;auto &mem=rt.memory();auto &cpu=rt.cpu();
    const auto stats=psprecomp::Elf32Image::from_file(argv[1]).load_and_relocate(mem);
    check(!stats.invalid&&!stats.unsupported,"ELF relocation failed");psprecomp::register_generated_functions(rt);
    rt.register_function(ret,[](auto &runtime,auto &){runtime.stop("Boot probe returned");},"probe_return");
    for(unsigned r=16;r<=23;++r)cpu.set_gpr(r,0x12340000+r);
    cpu.set_gpr(28,0x1234001c);cpu.set_gpr(30,0x1234001e);
    auto run=[&](unsigned entry){
        cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);const auto saved=cpu;rt.run(entry,100000);
        check(rt.stop_reason()=="Boot probe returned","Native unit did not return");
        check(cpu.gpr[29]==stack&&cpu.gpr[31]==ret&&cpu.gpr[28]==saved.gpr[28]&&cpu.gpr[30]==saved.gpr[30],"Native unit failed saved-register return");
        for(unsigned r=16;r<=23;++r)check(cpu.gpr[r]==saved.gpr[r],"Native unit damaged callee-saved register");
        auto ancillary=cpu;ancillary.gpr=saved.gpr;ancillary.pc=saved.pc;check(same_cpu(ancillary,saved),"Native unit damaged ancillary CPU bits");
    };
    auto unchanged_outside=[&](const auto &before,auto allowed){
        const auto &after=mem.bytes();for(unsigned i=0;i<after.size();++i)if(after[i]!=before[i])
            check(allowed(i+psprecomp::GuestMemory::kPhysicalBase),"Unexpected RAM write outside declared workspace/output/stack");
    };
    auto in_stack=[&](unsigned address){return address>=stack-0x80&&address<stack;};
    // Probe-owned buffers, not guessed game heap allocations or PSP providers.
    mem.zero(workspace,0x1030);mem.zero(data,size+16);
    auto before=mem.bytes();cpu.set_gpr(4,workspace);cpu.set_gpr(5,source);cpu.set_gpr(6,data);cpu.set_gpr(7,0);
    run(0x088f8774);
    unchanged_outside(before,[&](unsigned a){return (a>=workspace&&a<workspace+0x1030)||in_stack(a);});
    check(mem.load32(workspace+0x24)==size&&mem.load32(workspace+0x20)==data&&mem.load32(workspace+0x1c)==source,"Native decoder initialization mismatch");
    before=mem.bytes();unsigned steps=0;
    do{
        check(++steps<=459,"Native decoder failed to finish within bounded steps");
        const auto old_input=mem.load32(workspace+0x1c),old_output=mem.load32(workspace+0x18);
        cpu.set_gpr(4,workspace);cpu.set_gpr(5,budget);run(0x088f87f8);
        check(cpu.gpr[2]<=1,"Unexpected decoder continuation status");
        check(mem.load32(workspace+0x1c)>old_input||mem.load32(workspace+0x18)>old_output,"Native decoder made no progress");
        check(mem.load32(workspace+0x1c)<=source+459&&mem.load32(workspace+0x18)<=size,"Native decoder exceeded input/output extent");
    }while(cpu.gpr[2]);
    check(cpu.gpr[2]==0&&mem.load32(workspace+0x18)==size&&mem.load32(workspace+0x20)==data+size&&mem.load32(workspace+0x1c)==source+459,"Native decoder final sizes/pointers mismatch");
    check(std::equal(reference.begin(),reference.end(),mem.bytes().begin()+data-psprecomp::GuestMemory::kPhysicalBase),"Native decoder disagrees with independent bounded analysis");
    unchanged_outside(before,[&](unsigned a){return (a>=workspace&&a<workspace+0x1030)||(a>=data&&a<data+size)||in_stack(a);});
    std::cout<<"Native incremental decoder matches all 1270 boot bytes; consumed 459 compressed bytes in "<<steps<<" steps (input budget "<<budget<<"), no HLE callbacks or CPU fallback\n";

    check(mem.load32(0x08af2500)==0x089228a4&&mem.load32(0x08a6ee1c)==0x08923904,"Original dispatcher/wait pointers differ");
    mem.zero(context,0x58);mem.zero(records,8);
    mem.store32(context+0x20,0x08af24ec);mem.store32(context+0x24,data);mem.store32(context+0x28,records);
    mem.store16(records+4,1);mem.store16(records+6,mem.load16(data+16));
    auto expected=mem.bytes();auto put=[&](unsigned a,unsigned value,unsigned length=4){for(unsigned i=0;i<length;++i)expected[a-psprecomp::GuestMemory::kPhysicalBase+i]=(value>>(8*i))&255;};
    put(context+0x2c,records+8);put(context+0x30,data+34);put(context+0x40,0x601);put(context+0x44,1,1);put(records+6,16,2);
    cpu.set_gpr(4,context);run(0x08922cbc);check(cpu.gpr[2]==0,"Actual initial wait did not yield normally");
    auto exact_except_stack=[&](){const auto &actual=mem.bytes();for(unsigned i=0;i<actual.size();++i)if(!in_stack(i+psprecomp::GuestMemory::kPhysicalBase))check(actual[i]==expected[i],"Boot prefix exact RAM mismatch");};
    exact_except_stack();
    bool queried=false,captured=false;std::optional<psprecomp::AllegrexContext> stopped;
    rt.register_hle("scePower",0xfdb5bfe9,[&](auto &,auto &c){check(c.gpr[31]==0x088f0fd8,"Wrong clock query site");queried=true;c.set_gpr(2,222);});
    rt.register_hle("scePower",0x469989ad,[&](auto &r,auto &c){check(queried&&c.gpr[4]==333&&c.gpr[5]==333&&c.gpr[6]==166&&c.gpr[31]==0x088f0ff8,"Real boot clock request mismatch");captured=true;stopped=c;r.stop("Real boot clock request captured");});
    expected=mem.bytes();put(context+0x2c,records);put(context+0x30,data+42);put(context+0x40,0x880);put(context+0x44,1,1);
    cpu.set_gpr(4,context);cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);rt.run(0x08922cbc,100000);
    check(captured&&stopped&&same_cpu(cpu,*stopped)&&rt.stop_reason()=="Real boot clock request captured","Did not preserve real boot clock request stop");exact_except_stack();
    std::cout<<"Unmodified decoded boot stream: actual wait(0) yielded, next AOT loop invocation requested PLL/CPU/bus 333/333/166\n";
    std::cout<<"Object/record storage and starting CPU=222 remain explicit fixtures. Setter stops without success/state/time changes. Normal boot reachability and completed transition remain unproved\n";
}catch(const std::exception &e){std::cerr<<"BOOT SCRIPT PROBE FAILURE: "<<e.what()<<'\n';return 1;}}
