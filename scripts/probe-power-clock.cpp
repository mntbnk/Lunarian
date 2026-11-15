#include "psprecomp/runtime.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
#include <optional>
#include <algorithm>
namespace psprecomp {void register_generated_functions(Runtime &);}
static constexpr unsigned context=0x08850000,data=0x08851000,records=0x08852000,stack=0x09fff000,ret=0x09ffe000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
    return a.gpr==b.gpr && a.pc==b.pc && a.hi==b.hi && a.lo==b.lo && a.fcr31==b.fcr31 && a.vfpu_ctrl==b.vfpu_ctrl &&
        std::bit_cast<std::array<unsigned,32>>(a.fpr)==std::bit_cast<std::array<unsigned,32>>(b.fpr) &&
        std::bit_cast<std::array<unsigned,128>>(a.vfpu)==std::bit_cast<std::array<unsigned,128>>(b.vfpu);
}
int main(int argc,char **argv){try{
    if(argc<2 || argc>3 || (argc==3 && std::string(argv[2])!="80" && std::string(argv[2])!="180" && std::string(argv[2])!="stream"))throw std::runtime_error("usage: probe-power-clock elf [80|180|stream]");
    const bool stream=argc==3 && std::string(argv[2])=="stream";
    const bool dispatch=argc==3 && !stream;const auto opcode=dispatch?static_cast<unsigned>(std::stoul(argv[2],nullptr,16)):0;
    struct Case {unsigned requested;std::optional<unsigned> cpu;unsigned bus;};
    const Case cases[]{{222,333,111},{333,222,166},{221,222,110},{0,222,0},{222,222,111},{333,333,166},{222,{},111}};
    unsigned captures=0,skips=0,queries=0;
    for(const auto &test:cases){
        psprecomp::Runtime rt;auto &mem=rt.memory();const auto elf=psprecomp::Elf32Image::from_file(argv[1]);
        const auto reloc=elf.load_and_relocate(mem);check(!reloc.invalid && !reloc.unsupported,"ELF relocation failed");
        check(mem.load32(0x08a30e58)==0 && mem.load32(0x08a30e5c)==0x0880f838,"actual relocated dispatch record differs");
        check(mem.load32(0x08af24fc)==0 && mem.load32(0x08af2500)==0x089228a4 && mem.load32(0x08a6ee24)==0x08923934,"actual virtual dispatcher/end records differ");
        const auto sites=elf.relocation_sites();check(std::any_of(sites.begin(),sites.end(),[](const auto &r){return r.type==2 && r.patch_address==0x08a30e5c;}),"dispatch pointer must have an actual R32 relocation");
        psprecomp::register_generated_functions(rt);rt.register_function(ret,[](auto &rt,auto &){rt.stop("Clock argument caller returned");},"probe_return");
        // Only the literal argument path is selected by this explicit context.
        // No actual game parameter stream or starting hardware clock is assumed.
        mem.zero(context,0x48);mem.store32(context+0x30,data);mem.store32(data,test.requested);
        constexpr unsigned payload=data+0x12;
        if(stream){
            mem.zero(context,0x58);mem.zero(data,0x40);mem.zero(records,0x10);
            mem.store32(context+0x20,0x08af24ec);mem.store32(context+0x24,data);mem.store32(context+0x28,records);
            mem.store16(data+8,1);mem.store16(records+4,1);
            mem.store32(payload,0x00000880);mem.store32(payload+4,test.requested);mem.store32(payload+8,0x00000402);
        }
        bool captured=false;std::optional<psprecomp::AllegrexContext> boundary;
        rt.register_hle("scePower",0xfdb5bfe9,[&](auto &rt,auto &cpu){
            ++queries;check(cpu.gpr[31]==0x088f0fd8,"wrong CPU getter call site");
            if(!test.cpu){boundary=cpu;rt.stop("CPU clock provenance unavailable");return;}
            // Explicit branch fixture: v0 only. This is not a normal provider
            // or evidence for a complete PLL/CPU/bus starting profile.
            cpu.set_gpr(2,*test.cpu);
        });
        rt.register_hle("scePower",0x469989ad,[&](auto &rt,auto &cpu){
            check(test.cpu && *test.cpu!=test.requested && cpu.gpr[31]==0x088f0ff8,"unexpected clock setter call");
            check(cpu.gpr[4]==test.requested && cpu.gpr[5]==test.requested && cpu.gpr[6]==test.bus,"actual game clock request tuple mismatch");
            ++captures;captured=true;boundary=cpu;rt.stop("Captured clock transition request");
            // No fake setter success, clock mutation or transition delay.
        });
        auto &cpu=rt.cpu();for(unsigned i=1;i<32;++i)cpu.gpr[i]=0x12340000+i;
        for(unsigned i=0;i<32;++i)cpu.set_fpr_bits(i,0x7fc00000+i);
        for(unsigned i=0;i<128;++i)cpu.vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
        cpu.hi=0xabcdef01;cpu.lo=0x23456789;cpu.gpr[4]=context;cpu.gpr[5]=opcode;cpu.gpr[29]=stack;cpu.gpr[31]=ret;
        const auto initial=cpu;auto expected=mem.bytes();
        auto put=[&](unsigned address,unsigned value){for(unsigned b=0;b<4;++b)expected[address-psprecomp::GuestMemory::kPhysicalBase+b]=(value>>(8*b))&255;};
        const bool returns=test.cpu && *test.cpu==test.requested;
        put(context+0x30,stream?payload+(returns?12:8):data+4);
        expected[context+0x44-psprecomp::GuestMemory::kPhysicalBase]=stream && returns?0:1;
        if(stream){
            put(context+0x2c,records+(returns?8:0));put(context+0x40,returns?0x00000402:0x00000880);
            if(returns){expected[records+4-psprecomp::GuestMemory::kPhysicalBase]=0;expected[records+6-psprecomp::GuestMemory::kPhysicalBase]=8;}
            const unsigned frame=stack-0x30;put(frame,1);
            for(unsigned r=16;r<=23;++r)put(frame+4+(r-16)*4,initial.gpr[r]);
            put(frame+0x24,initial.gpr[30]);put(frame+0x28,ret);put(frame-16,0x08922d9c);
        }
        const unsigned argument_stack=stack-(stream?0x40:dispatch?16:0);
        if(dispatch)put(stack-16,ret);
        put(argument_stack-16,dispatch || stream?0x08922a30:ret);put(argument_stack-32,stream?context:initial.gpr[16]);put(argument_stack-28,0x0880f850);
        rt.run(stream?0x08922cbc:dispatch?0x089228a4:0x0880f838,10000);
        check(mem.bytes()==expected,"clock path changed RAM beyond actual argument cursor/index and saved stack words");
        if(!test.cpu){check(!captured && boundary && rt.stop_reason()=="CPU clock provenance unavailable" && same_cpu(cpu,*boundary),"unknown starting CPU must stop without a fabricated query result");}
        else if(*test.cpu!=test.requested){check(captured && boundary && rt.stop_reason()=="Captured clock transition request" && same_cpu(cpu,*boundary),"setter boundary must preserve the exact stopped CPU");}
        else{
            ++skips;check(!captured && rt.stop_reason()=="Clock argument caller returned" && cpu.gpr[2]==0 && cpu.gpr[29]==stack && cpu.gpr[31]==ret && cpu.gpr[16]==initial.gpr[16],"same-CPU branch must skip setter and return through real caller");
            if(stream){
                for(unsigned r=17;r<=23;++r)check(cpu.gpr[r]==initial.gpr[r],"command loop must restore callee-saved registers");
                check(cpu.gpr[30]==initial.gpr[30],"command loop must restore frame pointer");
            }
        }
        auto ancillary=cpu;ancillary.gpr=initial.gpr;ancillary.pc=initial.pc;
        check(same_cpu(ancillary,initial),"clock argument path must preserve HI/LO and FPU/VFPU bits");
    }
    check(queries==7 && captures==4 && skips==2,"clock path case coverage mismatch");
    if(dispatch)std::cout<<"Actual AOT command dispatcher selected the unmodified relocated clock handler through jalr for opcode "<<std::hex<<opcode<<std::dec<<"; seven branch cases and exact extra return frame passed\n";
    if(stream)std::cout<<"Actual AOT loop fetched command/argument from a synthetic stream, dispatched through unchanged virtual/table records and executed the real end command on returning branches\n";
    std::cout<<"Recompiled FFIV clock argument/reader/wrapper passed seven cases: literal cursor updates, CPU-query branch, exact requested PLL/CPU/half-bus forwarding and unchanged setter/unknown-clock stops\n";
    std::cout<<"CPU query and parameter data are explicit fixtures. Setter never succeeds or changes clocks; equal CPU alone cannot prove PLL/bus. Normal game clock/reachability remains unresolved\n";
}catch(const std::exception &e){std::cerr<<"POWER CLOCK PROBE FAILURE: "<<e.what()<<'\n';return 1;}}
