#pragma once
#include "manager-checks.hpp"
#include "thread-services.hpp"
#include <cstring>
namespace ff4 {
struct WorkerConstructorChecks {
    psprecomp::AllegrexContext entry,constructor_entry;
    std::vector<std::uint8_t> before,constructor_ram;
    ManagerSnapshot heap;
    std::uint32_t manager,size,stack,stack_size,mode_flags,object=0;
    unsigned initializers=0,allocations=0,constructors=0,bases=0,resets=0,configures=0;
    WorkerConstructorChecks(psprecomp::Runtime &rt,ThreadServices &threads,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &ram):
        entry(cpu),before(ram),manager(rt.memory().load32(0x08aca1d8)),size(rt.memory().load32(manager+4)),
        stack(threads.threads.at(0x109).stack_base),stack_size(threads.threads.at(0x109).stack_size),mode_flags(rt.memory().load32(manager+20)){
        heap=inspect_manager(rt,manager,size);
        if(heap.blocks.size()!=131 || heap.used!=496368 || rt.memory().load32(0x08ac9cd8)!=0)
            throw std::runtime_error("Unexpected initializer heap/global state");
    }
    static void require(bool b,const char *why){if(!b)throw std::runtime_error(std::string("Native worker constructor mismatch: ")+why);}
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x0891e60c){
            ++initializers;require(ThreadServices::same_context(cpu,entry) &&
                std::equal(before.begin(),before.end(),rt.memory().bytes().begin()),"initializer entry CPU/RAM");
        }
        if(pc==0x089312ec){
            ++allocations;require(initializers==1 && constructors==0 && cpu.gpr[4]==104 && cpu.gpr[5]==0 && cpu.gpr[6]==0 &&
                                  cpu.gpr[31]==0x0891e64c,"actual allocation request arguments");
        }
        if(pc==0x0891e530){
            ++constructors;object=cpu.gpr[4];constructor_entry=cpu;
            const auto allocated=inspect_manager(rt,manager,size);
            require(allocated.blocks.size()==heap.blocks.size()+1 && allocated.used==heap.used+112 && allocated.free+128==heap.free,"104-byte request rounding/split accounting");
            require(std::any_of(allocated.blocks.begin(),allocated.blocks.end(),[&](const auto &b){return b.used && b.header+16==object && b.size==112;}),"new owned payload");
            require(std::none_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b){return b.used && b.header+16==object;}),"new allocation identity");
            for(const auto &b:heap.blocks)if(b.used){
                require(std::any_of(allocated.blocks.begin(),allocated.blocks.end(),[&](const auto &n){return n.used && n.header==b.header && n.size==b.size;}),"old block identity");
                const auto at=b.header+16-psprecomp::GuestMemory::kPhysicalBase;
                require(std::equal(before.begin()+at,before.begin()+at+b.size,rt.memory().bytes().begin()+at),"old live payload preservation");
            }
            auto abi=entry;
            for(unsigned r=1;r<=17;++r)abi.set_gpr(r,cpu.gpr[r]);
            for(unsigned r:{24u,25u})abi.set_gpr(r,cpu.gpr[r]);
            abi.hi=cpu.hi;abi.lo=cpu.lo;abi.set_gpr(29,entry.gpr[29]-16);abi.set_gpr(31,0x0891e670);abi.pc=pc;
            require(ThreadServices::same_context(cpu,abi) && cpu.gpr[16]==object && cpu.gpr[17]==(mode_flags&1) &&
                    rt.memory().load32(manager+20)==mode_flags,"allocator ABI/FPU/VFPU, restored mode and constructor arguments");
            const auto bytes=rt.memory().bytes();constructor_ram.assign(bytes.begin(),bytes.end());
            auto allowed=[&](std::uint32_t address){
                if(address>=manager && address<manager+64)return true;
                if(address>=object && address<object+112)return true;
                if(address>=stack && address<stack+stack_size)return true;
                return std::any_of(allocated.blocks.begin(),allocated.blocks.end(),[&](const auto &b){return address>=b.header && address<b.header+16;});
            };
            for(std::size_t i=0;i<before.size();++i)if(before[i]!=constructor_ram[i])
                require(allowed(static_cast<std::uint32_t>(i)+psprecomp::GuestMemory::kPhysicalBase),"allocator write outside heap metadata/new payload/owned stack");
            require(rt.memory().load32(0x08ac9cd8)==0,"no early object publication");
            std::cout<<"Native initializer allocated104 bytes in112-byte payload at "<<std::hex<<object<<"; all old live payloads preserved\n";
        }
        if(pc==0x0891dad8)++bases;
        if(pc==0x0891e500)++resets;
        if(pc==0x0891dbcc)++configures;
    }
    void verify(psprecomp::Runtime &rt){
        require(initializers==1 && allocations==1 && constructors==1 && bases==1 && resets==1 && configures==1,"constructor chain call counts");
        require(rt.stop_reason()=="Missing HLE import sceCtrl::sceCtrlSetSamplingMode","first unsupported controller service");
        auto ram=constructor_ram;
        auto byte=[&](std::uint32_t address,std::uint8_t value){ram.at(address-psprecomp::GuestMemory::kPhysicalBase)=value;};
        auto word=[&](std::uint32_t address,std::uint32_t value){
            const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;require(offset<=ram.size()-4,"expected write range");
            std::memcpy(ram.data()+offset,&value,4);
        };
        word(object+0x54,0x08af238c);byte(object+0x40,0);byte(object+0x42,1);byte(object+0x43,0);
        word(object+0x48,0);word(object+0x4c,0);byte(object+0x52,0);byte(object+0x51,0);
        for(unsigned offset:{0x58u,0x5cu,0x60u})word(object+offset,0xffffffff);
        byte(object+0x64,0);byte(object+0x65,1);
        const auto sp=constructor_entry.gpr[29];
        word(sp-16,constructor_entry.gpr[16]);word(sp-12,constructor_entry.gpr[31]);
        word(sp-32,object);word(sp-28,0x0891e568);
        word(sp-48,object);word(sp-44,constructor_entry.gpr[17]);word(sp-40,0x0891e518);
        auto cpu=constructor_entry;cpu.set_gpr(2,object);cpu.set_gpr(4,1);cpu.set_gpr(5,0);cpu.set_gpr(16,object);cpu.set_gpr(17,1);
        cpu.set_gpr(29,sp-48);cpu.set_gpr(31,0x0891dbf0);cpu.pc=0x08a2f6d0;
        require(ThreadServices::same_context(rt.cpu(),cpu) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"exact partial constructor CPU/RAM");
        require(rt.memory().load32(0x08ac9cd8)==0,"object remains unpublished");
        std::cout<<"Original base/derived/reset chain reached sampling-mode request; exact partial object/stack/register writes passed, global remains unpublished\n";
    }
};
}
