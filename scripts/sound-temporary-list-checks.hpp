#pragma once
#include "manager-checks.hpp"
#include "thread-services.hpp"
#include <cstring>
#include "sound-container-checks.hpp"
#include "sound-list-cleanup-checks.hpp"
#include "sound-collection-update-checks.hpp"
#include "next-object-checks.hpp"
namespace ff4 {
// The allocator has its own native tests. This checks its real caller, heap
// conservation and write bounds, without claiming exact volatile registers.
struct SoundTemporaryListChecks {
    psprecomp::AllegrexContext entry;
    std::vector<std::uint8_t> before;
    ManagerSnapshot heap;
    std::uint32_t manager,size,flags,stack,stack_size,container,predicted_node;
    unsigned constructors=0,allocations=0,locks=0,unlocks=0;
    unsigned service_locks=0,service_unlocks=0;
    std::optional<psprecomp::AllegrexContext> service_cpu;
    std::vector<std::uint8_t> service_ram;
    std::unique_ptr<SoundContainerChecks> container_checks;
    std::unique_ptr<SoundListCleanupChecks> cleanup_checks;
    std::unique_ptr<SoundCollectionUpdateChecks> collection_update_checks;
    std::unique_ptr<NextObjectChecks> next_object_checks;
    const ThreadServices *thread_services;
    unsigned container_passes=0;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native temporary list mismatch: ")+why);}
    SoundTemporaryListChecks(psprecomp::Runtime &rt,const ThreadServices &threads,
        const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &ram):entry(cpu),before(ram),thread_services(&threads){
        manager=rt.memory().load32(0x08aca1d8);size=rt.memory().load32(manager+4);flags=rt.memory().load32(manager+20);
        heap=inspect_manager(rt,manager,size);const auto &thread=threads.threads.at(0x109);
        stack=thread.stack_base;stack_size=thread.stack_size;container=rt.memory().load32(0x08ac9d8c);
        const auto free=std::find_if(heap.blocks.begin(),heap.blocks.end(),[](const auto &block){return !block.used;});
        require(free!=heap.blocks.end() && std::count_if(heap.blocks.begin(),heap.blocks.end(),[](const auto &block){return !block.used;})==1 && free->size>32,"single free split source");
        predicted_node=free->header+16;
        require(entry.gpr[4]==entry.gpr[29] && entry.gpr[5]==0 && container,"actual stack list and nonzero record container");
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x0891ead0 && rt.has_function(pc)){
            require(collection_update_checks && !next_object_checks,"one next initializer entry");collection_update_checks->verify(rt);
            next_object_checks=std::make_unique<NextObjectChecks>(rt,*thread_services);
        }
        if(next_object_checks){next_object_checks->observe(rt,cpu,pc);return;}
        if(pc==0x08927e20 && rt.has_function(pc)){
            require(container_checks && !collection_update_checks,"one collection update entry");container_checks->verify(rt);
            collection_update_checks=std::make_unique<SoundCollectionUpdateChecks>(rt);
        }
        if(collection_update_checks && collection_update_checks->observe(rt,cpu,pc))return;
        if(pc==0x08a2b480 && rt.has_function(pc)){
            ++container_passes;
            if(container_passes==1){verify_allocation(rt);container_checks=std::make_unique<SoundContainerChecks>(rt);}
            else if(container_passes==2){require(bool(cleanup_checks),"container pass after cleanup");
                verify_release(rt);cleanup_checks->verify_return(rt,container);container_checks=std::make_unique<SoundContainerChecks>(rt,2);}
            else{require(container_passes==3 && rt.has_function(0x08a2b6b4) && bool(container_checks),"one container pass after zero iteration");
                container_checks->verify(rt);container_checks=std::make_unique<SoundContainerChecks>(rt,3);}
        }
        if(pc==0x08a28fbc && rt.has_function(pc)){
            require(bool(container_checks) && !cleanup_checks,"one cleanup entry");container_checks->verify(rt);
            cleanup_checks=std::make_unique<SoundListCleanupChecks>(rt);
        }
        if(container_checks)container_checks->observe(rt,cpu,pc);
        if(cleanup_checks)cleanup_checks->observe(rt,cpu,pc);
        if(pc==0x08a28dcc){++constructors;require(constructors==1 && ThreadServices::same_context(cpu,entry) &&
            std::equal(before.begin(),before.end(),rt.memory().bytes().begin()),"constructor exact entry CPU/RAM");}
        if(pc==0x089319dc){++locks;require(constructors==1 && locks==(cleanup_checks?2u:1u) &&
            cpu.gpr[31]==(cleanup_checks?0x08a2902cu:0x08a28ea4u),"constructor/cleanup lock caller");}
        if(pc==0x089312ec){++allocations;require(constructors==1 && locks==1 && allocations==1 && cpu.gpr[4]==16 &&
            cpu.gpr[5]==0 && cpu.gpr[6]==0 && cpu.gpr[31]==0x08a28ec8 && (rt.memory().load32(manager+20)&1),"real 16-byte allocation request");}
        if(pc==0x0893195c){++unlocks;require(allocations==1 && unlocks==(cleanup_checks?2u:1u) &&
            cpu.gpr[31]==(cleanup_checks?0x08a29044u:0x08a28edcu) && cpu.gpr[17]==(cleanup_checks?cleanup_checks->list:predicted_node) &&
            rt.memory().load32(manager+20)==flags,"allocation/cleanup unlock and mode restoration");}
        if(pc==0x08a2f908 || pc==0x08a2f900){
            const bool lock=pc==0x08a2f908;
            require(!service_cpu && constructors==1 && cpu.gpr[4]==0x08af3f08 && cpu.gpr[5]==1 &&
                cpu.gpr[31]==(lock?0x089319f8u:0x08931974u),"actual manager mutex service request");
            require(rt.memory().load32(0x08af3f08)==(lock?0u:1u) && rt.memory().load32(0x08af3f0c)==(lock?0u:0x109u),"uncontended mutex input");
            if(lock)require(cpu.gpr[6]==0,"no mutex timeout");
            service_cpu=cpu;const auto bytes=rt.memory().bytes();service_ram.assign(bytes.begin(),bytes.end());
            auto put=[&](unsigned address,unsigned value){std::memcpy(service_ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
            put(0x08af3f08,lock?1:0);put(0x08af3f0c,lock?0x109:0);
        }
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        if(next_object_checks){next_object_checks->observe_import(rt,cpu);return;}
        if(collection_update_checks && collection_update_checks->pending){collection_update_checks->observe_import(rt,cpu);return;}
        require(service_cpu.has_value(),"unexpected additional import");auto expected=*service_cpu;expected.set_gpr(2,0);
        require(ThreadServices::same_context(cpu,expected) &&
            std::equal(service_ram.begin(),service_ram.end(),rt.memory().bytes().begin()),"mutex service exact CPU/RAM");
        if(cpu.pc==0x08a2f908)++service_locks;
        else{require(cpu.pc==0x08a2f900,"unexpected mutex import PC");++service_unlocks;}
        service_cpu.reset();service_ram.clear();
    }
    void verify_allocation(psprecomp::Runtime &rt){
        require(constructors==1 && allocations==1 && locks==1 && unlocks==1 && service_locks==1 && service_unlocks==1 && !service_cpu,"native allocation and service chain counts");
        const auto after=inspect_manager(rt,manager,size);
        require(after.blocks.size()==heap.blocks.size()+1 && after.used==heap.used+16 && after.free+32==heap.free,"16-byte allocation plus split-header accounting");
        require(std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &block){return block.used && block.header+16==predicted_node && block.size==16;}),"new owned sentinel payload");
        auto &mem=rt.memory();const auto list=entry.gpr[4];
        require(mem.load8(list)==0 && mem.load32(list+4)==0 && mem.load32(list+8)==predicted_node && mem.load32(list+12)==0 &&
            mem.load32(predicted_node)==0 && mem.load8(predicted_node+8)==0,"zero-count list and sentinel links");
        require(mem.load32(manager+20)==flags,"restored allocation mode");
        const auto above_list=list+16-psprecomp::GuestMemory::kPhysicalBase;
        const auto stack_end=stack+stack_size-psprecomp::GuestMemory::kPhysicalBase;
        require(above_list<=stack_end && stack_end<=before.size() &&
            std::equal(before.begin()+above_list,before.begin()+stack_end,mem.bytes().begin()+above_list),"caller stack and saved reconciliation registers preserved");
        for(const auto &block:heap.blocks)if(block.used){
            require(std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &next){return next.used && next.header==block.header && next.size==block.size;}),"old allocation identity");
            const auto offset=block.header+16-psprecomp::GuestMemory::kPhysicalBase;
            require(std::equal(before.begin()+offset,before.begin()+offset+block.size,mem.bytes().begin()+offset),"old live payload preservation");
        }
        auto allowed=[&](std::uint32_t address){
            if((address>=stack && address<stack+stack_size) || (address>=manager && address<manager+64) ||
               (address>=predicted_node && address<predicted_node+16))return true;
            return std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &block){return address>=block.header && address<block.header+16;});
        };
        for(std::size_t i=0;i<before.size();++i)if(before[i]!=mem.bytes()[i])require(allowed(static_cast<std::uint32_t>(i)+psprecomp::GuestMemory::kPhysicalBase),"write outside heap metadata/new sentinel/owned stack");
        auto abi=entry;const auto &cpu=rt.cpu();
        for(unsigned r=1;r<=15;++r)abi.set_gpr(r,cpu.gpr[r]);
        for(unsigned r:{24u,25u})abi.set_gpr(r,cpu.gpr[r]);
        abi.hi=cpu.hi;abi.lo=cpu.lo;
        abi.set_gpr(16,container);abi.set_gpr(19,0x08ad0000);abi.set_gpr(20,1);abi.set_gpr(21,0x08ad0000);
        abi.set_gpr(31,0x08926d74);abi.pc=0x08a2b480;
        require(ThreadServices::same_context(cpu,abi) && cpu.gpr[2]==list && cpu.gpr[4]==container,"allocator caller ABI, preserved FPU/VFPU and next arguments");
        std::cout<<"Native temporary list allocated sentinel "<<std::hex<<predicted_node<<"; heap accounting, old live payloads, write bounds and caller ABI passed\n";
    }
    const char *expected_stop(psprecomp::Runtime &rt) const {
        if(rt.has_function(0x08a0e960)){require(next_object_checks && next_object_checks->ge_checks,"GE checkpoint entered");return next_object_checks->ge_checks->expected_stop();}
        if(rt.has_function(0x0891ea0c))return "No recompiled function registered at 0x08A0E960";
        if(rt.has_function(0x0891ead0))return "No recompiled function registered at 0x0891EA0C";
        if(rt.has_function(0x08a2beb8))return "No recompiled function registered at 0x0891EAD0";
        if(rt.has_function(0x08a2c680))return "No recompiled function registered at 0x08A2BEB8";
        if(rt.has_function(0x08a2c230))return "No recompiled function registered at 0x08A2BEA0";
        if(rt.has_function(0x08a2bed0))return "No recompiled function registered at 0x08A2C230";
        if(rt.has_function(0x08927e20))return "No recompiled function registered at 0x08A2BED0";
        if(rt.has_function(0x08927a00))return "No recompiled function registered at 0x08927E20";
        if(rt.has_function(0x08a2b6b4))return "No recompiled function registered at 0x08927A00";
        if(rt.has_function(0x08931530))return "No recompiled function registered at 0x08A2B6B4";
        if(rt.has_function(0x08a2b368))return "No recompiled function registered at 0x08A28FBC";
        return rt.has_function(0x08a2b480)?"No recompiled function registered at 0x08A2B368":"No recompiled function registered at 0x08A2B480";
    }
    void verify(psprecomp::Runtime &rt){
        if(rt.has_function(0x08931530))require(container_passes==(rt.has_function(0x08a2b6b4)?3u:2u) && cleanup_checks && locks==2 && unlocks==2 && service_locks==2 && service_unlocks==2 && !service_cpu,"complete allocation/free mutex chain");
        if(next_object_checks)next_object_checks->verify(rt);
        else if(collection_update_checks)collection_update_checks->verify(rt);
        else if(rt.has_function(0x08a2b480)){require(bool(container_checks),"checked container entry");container_checks->verify(rt);}
        else verify_allocation(rt);
    }
    void verify_release(psprecomp::Runtime &rt){
        require(cleanup_checks && allocations==1 && locks==2 && unlocks==2 && service_locks==2 && service_unlocks==2 && !service_cpu,"release chain counts");
        const auto after=inspect_manager(rt,manager,size);
        require(after.used==heap.used && after.free==heap.free && after.blocks.size()==heap.blocks.size(),"restored heap totals and block count");
        for(std::size_t i=0;i<heap.blocks.size();++i)require(after.blocks[i].header==heap.blocks[i].header && after.blocks[i].size==heap.blocks[i].size && after.blocks[i].used==heap.blocks[i].used,"restored complete heap partition");
        auto &mem=rt.memory();const auto base=psprecomp::GuestMemory::kPhysicalBase;
        const auto manager_offset=manager-base;
        require(std::equal(before.begin()+manager_offset,before.begin()+manager_offset+64,mem.bytes().begin()+manager_offset),"restored manager header bytes");
        for(const auto &block:heap.blocks){const auto at=block.header-base;
            require(std::equal(before.begin()+at,before.begin()+at+16,mem.bytes().begin()+at),"restored original block header bytes");}
        require(!mem.load32(entry.gpr[4]+8) && mem.load32(manager+20)==flags,"cleared sentinel link and allocation mode");
        for(const auto &block:heap.blocks)if(block.used){const auto at=block.header+16-base;
            require(std::equal(before.begin()+at,before.begin()+at+block.size,mem.bytes().begin()+at),"old live payload after free");}
        const auto upper=entry.gpr[4]+16-base,end=stack+stack_size-base;
        require(upper<=end && end<=before.size() && std::equal(before.begin()+upper,before.begin()+end,mem.bytes().begin()+upper),"caller stack above temporary list after cleanup");
        auto allowed=[&](unsigned address){
            if((address>=stack && address<stack+stack_size) || (address>=manager && address<manager+64) ||
               (address>=predicted_node && address<predicted_node+32))return true;
            return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &block){return address>=block.header && address<block.header+16;});
        };
        for(std::size_t i=0;i<before.size();++i)if(before[i]!=mem.bytes()[i])require(allowed(static_cast<unsigned>(i)+base),"cleanup write outside metadata/released sentinel and split header/owned stack");
        std::cout<<"Native sentinel release restored the complete pre-allocation heap partition; old payloads, upper stack and write bounds passed\n";
    }
};
}
