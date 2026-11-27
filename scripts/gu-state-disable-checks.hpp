#pragma once
#include "thread-services.hpp"
#include "gu-setup-continuation-checks.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
struct GuStateDisableChecks {
    psprecomp::AllegrexContext entry,writer,expected;
    std::vector<std::uint8_t> entry_ram,writer_ram,ram,vram;
    unsigned entries=0,writers=0;
    bool screen_offset=false;unsigned offset_entries=0;
    psprecomp::AllegrexContext offset_cpu;
    std::vector<std::uint8_t> offset_ram;
    std::unique_ptr<GuSetupContinuationChecks> setup;
    const char *expected_stop()const{return setup?setup->expected_stop():(screen_offset?"No recompiled function registered at 0x08A0F640":"No recompiled function registered at 0x08A0F7E4");}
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
        screen_offset=rt.has_function(0x08a0f7e4);
        if(screen_offset){
            offset_cpu=expected;offset_ram=ram;
            require(rt.memory().load32(0x08af61c8)==context,"actual screen-offset command context");
            word(0x48afe388,0x4c007100);word(0x48afe38c,0x4d007780);word(context+8,0x48afe390);
            for(auto [reg,value]:{std::pair{2u,0x48afe390u},{3u,0x7780u},{4u,2u},{6u,0x4c007100u},{7u,0x4d000000u},
                {8u,0x4d007780u},{9u,context},{10u,0x48afe388u},{11u,0x7100u},{12u,0x4c000000u},{13u,0x08af0000u},
                {31u,0x0891e83cu}})expected.set_gpr(reg,value);
            expected.pc=0x08a0f640;
        }
        if(rt.has_function(0x08a0f640)){
            require(screen_offset,"original screen-offset prerequisite");setup=std::make_unique<GuSetupContinuationChecks>(rt,expected,ram);
            expected=setup->expected;ram=setup->ram;
        }
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(setup)setup->observe(rt,cpu,pc);
        if(pc==0x08a0f698 && cpu.gpr[4]==6){++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram && rt.memory().vram_bytes()==vram,"original disable entry CPU/RAM/VRAM");}
        if(pc==0x08a0f9d8 && cpu.gpr[31]==0x08a0f6c8 && cpu.gpr[5]==6){++writers;require(ThreadServices::same_context(cpu,writer) && rt.memory().bytes()==writer_ram && rt.memory().vram_bytes()==vram,"original table dispatcher entry CPU/RAM/VRAM");}
        if(screen_offset && pc==0x08a0f7e4){++offset_entries;require(ThreadServices::same_context(cpu,offset_cpu) && rt.memory().bytes()==offset_ram && rt.memory().vram_bytes()==vram,"original screen-offset entry CPU/RAM/VRAM");}
    }
    void verify(psprecomp::Runtime &rt){
        require(entries==1 && writers==1 && offset_entries==unsigned(screen_offset) && rt.stop_reason()==expected_stop() &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,
            "actual state6 jump-table dispatch, command/flag stores and caller return CPU/RAM/VRAM");
        if(setup){setup->verify(rt);return;}
        std::cout<<(screen_offset?"Original state6 disable/table dispatcher and screen-offset writer passed; words4C007100/4D007780; list pointer48AFE390; next native state-enable helper08A0F640 reached; full CPU/RAM/VRAM passed\n":
            "Original state6 disable/table dispatcher emitted20000000 and cleared its actual GU flag; list pointer48AFE388; next native screen-offset helper08A0F7E4 reached; full CPU/RAM/VRAM passed\n");
    }
};
}
