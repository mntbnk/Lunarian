#include "sas-core-services.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static constexpr unsigned entry=0x08a27818,core=0x08b08980,flag=0x08af93f0,stack=0x09fff000,ret=0x09ffe000;
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("usage: probe-sas-game-init decrypted-elf");
    for(unsigned scenario=0;scenario<4;++scenario){
        psprecomp::Runtime rt;const auto elf=psprecomp::Elf32Image::from_file(argv[1]);
        const auto reloc=elf.load_and_relocate(rt.memory());check(!reloc.invalid && !reloc.unsupported,"relocation failures");
        psprecomp::register_generated_functions(rt);ff4::SasCoreServices services;services.bind(rt);
        rt.register_function(ret,[](auto &rt,auto &){rt.stop("SAS game wrapper returned");},"probe_return");
        auto &cpu=rt.cpu();for(unsigned i=1;i<32;++i)cpu.gpr[i]=0x12340000+i;
        cpu.gpr[4]=scenario==1?92:512;cpu.gpr[29]=scenario==3?core+32:stack;cpu.gpr[31]=ret;
        rt.memory().store32(flag,scenario==2?1:0);
        const auto initial=cpu;const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> expected(bytes.begin(),bytes.end());
        if(scenario==3){
            // Deliberately overlap the synthetic caller stack with the opaque
            // object: the actual translated prologue must hit the guard.
            bool trapped=false;
            try{rt.run(entry,1000);}catch(const std::runtime_error &e){trapped=std::string(e.what())=="Direct AOT write to opaque SAS core";}
            check(trapped && std::equal(expected.begin(),expected.end(),rt.memory().bytes().begin()),"actual recompiled memory access must trap before writing opaque core");
            std::cout<<"Positive control: actual AOT prologue hit the core-access guard before changing any RAM\n";
            continue;
        }
        const std::array saved{initial.gpr[16],initial.gpr[17],initial.gpr[18],initial.gpr[19],initial.gpr[31]};
        for(unsigned slot=0;slot<saved.size();++slot)for(unsigned b=0;b<4;++b)
            expected[stack-32+slot*4+b-psprecomp::GuestMemory::kPhysicalBase]=(saved[slot]>>(b*8))&255;
        rt.run(entry,1000);
        check(std::equal(expected.begin(),expected.end(),rt.memory().bytes().begin()),"game wrapper may write only its five real saved stack words");
        check(services.state->cores.empty() && !services.state->layout,"no synthetic layout or successful initialization installed");
        if(scenario==0){
            check(rt.stop_reason()=="SAS core guest layout unavailable","real wrapper must stop at the layout gate");
            check(cpu.gpr[4]==core && cpu.gpr[5]==512 && cpu.gpr[6]==32 && cpu.gpr[7]==0 && cpu.gpr[8]==44100,"real recompiled wrapper must pass exact five PSP arguments including delay-slot sample rate");
            check(cpu.pc==0x08a2f340 && cpu.gpr[31]==0x08a27860 && cpu.gpr[29]==stack-32 && cpu.gpr[2]==0x80420000,"exact blocked import frame/result preservation");
            std::cout<<"Recompiled FFIV wrapper reached real SAS init import: core=08B08980 grain=512 voices=32 mode=0 rate=44100; refused missing layout without changing core/flag\n";
        }else{
            check(rt.stop_reason()=="SAS game wrapper returned" && cpu.gpr[29]==stack && cpu.gpr[31]==ret,"real game error epilogue restores stack/return");
            for(unsigned reg=16;reg<=19;++reg)check(cpu.gpr[reg]==initial.gpr[reg],"real epilogue restores saved registers");
            check(cpu.gpr[2]==(scenario==1?0x80420001u:0x80420101u),"real wrapper returns invalid grain or wrapper already-initialized result");
            std::cout<<(scenario==1?"Recompiled invalid-grain error path returned and left the game init flag clear\n":"Recompiled already-initialized guard returned without creating a host core\n");
        }
    }
    std::cout<<"Isolated game-code probe only: not a boot/title-screen advance, no interpreter/JIT or fake init success\n";
}catch(const std::exception &e){std::cerr<<"SAS GAME INIT PROBE FAILURE: "<<e.what()<<'\n';return 1;}}
