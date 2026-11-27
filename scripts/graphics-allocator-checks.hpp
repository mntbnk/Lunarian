#pragma once
#include "controller-config-checks.hpp"
#include <cstring>
#include "graphics-object-checks.hpp"
namespace ff4 {
struct GraphicsAllocatorChecks {
    struct Boundary {psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;};
    std::vector<Boundary> boundaries;
    std::vector<std::uint8_t> ram,vram;
    psprecomp::AllegrexContext expected;
    bool configured=false,active=false;unsigned seen=0;
    std::unique_ptr<GraphicsObjectChecks> object;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics allocator mismatch: ")+why);}
    GraphicsAllocatorChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &entry,const std::vector<std::uint8_t> &before):ram(before),vram(rt.memory().vram_bytes()),expected(entry){
        auto load=[&](unsigned address){unsigned value=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");
            std::memcpy(&value,ram.data()+at,4);return value;};
        auto word=[&](unsigned address,unsigned value){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&value,4);};
        auto boundary=[&](const psprecomp::AllegrexContext &cpu){boundaries.push_back({cpu,ram});};
        require(entry.pc==0x08a100e8 && entry.gpr[4]==0x0890d75c && entry.gpr[5]==0x0890d824,"actual original hook arguments");
        boundary(expected);
        for(const auto address:{0x08af16c0u,0x08af16c4u})word(address,0x0890d75c);
        for(const auto address:{0x08af16ccu,0x08af16d0u})word(address,0x0890d824);
        expected.set_gpr(3,0x08af0000);expected.set_gpr(6,0x08af0000);expected.set_gpr(7,0x08af16c0);expected.set_gpr(8,0x08af16cc);
        expected.set_gpr(4,0x0890d7c4);expected.set_gpr(5,0x0890d860);expected.set_gpr(18,0x0890d7c4);expected.set_gpr(19,0x0890d860);
        expected.set_gpr(31,0x0890ef7c);expected.pc=0x08a1012c;boundary(expected);
        word(0x08af16c4,0x0890d7c4);word(0x08af16d0,0x0890d860);
        expected.set_gpr(2,0x08af0000);expected.set_gpr(4,0x0890d75c);expected.set_gpr(5,0x0890d824);
        expected.set_gpr(6,16);expected.set_gpr(7,0);expected.set_gpr(31,0x0890ef90);expected.pc=0x08a10248;
        configured=rt.has_function(0x08a10248);
        if(configured){
            require(rt.has_function(0x08a10284) && rt.has_function(0x08a10170) && rt.has_function(0x08a101f0),"complete configuration profile");
            const auto sp=entry.gpr[29];
            auto wrapper=[&](unsigned index,unsigned alignment,unsigned caller,unsigned helper_return){
                boundary(expected);word(sp-16,caller);
                const auto allocate=expected.gpr[4],release=expected.gpr[5];
                expected.set_gpr(2,release);expected.set_gpr(3,alignment);expected.set_gpr(4,index);expected.set_gpr(5,allocate);
                expected.set_gpr(6,release);expected.set_gpr(7,alignment);expected.set_gpr(8,0);expected.set_gpr(29,sp-16);
                expected.set_gpr(31,helper_return);expected.pc=0x08a10170;boundary(expected);
                const auto record=0x08af16d8+36*index;
                word(record,allocate);word(record+4,release);
                const std::uint16_t align=static_cast<std::uint16_t>(alignment);std::memcpy(ram.data()+record+8-psprecomp::GuestMemory::kPhysicalBase,&align,2);
                ram.at(record+10-psprecomp::GuestMemory::kPhysicalBase)=0;ram.at(record+11-psprecomp::GuestMemory::kPhysicalBase)=1;
                expected.set_gpr(2,release);expected.set_gpr(3,1);expected.set_gpr(4,1);expected.set_gpr(5,0);
                expected.set_gpr(29,sp);expected.set_gpr(31,caller);expected.pc=0x08a101f0;boundary(expected);
                const auto flag=ram.at(0x08af1707-psprecomp::GuestMemory::kPhysicalBase);
                expected.set_gpr(2,0x08af16d8);expected.set_gpr(3,0);expected.set_gpr(4,flag);expected.set_gpr(5,0x08af16d8);expected.set_gpr(6,0x08af16fc);
                if(!flag){
                    const auto a=load(0x08af16d8),f=load(0x08af16dc);const auto packed=load(0x08af16e0);
                    word(0x08af16fc,a);word(0x08af1700,f);
                    std::memcpy(ram.data()+0x08af1704-psprecomp::GuestMemory::kPhysicalBase,ram.data()+0x08af16e0-psprecomp::GuestMemory::kPhysicalBase,3);
                    expected.set_gpr(2,(packed>>16)&255);expected.set_gpr(3,a);expected.set_gpr(4,f);expected.set_gpr(5,packed&65535);
                }
            };
            wrapper(0,16,0x0890ef90,0x08a10270);
            expected.set_gpr(4,0x0890d7c4);expected.set_gpr(5,0x0890d860);expected.set_gpr(6,64);expected.set_gpr(7,0);
            expected.set_gpr(31,0x0890efa4);expected.pc=0x08a10284;
            wrapper(1,64,0x0890efa4,0x08a102ac);
            for(unsigned r=16;r<=19;++r)expected.set_gpr(r,load(sp+4*(r-16)));
            require(load(sp+16)==0x08907d78,"actual resource initializer caller");
            expected.set_gpr(29,sp+32);expected.set_gpr(31,0x08907d80);expected.pc=0x0891c270;
        }
        if(rt.has_function(0x0891c270)){require(configured,"complete graphics-object profile");object=std::make_unique<GraphicsObjectChecks>(rt,expected,ram);}
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(object){object->observe(rt,cpu,pc);if(object->active)return;}
        if(pc==0x08a100e8)active=true;if(!active)return;
        if(pc!=0x08a100e8 && pc!=0x08a1012c && pc!=0x08a10248 && pc!=0x08a10284 && pc!=0x08a10170 && pc!=0x08a101f0)return;
        require(seen<boundaries.size() && pc==boundaries[seen].cpu.pc && ThreadServices::same_context(cpu,boundaries[seen].cpu) &&
            rt.memory().bytes()==boundaries[seen].ram,"original hook/configuration helper order and full CPU/RAM");++seen;
    }
    void verify(psprecomp::Runtime &rt){
        require(seen==boundaries.size(),"complete prior allocator setup sequence");
        if(object){object->verify(rt);return;}
        require(rt.stop_reason()==(configured?"No recompiled function registered at 0x0891C270":"No recompiled function registered at 0x08A10248") &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"complete native hook/configuration CPU/RAM/VRAM prediction");
        std::cout<<"Original allocator/free hooks registered their real game addresses; ";
        if(configured)std::cout<<"original16/64-byte configuration and conditional inheritance passed; resource initializer returned to next0891C270; ";
        else std::cout<<"next original configuration08A10248; ";
        std::cout<<"full CPU/RAM/VRAM passed, no allocator callback invoked or allocation invented\n";
    }
    bool post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){if(!object || !object->active)return false;object->post_import(rt,cpu);return true;}
};
}
