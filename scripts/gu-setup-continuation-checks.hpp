#pragma once
#include "thread-services.hpp"
#include <bit>
#include <cstring>
#include <iostream>
namespace ff4 {
struct GuSetupContinuationChecks {
    struct Boundary {unsigned pc;psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;};
    psprecomp::AllegrexContext expected;
    std::vector<std::uint8_t> ram,vram;
    std::vector<Boundary> boundaries;unsigned entries=0;
    bool viewport=false;
    static constexpr unsigned global=0x08af6180,context=global+0x4c;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU setup continuation mismatch: ")+why);}
    unsigned load(unsigned address)const{const auto offset=psprecomp::GuestMemory::canonical(address)-psprecomp::GuestMemory::kPhysicalBase;
        require(offset<=ram.size()-4,"predicted read range");unsigned value;std::memcpy(&value,ram.data()+offset,4);return value;}
    void word(unsigned address,unsigned value){const auto offset=psprecomp::GuestMemory::canonical(address)-psprecomp::GuestMemory::kPhysicalBase;
        require(offset<=ram.size()-4,"predicted write range");std::memcpy(ram.data()+offset,&value,4);}
    void regs(std::initializer_list<std::pair<unsigned,unsigned>> values){for(auto [reg,value]:values)expected.set_gpr(reg,value);}
    void save(unsigned pc){expected.pc=pc;boundaries.push_back({pc,expected,ram});}
    const char *expected_stop()const{return viewport?"No recompiled function registered at 0x08A0F7B8":"No recompiled function registered at 0x08A0F714";}
    GuSetupContinuationChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        expected(cpu),ram(before),vram(rt.memory().vram_bytes()){
        require(cpu.pc==0x08a0f640 && cpu.gpr[4]==2 && cpu.gpr[31]==0x0891e83c && load(context+8)==0x48afe390 &&
            rt.memory().load32(0x08ab548c)==0x08a0fa28,"actual state2 enable and original table target");
        save(0x08a0f640);const auto entry=expected;const auto sp=expected.gpr[29];
        const auto flags=load(global+0x44),sx=load(context+0xac),sy=load(context+0xb0),ex=load(context+0xb4),ey=load(context+0xb8);
        word(sp-16,entry.gpr[16]);word(sp-12,entry.gpr[17]);word(sp-8,entry.gpr[31]);
        regs({{2,0x08af0000},{4,context},{5,2},{6,1},{16,global},{17,2},{29,sp-16},{31,0x08a0f670}});
        save(0x08a0f9d8);
        const auto command=load(context+8),start=(sy<<10)|sx,end=(ey<<10)|ex;
        word(context+0xa8,1);word(command,0xd4000000|start);word(command+4,0xd5000000|end);
        word(command+8,0x15000000);word(command+12,0x16000000|end);word(context+8,command+16);word(global+0x44,flags|4);
        expected=entry;
        regs({{2,0x08ab5484},{3,4},{4,2048},{5,2048},{6,480},{7,272},{8,0x15000000},{10,0xd4000000|start},{11,ey<<10},
            {12,command+4},{13,0x16000000|end},{14,0xd5000000|end},{15,command+16},{24,0xd5000000},{25,0x16000000},{31,0x0891e850}});
        expected.pc=0x08a0f714;
        viewport=rt.has_function(0x08a0f714);
        if(viewport){
            save(0x08a0f714);
            require(rt.memory().load32(0x08ab5444)==0x3f000000 && rt.memory().load32(0x08ab5448)==0xbf000000,"actual viewport half-scale constants");
            const auto output=load(context+8);
            for(auto [fpr,value]:{std::pair{0u,0x45000000u},{1u,0xbf000000u},{2u,2048u},{3u,0x43700000u},{4u,0x45000000u},
                {5u,2048u},{6u,0xc3080000u},{7u,0x43880000u},{8u,0x3f000000u},{9u,0x43f00000u},{10u,272u},{11u,480u}})expected.set_fpr_bits(fpr,value);
            word(output,0x42437000);word(output+4,0x43c30800);word(output+8,0x45450000);word(output+12,0x46450000);word(context+8,output+16);
            regs({{2,output+16},{3,0x46000000},{4,0xffff},{5,0},{6,0x45000000},{7,0x450000},{8,0x450000},{9,output+4},
                {10,0x46450000},{11,0x45450000},{12,0x43c30800},{13,context},{14,0xc30800},{15,output},{24,0xc3080000},
                {25,0x42437000},{31,0x0891e85c}});expected.pc=0x08a0f7b8;
        }
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc!=0x08a0f640 && pc!=0x08a0f714 && !(pc==0x08a0f9d8 && cpu.gpr[31]==0x08a0f670))return;
        require(entries<boundaries.size(),"bounded setup entries");const auto &boundary=boundaries[entries++];
        require(pc==boundary.pc && ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==boundary.ram &&
            rt.memory().vram_bytes()==vram,"original setup entry CPU/RAM/VRAM");
    }
    void verify(psprecomp::Runtime &rt){
        require(entries==boundaries.size() && rt.stop_reason()==expected_stop() && ThreadServices::same_context(rt.cpu(),expected) &&
            rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"complete setup return CPU/RAM/VRAM");
        std::cout<<"Original state2 enable emitted actual context clipping words and set its GU flag; "<<(viewport?"viewport emitted four checked float24 words; next original near/far depth-range helper08A0F7B8 reached":"next original viewport helper08A0F714 reached")<<"; complete CPU/RAM/VRAM passed\n";
    }
};
}
