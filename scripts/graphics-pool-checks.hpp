#pragma once
#include "controller-config-checks.hpp"
#include <cstring>
#include "graphics-allocator-checks.hpp"
namespace ff4 {
struct GraphicsPoolChecks {
    psprecomp::AllegrexContext entry,clear,copy,expected,pool_return;
    std::vector<std::uint8_t> entry_ram,clear_ram,copy_ram,ram,vram;
    unsigned entries=0,clears=0,copies=0;
    bool active=false;
    bool dimensions=false;
    std::vector<psprecomp::AllegrexContext> dimension_cpus;
    std::vector<std::uint8_t> dimension_ram,first_power_ram,second_power_ram;
    unsigned dimension_calls=0,returns=0;
    std::unique_ptr<GraphicsAllocatorChecks> allocator;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics pool mismatch: ")+why);}
    GraphicsPoolChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        entry(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()){
        auto load=[&](unsigned address){unsigned value=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
            require(at<=ram.size()-4,"prediction read range");std::memcpy(&value,ram.data()+at,4);return value;};
        auto word=[&](unsigned address,unsigned value){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
            require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&value,4);};
        const auto pool=cpu.gpr[4],label=cpu.gpr[5],frame=cpu.gpr[29]-32;
        const auto graphics=load(0x08ac9ce4),texture=load(graphics+0x34);
        require(cpu.pc==0x0890ea74 && pool==0x08ac9a28 && label==0x08a6b794 && !cpu.gpr[6] && texture==0x04154000,"actual default pool inputs");
        for(unsigned r=16;r<=20;++r)word(frame+4*(r-16),cpu.gpr[r]);word(frame+20,cpu.gpr[31]);
        word(pool+0x38,0);ram.at(pool+0x49-psprecomp::GuestMemory::kPhysicalBase)=1;word(pool+0x4c,pool+0x50);
        word(pool+0xbc,0);word(pool+0xc0,0x08af39e0);clear_ram=ram;
        clear=cpu;clear.set_gpr(4,0x08af39e0);clear.set_gpr(5,0);clear.set_gpr(6,64);clear.set_gpr(16,texture);
        clear.set_gpr(17,label);clear.set_gpr(18,pool);clear.set_gpr(19,1);clear.set_gpr(29,frame);clear.set_gpr(31,0x0890eadc);clear.pc=0x089ffd2c;
        std::fill(ram.begin()+0x08af39e0-psprecomp::GuestMemory::kPhysicalBase,ram.begin()+0x08af3a20-psprecomp::GuestMemory::kPhysicalBase,0);
        word(pool+0x3c,0x08af39f0);ram.at(pool+0xc4-psprecomp::GuestMemory::kPhysicalBase)=0;copy_ram=ram;
        copy=clear;copy.set_gpr(2,0x08af39e0);copy.set_gpr(4,pool+0x18);copy.set_gpr(5,label);copy.set_gpr(6,0xffffffff);
        copy.set_gpr(7,0xffffffff);copy.set_gpr(8,0x08af3a20);copy.set_gpr(9,0);copy.set_gpr(31,0x0890eafc);copy.pc=0x089ffea8;
        unsigned length=0;
        for(;;){require(length<32,"original label fits its declared field");const auto source=label+length-psprecomp::GuestMemory::kPhysicalBase;
            require(source<ram.size(),"original label source mapped");const auto value=ram[source];ram.at(pool+0x18+length-psprecomp::GuestMemory::kPhysicalBase)=value;
            ++length;if(!value)break;}
        const unsigned packed_dimensions=0x01000100;word(0x08af3a04,packed_dimensions);
        word(pool+0xb8,texture);word(pool+0xb4,0);word(pool+0xb0,0);
        expected=copy;expected.set_gpr(2,pool+0x18);expected.set_gpr(4,pool);expected.set_gpr(5,0x08af39f0);
        expected.set_gpr(6,pool+0x18+length);expected.set_gpr(7,label+length);expected.set_gpr(8,0);expected.set_gpr(17,256);
        expected.set_gpr(31,0x0890eb24);expected.pc=0x0890daac;
        dimensions=rt.has_function(0x0890daac);
        if(dimensions){
            require(rt.has_function(0x0890dab8) && rt.has_function(0x0890db38) && rt.has_function(0x088f8d5c),"complete dimension helper profile");
            dimension_ram=ram;dimension_cpus.push_back(expected);
            auto power=expected;power.set_gpr(2,256);power.set_gpr(4,256);power.set_gpr(31,0x0890eb2c);power.pc=0x0890dab8;
            dimension_cpus.push_back(power);
            word(frame-16,texture);word(frame-12,0x0890eb2c);first_power_ram=ram;
            auto count=power;count.set_gpr(16,256);count.set_gpr(29,frame-16);count.set_gpr(31,0x0890dacc);count.pc=0x088f8d5c;
            dimension_cpus.push_back(count);
            auto height=power;height.set_gpr(4,pool);height.set_gpr(5,1);height.set_gpr(6,0);height.set_gpr(20,256);
            height.set_gpr(31,0x0890eb38);height.pc=0x0890db38;dimension_cpus.push_back(height);
            power=height;power.set_gpr(4,256);power.set_gpr(31,0x0890eb40);power.pc=0x0890dab8;dimension_cpus.push_back(power);
            word(frame-16,texture);word(frame-12,0x0890eb40);second_power_ram=ram;
            count=power;count.set_gpr(16,256);count.set_gpr(29,frame-16);count.set_gpr(31,0x0890dacc);count.pc=0x088f8d5c;dimension_cpus.push_back(count);
            // Both256 values have one set bit; the original rounding loop
            // returns256, and both exact reciprocal scales are1/256.
            word(pool+0x40,0x3b800000);word(pool+0x44,0x3b800000);ram.at(pool+0x48-psprecomp::GuestMemory::kPhysicalBase)=1;
            const unsigned commands[]{0xc2000000,0xc3000000,0xcb000000,0xa8040100,0xa0154000,0xb8000808,0xcb000000,0xc6000101,0xc7000101,0x0b000000};
            for(unsigned i=0;i<10;++i)word(pool+0x50+i*4,commands[i]);
            pool_return=entry;
            for(const auto [reg,value]:{std::pair{2u,0xc3000000u},{3u,pool+0x6c},{4u,pool+0x50},{5u,0xa8040100u},{6u,0xb8000808u},
                {7u,0xa0154000u},{8u,0xc6000101u},{9u,0xc7000101u},{10u,0xc2000000u},{11u,0x0b000000u},{12u,0xcb000000u},
                {13u,texture&0xffffffu},{14u,0x800u},{15u,pool+0x5c},{24u,0x01000000u},{31u,0x0890ef44u}})pool_return.set_gpr(reg,value);
            pool_return.set_fpr_bits(12,0x3b800000);pool_return.set_fpr_bits(13,0x3b800000);pool_return.set_fpr_bits(14,0x43800000);pool_return.pc=0x0890ef44;
            expected=pool_return;expected.set_gpr(4,0x0890d75c);expected.set_gpr(5,0x0890d824);expected.set_gpr(16,0x0890d75c);
            expected.set_gpr(17,0x0890d824);expected.set_gpr(31,0x0890ef60);expected.pc=0x08a100e8;
        }
        if(rt.has_function(0x08a100e8)){require(dimensions,"complete allocator-hook profile");allocator=std::make_unique<GraphicsAllocatorChecks>(rt,expected,ram);}
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x0890ea74){active=true;++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram,"original constructor entry CPU/RAM");}
        if(!active)return;
        if(allocator){allocator->observe(rt,cpu,pc);if(allocator->object && allocator->object->active)return;}
        if(pc==0x089ffd2c){++clears;require(ThreadServices::same_context(cpu,clear) && rt.memory().bytes()==clear_ram,"original static descriptor clear exact CPU/RAM");}
        if(pc==0x089ffea8){++copies;require(ThreadServices::same_context(cpu,copy) && rt.memory().bytes()==copy_ram,"original label copy entry exact CPU/RAM");}
        if(dimensions && (pc==0x0890daac || pc==0x0890dab8 || pc==0x0890db38 || pc==0x088f8d5c)){
            require(dimension_calls<dimension_cpus.size(),"dimension call count");
            const auto &image=dimension_calls<2?dimension_ram:(dimension_calls<5?first_power_ram:second_power_ram);
            require(ThreadServices::same_context(cpu,dimension_cpus[dimension_calls]) && rt.memory().bytes()==image,"original dimensions/rounding/popcount helper order and full CPU/RAM");++dimension_calls;
        }
        if(dimensions && pc==0x0890ef44){++returns;require(ThreadServices::same_context(cpu,pool_return) && rt.memory().bytes()==ram,"completed original pool return full CPU/RAM");}
        require(rt.memory().vram_bytes()==vram,"pool metadata does not write pixels");
    }
    void verify(psprecomp::Runtime &rt){
        require(entries==1 && clears==1 && copies==1 && dimension_calls==unsigned(dimensions)*6 && returns==unsigned(dimensions),"complete prior pool native sequence");
        if(allocator){allocator->verify(rt);return;}
        require(
            rt.stop_reason()==(dimensions?"No recompiled function registered at 0x08A100E8":"No recompiled function registered at 0x0890DAAC") &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,
            "complete original pool prefix CPU/RAM/VRAM and next dimension helper");
        std::cout<<"Original graphics pool selected reserved VRAM04154000, cleared its64-byte static descriptor, copied its real label and stored256x256 dimensions; ";
        if(dimensions)std::cout<<"real rounding/popcount and exact1/256 scales passed; ten command-template words written only to RAM; actual constructor returned and reached allocator-hook setter08A100E8; ";
        else std::cout<<"next0890DAAC; ";
        std::cout<<"full CPU/RAM/VRAM passed, no allocation or pixel writes\n";
    }
    bool post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){return allocator && allocator->post_import(rt,cpu);}
};
}
