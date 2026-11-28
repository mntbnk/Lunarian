#pragma once
#include "controller-config-checks.hpp"
#include "graphics-projection-input-checks.hpp"
#include "graphics-tangent-checks.hpp"
#include <cstring>
namespace ff4 {
struct GraphicsAngleChecks {
    psprecomp::AllegrexContext entry,core_entry,expected;
    std::vector<std::uint8_t> entry_ram,core_ram,ram,vram;
    unsigned entries=0,cores=0;
    bool classified=false;unsigned classifications=0;
    std::vector<psprecomp::AllegrexContext> classifier_cpus;
    std::vector<std::uint8_t> classifier_ram;
    std::unique_ptr<GraphicsTangentChecks> tangent;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics angle mismatch: ")+why);}
    GraphicsAngleChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &before,const std::vector<std::uint8_t> &image):
        entry(before),expected(before),entry_ram(image),ram(image),vram(rt.memory().vram_bytes()){
        auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&bits,4);};
        auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
        require(entry.pc==0x08a08bbc && entry.fpr_bits(12)==0x41200000 && entry.fpr_bits(13)==0 &&
            rt.has_function(0x08a0966c) && load(0x08ab4758)==1,"actual atan2 inputs, core and original library mode");
        const auto sp=entry.gpr[29]-64;
        word(sp+44,entry.fpr_bits(20));word(sp+48,entry.fpr_bits(22));word(sp+52,entry.fpr_bits(24));word(sp+56,entry.gpr[16]);word(sp+60,entry.gpr[31]);
        expected.set_fpr_bits(20,0);expected.set_fpr_bits(22,0x41200000);expected.set_gpr(29,sp);expected.set_gpr(31,0x08a08be0);expected.pc=0x08a0966c;
        core_entry=expected;core_ram=ram;
        // The original core takes positive Y/nonnegative zero X and returns
        // its embedded pi/2 binary32 constant, without calling atan/division.
        word(sp-32,0);word(sp-28,0x41200000);word(sp-16,entry.gpr[16]);word(sp-12,0x08a08be0);
        for(const auto [reg,value]:{std::pair{4u,0xffffffffu},{5u,1u},{6u,0u},{7u,0x7f800000u},{8u,0x41200000u},{9u,0u},{10u,0u},{16u,0x08ab0000u},{31u,0x08a08bfcu}})expected.set_gpr(reg,value);
        expected.set_fpr_bits(0,0x3fc90fdb);expected.set_fpr_bits(12,0);expected.set_fpr_bits(24,0x3fc90fdb);expected.pc=0x08a0c320;
        classified=rt.has_function(0x08a0c320);
        if(classified){
            classifier_ram=ram;classifier_cpus.push_back(expected);
            expected.set_gpr(2,0);expected.set_gpr(4,0);expected.set_gpr(5,0x7f800000);expected.set_gpr(31,0x08a08c0c);expected.set_fpr_bits(12,0x41200000);
            classifier_cpus.push_back(expected);
            // Both real NaN classifiers return0. The original wrapper returns
            // pi/2 and restores its callee-saved registers. The caller negates
            // the angle, stores it, and takes its original in-range path.
            expected.set_gpr(4,0x40c90000);expected.set_gpr(16,entry.gpr[16]);expected.set_gpr(29,entry.gpr[29]+48);expected.set_gpr(31,0x0891b8dc);
            expected.set_fpr_bits(0,0xbfc90fdb);expected.set_fpr_bits(12,0xbfc90fdb);expected.set_fpr_bits(13,0xc0490fdb);
            for(const auto reg:{20u,22u,24u})expected.set_fpr_bits(reg,entry.fpr_bits(reg));
            expected.fcr31&=~(1u<<23);expected.pc=0x0891b8dc;word(entry.gpr[16]+0x150,0xbfc90fdb);
            predict_graphics_projection_input(expected,ram,entry.gpr[16]);
        }
        if(rt.has_function(0x08a08b28)){require(classified,"complete tangent profile");tangent=std::make_unique<GraphicsTangentChecks>(rt,expected,ram);}
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(tangent)tangent->observe(rt,cpu,pc);
        if(pc==0x08a08bbc){++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram,"original wrapper entry full CPU/RAM");}
        if(pc==0x08a0966c){++cores;require(ThreadServices::same_context(cpu,core_entry) && rt.memory().bytes()==core_ram,"original core entry full CPU/RAM");}
        if(classified && pc==0x08a0c320){require(classifications<classifier_cpus.size() && ThreadServices::same_context(cpu,classifier_cpus[classifications]) &&
            rt.memory().bytes()==classifier_ram,"two actual classifier entries in original argument order full CPU/RAM");++classifications;}
    }
    void verify(psprecomp::Runtime &rt){
        if(tangent){require(entries==1 && cores==1 && classifications==2,"complete preceding angle sequence");tangent->verify(rt);return;}
        if(!ThreadServices::same_context(rt.cpu(),expected) || rt.memory().bytes()!=ram){
            const auto &got=rt.cpu();std::cerr<<"Angle diagnostic stop="<<rt.stop_reason()<<" pc="<<std::hex<<got.pc<<" expected="<<expected.pc<<" counts="<<entries<<"/"<<cores<<"/"<<classifications<<"\n";
            for(unsigned r=0;r<32;++r){if(got.gpr[r]!=expected.gpr[r])std::cerr<<"gpr"<<std::dec<<r<<std::hex<<" got="<<got.gpr[r]<<" expected="<<expected.gpr[r]<<"\n";
                if(got.fpr_bits(r)!=expected.fpr_bits(r))std::cerr<<"fpr"<<std::dec<<r<<std::hex<<" got="<<got.fpr_bits(r)<<" expected="<<expected.fpr_bits(r)<<"\n";}
            for(unsigned r=0;r<128;++r)if(std::bit_cast<unsigned>(got.vfpu[r])!=std::bit_cast<unsigned>(expected.vfpu[r]))std::cerr<<"vfpu"<<std::dec<<r<<std::hex<<" got="<<std::bit_cast<unsigned>(got.vfpu[r])<<" expected="<<std::bit_cast<unsigned>(expected.vfpu[r])<<"\n";
            unsigned differences=0;for(unsigned at=0;at<ram.size() && differences<24;++at)if(rt.memory().bytes()[at]!=ram[at]){std::cerr<<"RAM "<<std::hex<<psprecomp::GuestMemory::kPhysicalBase+at<<" got="<<unsigned(rt.memory().bytes()[at])<<" expected="<<unsigned(ram[at])<<"\n";++differences;}
        }
        require(entries==1 && cores==1 && classifications==(classified?2u:0u) && rt.stop_reason()==(classified?"No recompiled function registered at 0x08A08B28":"No recompiled function registered at 0x08A0C320") &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"original pi/2 result and next classification call full CPU/RAM/VRAM");
        std::cout<<"Original atan2 core returned exact pi/2 bits3FC90FDB for10/0; wrapper retained original mode1; ";
        if(classified)std::cout<<"both real input classifiers returned0; original wrapper/view-angle helper returned, stored -pi/2 and built the next transformed matrix; projection reached real tangent dependency08A08B28; ";
        else std::cout<<"next real input classifier08A0C320; ";
        std::cout<<"full CPU/RAM/VRAM passed\n";
    }
};
}
