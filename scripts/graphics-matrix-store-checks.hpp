#pragma once
#include "controller-config-checks.hpp"
#include "graphics-orthographic-checks.hpp"
#include <cstring>
namespace ff4 {
struct GraphicsMatrixStoreChecks {
    psprecomp::AllegrexContext entry,setter_cpu,expected;
    std::vector<std::uint8_t> entry_ram,setter_ram,ram,vram;
    bool registered=false;unsigned entries=0,setters=0;
    unsigned object=0;
    std::unique_ptr<GraphicsOrthographicChecks> commands;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics matrix storage mismatch: ")+why);}
    GraphicsMatrixStoreChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &before,const std::vector<std::uint8_t> &image):
        entry(before),expected(before),entry_ram(image),ram(image),vram(rt.memory().vram_bytes()){
        auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
        auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&bits,4);};
        object=entry.gpr[16];const auto sp=entry.gpr[29];
        require(entry.pc==0x08a17ff8 && entry.gpr[4]==sp+32 && entry.gpr[5]==object+0x1f0 && entry.gpr[31]==0x0891bc24 &&
            !load(0x08ac9cb4),"actual non-null matrix/parameter inputs and unpublished object");
        for(unsigned lane=0;lane<16;++lane)word(0x08af6b80+4*lane,load(sp+32+4*lane));
        for(unsigned lane=0;lane<4;++lane)word(0x08af6b70+4*lane,load(object+0x1f0+4*lane));
        expected.set_gpr(2,0x08af6b70);expected.set_gpr(3,0x08af0000);expected.set_gpr(4,0x08a180fc);
        expected.set_gpr(5,load(object+0x1f0));expected.set_gpr(6,load(object+0x1f4));expected.set_gpr(7,load(object+0x1f8));
        expected.set_gpr(8,sp+96);expected.set_gpr(9,object+0x1f0);expected.pc=0x08918938;
        setter_cpu=expected;setter_ram=ram;registered=rt.has_function(0x08918938);
        if(registered){
            // The original setter retains a future handler pointer. It does
            // not call that handler or dispatch any fabricated graphics work.
            expected.set_gpr(5,0x08ad0000);word(0x08ac9c78,0x08a180fc);
            expected.set_fpr_bits(20,load(sp+112));
            for(const auto [reg,offset]:{std::pair{16u,116u},{17u,120u},{18u,124u},{31u,128u}})expected.set_gpr(reg,load(sp+offset));
            const auto defaults_sp=sp+144;require(expected.gpr[31]==0x0891bd50,"original vector frame return");
            expected.set_gpr(31,load(defaults_sp));require(expected.gpr[31]==0x0891bd88,"original defaults frame return");
            const auto constructor_sp=defaults_sp+16;
            expected.set_gpr(2,expected.gpr[16]);expected.set_gpr(16,load(constructor_sp));expected.set_gpr(31,load(constructor_sp+4));
            require(expected.gpr[2]==object && expected.gpr[31]==0x0891c308 && expected.gpr[16]==0x08ad0000,"original concrete constructor return");
            expected.set_gpr(29,constructor_sp+16);word(0x08ac9cb4,object);
            for(unsigned lane=0;lane<16;++lane){const auto bits=lane%5==0?0x3f800000u:0u;word(object+0x90+4*lane,bits);expected.vfpu[lane]=std::bit_cast<float>(bits);}
            word(object+0xc0,0xbca3d70a);word(object+0xc4,0xbca3d70a);expected.set_fpr_bits(12,0xbca3d70a);
            expected.set_gpr(4,0x08a6eb00);expected.set_gpr(31,0x0891c350);expected.pc=0x0891c08c;
        }
        if(rt.has_function(0x0891c08c)){require(registered,"complete orthographic continuation profile");commands=std::make_unique<GraphicsOrthographicChecks>(rt,expected,ram);}
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(commands)commands->observe(rt,cpu,pc);
        if(pc==0x08a17ff8){++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram,"original matrix helper entry full CPU/RAM");}
        if(registered && pc==0x08918938){++setters;require(ThreadServices::same_context(cpu,setter_cpu) && rt.memory().bytes()==setter_ram,"real matrix/parameter stores before setter full CPU/RAM");}
    }
    void verify(psprecomp::Runtime &rt){
        if(commands){require(entries==1 && setters==1,"complete preceding matrix store/registration sequence");commands->verify(rt);return;}
        require(entries==1 && setters==unsigned(registered) && rt.stop_reason()==(registered?"No recompiled function registered at 0x0891C08C":"No recompiled function registered at 0x08918938") &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"matrix storage/registration and constructor return full CPU/RAM/VRAM");
        std::cout<<"Original matrix/parameter storage completed; ";
        if(registered)std::cout<<"original setter retained future handler08A180FC without invoking it; vector/defaults/concrete constructor returned; parent published its640-byte object and reset its view; next0891C08C; ";
        else std::cout<<"next original setter08918938; ";
        std::cout<<"full CPU/RAM/VRAM passed, no pixels or invented callback work\n";
    }
};
}
