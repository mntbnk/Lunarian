#pragma once
#include "thread-services.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
struct GuStateDisableChecks {
    psprecomp::AllegrexContext entry,writer,expected;
    std::vector<std::uint8_t> entry_ram,writer_ram,ram,vram;
    unsigned entries=0,writers=0;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU state disable mismatch: ")+why);}
    GuStateDisableChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        entry(cpu),writer(cpu),expected(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()){
        constexpr unsigned global=0x08af6180,context=global+0x4c;
        const auto sp=entry.gpr[29];
        auto word=[&](unsigned address,unsigned value){const auto offset=psprecomp::GuestMemory::canonical(address)-psprecomp::GuestMemory::kPhysicalBase;
            require(offset<=ram.size()-4,"predicted RAM write range");std::memcpy(ram.data()+offset,&value,4);};
        auto load=[&](unsigned address){unsigned value;std::memcpy(&value,ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,4);return value;};
        require(entry.pc==0x08a0f698 && entry.gpr[4]==6 && entry.gpr[31]==0x0891e828 && load(global+0x48)==context &&
            load(context+8)==0x48afe384 && rt.memory().load32(0x08ab549c)==0x08a0fae4,"actual state6 request, command pointer and jump-table target");
        const auto flags=load(global+0x44);
        word(sp-16,entry.gpr[16]);word(sp-12,entry.gpr[17]);word(sp-8,entry.gpr[31]);
        for(auto [reg,value]:{std::pair{2u,0x08af0000u},{4u,context},{5u,6u},{6u,0u},{7u,context},
            {16u,global},{17u,6u},{29u,sp-16},{31u,0x08a0f6c8u}})writer.set_gpr(reg,value);
        writer.pc=0x08a0f9d8;writer_ram=ram;
        word(0x48afe384,0x20000000);word(context+8,0x48afe388);word(global+0x44,flags&~0x40u);
        expected.set_gpr(2,0x20000000);expected.set_gpr(3,0xffffffbf);expected.set_gpr(4,0x710);expected.set_gpr(5,0x778);
        expected.set_gpr(6,1);expected.set_gpr(7,24);expected.set_gpr(8,context);expected.set_gpr(9,0x20000000);
        expected.set_gpr(31,0x0891e834);expected.pc=0x08a0f7e4;
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x08a0f698){++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram && rt.memory().vram_bytes()==vram,"original disable entry CPU/RAM/VRAM");}
        if(pc==0x08a0f9d8){++writers;require(ThreadServices::same_context(cpu,writer) && rt.memory().bytes()==writer_ram && rt.memory().vram_bytes()==vram,"original table dispatcher entry CPU/RAM/VRAM");}
    }
    void verify(psprecomp::Runtime &rt){
        require(entries==1 && writers==1 && rt.stop_reason()=="No recompiled function registered at 0x08A0F7E4" &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,
            "actual state6 jump-table dispatch, command/flag stores and caller return CPU/RAM/VRAM");
        std::cout<<"Original state6 disable/table dispatcher emitted20000000 and cleared its actual GU flag; list pointer48AFE388; next native depth-range helper08A0F7E4 reached; full CPU/RAM/VRAM passed\n";
    }
};
}
