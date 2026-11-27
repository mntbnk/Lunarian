#pragma once
#include "manager-checks.hpp"
#include "thread-services.hpp"
#include <cstring>
#include "ge-init-checks.hpp"
namespace ff4 {
struct NextObjectChecks {
    psprecomp::AllegrexContext entry,expected,service_cpu,configure_cpu;
    std::vector<std::uint8_t> before,ram,service_ram,configure_ram;
    ManagerSnapshot heap;
    std::uint32_t manager,size,flags,stack,stack_size,object;
    unsigned locks=0,unlocks=0,allocations=0,constructors=0,configures=0,service_locks=0,service_unlocks=0;
    bool pending=false,configuring;
    std::unique_ptr<GeInitChecks> ge_checks;
    const ThreadServices *thread_state;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native next object mismatch: ")+why);}
    NextObjectChecks(psprecomp::Runtime &rt,const ThreadServices &threads):entry(rt.cpu()),configuring(rt.has_function(0x0891ea0c)),thread_state(&threads){
        const auto bytes=rt.memory().bytes();before.assign(bytes.begin(),bytes.end());
        manager=rt.memory().load32(0x08aca1d8);size=rt.memory().load32(manager+4);flags=rt.memory().load32(manager+20);
        heap=inspect_manager(rt,manager,size);const auto &thread=threads.threads.at(0x109);stack=thread.stack_base;stack_size=thread.stack_size;
        std::cout<<"Next object old global="<<std::hex<<rt.memory().load32(0x08ac9ce4)<<'\n';
        require(!rt.memory().load32(0x08ac9ce4) && rt.memory().load32(0x08ac9cd8)!=0,"actual absent replacement and published controller");
        const auto free=std::find_if(heap.blocks.begin(),heap.blocks.end(),[](const auto &block){return !block.used;});
        require(free!=heap.blocks.end() && std::count_if(heap.blocks.begin(),heap.blocks.end(),[](const auto &block){return !block.used;})==1 && free->size>176,"single large free block");object=free->header+16;
    }
    void capture_constructor(psprecomp::Runtime &rt){
        require(locks==1 && unlocks==1 && allocations==1 && service_locks==1 && service_unlocks==1 && !pending,"one real allocation chain");
        const auto after=inspect_manager(rt,manager,size);auto &mem=rt.memory();const auto &cpu=rt.cpu();
        require(after.blocks.size()==heap.blocks.size()+1 && after.used==heap.used+160 && after.free+176==heap.free,"160-byte front split accounting");
        require(std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &block){return block.used && block.header+16==object && block.size==160;}),"predicted new object payload");
        for(const auto &block:heap.blocks)if(block.used){
            require(std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &next){return next.used && next.header==block.header && next.size==block.size;}),"old block identity");
            const auto at=block.header+16-psprecomp::GuestMemory::kPhysicalBase;
            require(std::equal(before.begin()+at,before.begin()+at+block.size,mem.bytes().begin()+at),"old live payload preservation");
        }
        auto allowed=[&](unsigned address){
            if((address>=manager && address<manager+64) || (address>=object && address<object+160) || (address>=stack && address<stack+stack_size))return true;
            return std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &block){return address>=block.header && address<block.header+16;});
        };
        for(std::size_t i=0;i<before.size();++i)if(before[i]!=mem.bytes()[i])require(allowed(static_cast<unsigned>(i)+psprecomp::GuestMemory::kPhysicalBase),"allocation write bounds");
        auto abi=entry;for(unsigned r=1;r<=15;++r)abi.set_gpr(r,cpu.gpr[r]);
        for(unsigned r:{24u,25u})abi.set_gpr(r,cpu.gpr[r]);
        abi.hi=cpu.hi;abi.lo=cpu.lo;abi.set_gpr(16,0x08ad0000);abi.set_gpr(17,object);abi.set_gpr(18,flags&1);
        abi.set_gpr(29,entry.gpr[29]-32);abi.set_gpr(31,0x0891eb54);abi.pc=0x0891e724;
        require(ThreadServices::same_context(cpu,abi) && cpu.gpr[4]==object && cpu.gpr[2]==0 && mem.load32(manager+20)==flags && !mem.load32(0x08ac9ce4),"allocator ABI and uncommitted object");
        const auto frame=cpu.gpr[29],base=psprecomp::GuestMemory::kPhysicalBase;
        require(!mem.load32(frame) && mem.load32(frame+4)==entry.gpr[16] && mem.load32(frame+8)==entry.gpr[17] && mem.load32(frame+12)==entry.gpr[18] && mem.load32(frame+16)==entry.gpr[31],"initializer saved frame");
        const auto upper=frame+20-base,end=stack+stack_size-base;
        require(upper<=end && end<=before.size() && std::equal(before.begin()+upper,before.begin()+end,mem.bytes().begin()+upper),"caller stack above initializer saves");
        const auto bytes=mem.bytes();ram.assign(bytes.begin(),bytes.end());expected=cpu;
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-base,&value,4);};
        put(frame-16,cpu.gpr[16]);put(frame-12,cpu.gpr[31]);put(object+0x48,0);
        std::fill(ram.begin()+object+0x4c-base,ram.begin()+object+0x90-base,0);
        ram.at(object+0x90-base)=0;ram.at(object+0x91-base)=1;put(0x08ac9ce4,object);
        expected.set_gpr(2,object);expected.set_gpr(4,object);expected.set_gpr(5,0);expected.set_gpr(6,0xffffffff);
        expected.set_gpr(7,0xffffffff);expected.set_gpr(8,object+0x90);expected.set_gpr(9,0);
        expected.set_gpr(31,0x0891eb60);expected.pc=0x0891ea0c;
        if(configuring){
            configure_cpu=expected;configure_ram=ram;
            put(frame-16,expected.gpr[16]);put(frame-12,expected.gpr[17]);put(frame-8,expected.gpr[31]);
            expected.set_gpr(16,object);expected.set_gpr(29,frame-16);expected.set_gpr(31,0x0891ea24);expected.pc=0x08a0e960;
        }
        std::cout<<"Next object native allocation="<<std::hex<<object<<"; heap, old payloads, stack and ABI passed\n";
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x08a0e960 && rt.has_function(pc)){
            require(configuring && !ge_checks,"one GE initialization entry");verify_object(rt);ge_checks=std::make_unique<GeInitChecks>(rt,thread_state);
        }
        if(ge_checks){ge_checks->observe(rt,cpu,pc);return;}
        if(pc==0x089319dc){++locks;require(locks==1 && cpu.gpr[31]==0x0891eb0c,"initializer lock caller");}
        if(pc==0x089312ec){++allocations;require(allocations==1 && cpu.gpr[4]==160 && !cpu.gpr[5] && !cpu.gpr[6] && cpu.gpr[31]==0x0891eb30 && (rt.memory().load32(manager+20)&1),"actual allocation request");}
        if(pc==0x0893195c){++unlocks;require(unlocks==1 && cpu.gpr[17]==object && cpu.gpr[31]==0x0891eb44,"initializer unlock caller");}
        if(pc==0x0891e724){++constructors;require(constructors==1,"one constructor");capture_constructor(rt);}
        if(configuring && pc==0x0891ea0c){++configures;require(configures==1 && ThreadServices::same_context(cpu,configure_cpu) &&
            std::equal(configure_ram.begin(),configure_ram.end(),rt.memory().bytes().begin()),"retained configure entry CPU/RAM");}
        if(pc!=0x08a2f908 && pc!=0x08a2f900)return;
        const bool lock=pc==0x08a2f908;
        require(!pending && cpu.gpr[4]==0x08af3f08 && cpu.gpr[5]==1 && cpu.gpr[31]==(lock?0x089319f8u:0x08931974u),"manager mutex request");
        require(rt.memory().load32(0x08af3f08)==(lock?0u:1u) && rt.memory().load32(0x08af3f0c)==(lock?0u:0x109u) && (!lock || !cpu.gpr[6]),"uncontended manager input");
        service_cpu=cpu;service_cpu.set_gpr(2,0);const auto bytes=rt.memory().bytes();service_ram.assign(bytes.begin(),bytes.end());
        const auto at=0x08af3f08-psprecomp::GuestMemory::kPhysicalBase;
        const unsigned count=lock?1:0,owner=lock?0x109:0;std::memcpy(service_ram.data()+at,&count,4);std::memcpy(service_ram.data()+at+4,&owner,4);pending=true;
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        if(ge_checks){ge_checks->observe_import(rt,cpu);return;}
        require(pending && ThreadServices::same_context(cpu,service_cpu) && std::equal(service_ram.begin(),service_ram.end(),rt.memory().bytes().begin()),"mutex publication exact CPU/RAM");
        if(cpu.pc==0x08a2f908)++service_locks;else{require(cpu.pc==0x08a2f900,"expected unlock import");++service_unlocks;}pending=false;
    }
    void verify_object(psprecomp::Runtime &rt){
        require(constructors==1 && configures==unsigned(configuring) && !pending && locks==1 && unlocks==1 && allocations==1 && service_locks==1 && service_unlocks==1,"native initializer chain counts");
        require(ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"constructor/configuration exact CPU/RAM");
        std::cout<<"Original next-object constructor published defined fields; exact CPU/RAM passed at next configuration dependency\n";
    }
    void verify(psprecomp::Runtime &rt){if(ge_checks)ge_checks->verify(rt);else verify_object(rt);}
};
}
