#pragma once
#include "psprecomp/runtime.hpp"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>

namespace ff4 {
struct ManagerBlock { std::uint32_t header,size; bool used; };
struct ManagerSnapshot {
    std::vector<ManagerBlock> blocks;
    std::uint32_t used=0,free=0;
};
// Check the game's used/free lists as one complete partition of its manager.
// Traversal is bounded and validates addresses before following guest pointers.
inline ManagerSnapshot inspect_manager(psprecomp::Runtime &rt,std::uint32_t base,std::uint32_t size) {
    auto fail=[] { throw std::runtime_error("Game manager list/accounting invariant failed"); };
    if (!rt.memory().contains(base,size) || size<0x40) fail();
    ManagerSnapshot result;
    const std::uint64_t end=static_cast<std::uint64_t>(base)+size;
    std::set<std::uint32_t> visited;
    for (bool used:{true,false}) {
        const auto sentinel=base+(used?0x20:0x30);
        auto previous=sentinel,next=rt.memory().load32(sentinel+4);
        while (next) {
            if (visited.size()>=10000 || !visited.insert(next).second || (next&15) ||
                next<base+0x40 || static_cast<std::uint64_t>(next)+16>end) fail();
            auto &mem=rt.memory(); const auto length=mem.load32(next+12);
            if (mem.load32(next)!=previous || mem.load32(next+8)!=next+16 ||
                (length&15) || static_cast<std::uint64_t>(next)+16+length>end) fail();
            result.blocks.push_back({next,length,used});
            (used?result.used:result.free)+=length;
            previous=next; next=mem.load32(next+4);
        }
    }
    std::sort(result.blocks.begin(),result.blocks.end(),[](const auto &a,const auto &b){return a.header<b.header;});
    std::uint64_t cursor=base+0x40;
    for (const auto &b:result.blocks) {
        if (b.header!=cursor) fail(); // catches gaps and overlap across BOTH lists
        cursor+=16ull+b.size;
    }
    auto &mem=rt.memory();
    if (cursor!=end || result.used!=mem.load32(base+8) || result.free!=mem.load32(base+12) ||
        result.blocks.size()!=mem.load32(base+16)) fail();
    return result;
}

inline void check_startup_objects(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t size,
                                  std::size_t expected_blocks=12,std::uint32_t expected_used=432) {
    const auto heap=inspect_manager(rt,manager,size);
    auto &mem=rt.memory();
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length<=b.size;
        });
    };
    auto check=[](bool b) { if (!b) throw std::runtime_error("Startup object graph check failed"); };
    const auto root=mem.load32(0x08ac9670); check(allocated(root,12));
    const auto object=mem.load32(root),mutex=mem.load32(root+4);
    check(allocated(object,60) && allocated(mutex,56) && mem.load32(root+8)==0);
    for (auto offset:{0x30u,0x34u}) {
        const auto pool_object=mem.load32(object+offset); check(allocated(pool_object,16));
        const auto descriptor=mem.load32(pool_object+12); check(allocated(descriptor,20));
        const auto data=mem.load32(descriptor),bitmap=mem.load32(descriptor+8);
        check(allocated(data,68) && allocated(bitmap,4));
        check(mem.load32(descriptor+4)==64 && mem.load32(descriptor+12)==16 &&
            mem.load32(descriptor+16)==4 && mem.load32(bitmap)==1 &&
            mem.load32(pool_object+8)==data && mem.load32(data)==0 && mem.load8(data+8)==0);
    }
    check(mem.load8(object+0x2c)==1 && mem.load32(mutex)==2 && mem.load32(mutex+4)==0xffffffff &&
        mem.load32(mutex+8)==0 && mem.load32(mutex+12)==0 && mem.load32(mutex+20)==mutex+24);
    check(mem.load32(mutex+24)==0 && mem.load32(mutex+28)==0 &&
        mem.load32(mutex+32)==0x300 && mem.load32(mutex+40)==0x2001);
    check(heap.blocks.size()==expected_blocks && heap.used==expected_used);
    std::cout << std::dec << "Startup objects/pools and complete manager list/accounting checks passed ("
              << heap.blocks.size() << " blocks, " << heap.used << " used bytes)\n";
}

inline void check_device_setup(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t size,
                               std::uint32_t device_object,std::uint32_t callback_id,bool completed=false) {
    const auto heap=inspect_manager(rt,manager,size);
    auto &mem=rt.memory();
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length<=b.size;
        });
    };
    const auto sample_buffer=mem.load32(0x08ac968c),root=mem.load32(0x08ac9720);
    if (mem.load32(0x08ac9688)!=8 || !allocated(sample_buffer,128) ||
        !allocated(root,128) || !allocated(device_object,300) ||
        root==sample_buffer || root==device_object || sample_buffer==device_object ||
        mem.load32(0x08ac9730)!=0 || (callback_id && mem.load32(device_object)!=callback_id))
        throw std::runtime_error("Buffer/device construction state mismatch");
    if (completed) {
        const auto mutex=mem.load32(root+32);
        if (!allocated(mutex,56) || mem.load32(root)!=device_object || mem.load32(root+28)!=root+8 ||
            mem.load32(mutex)!=2 || mem.load32(mutex+4)!=0xffffffff || mem.load32(mutex+8)!=0 ||
            mem.load32(mutex+20)!=mutex+24 || mem.load32(mutex+40)!=0x2002 ||
            mem.load8(device_object+0x10a)!=1 || mem.load32(device_object+0x114)!=0xffffffff ||
            mem.load8(device_object+0x118)!=1)
            throw std::runtime_error("Completed Memory Stick object links/defaults mismatch");
        for (unsigned i=0;i<32;++i) {
            const auto expected=i==0?device_object:(i==7?root+8:(i==8?mutex:0));
            if (mem.load32(root+4*i)!=expected) throw std::runtime_error("Device root initialization mismatch");
        }
        for (unsigned i=0;i<16;++i)
            if (mem.load8(device_object+0x119+i)!=0) throw std::runtime_error("Device child initialization mismatch");
        std::cout << "Eight-entry buffer and completed Memory Stick object checks passed\n";
        return;
    }
    // The root was explicitly zero-filled. It has no child links until the
    // still-running constructor returns; checking this avoids claiming completion.
    for (unsigned i=0;i<128;++i)
        if (mem.load8(root+i)!=0) throw std::runtime_error("Partially constructed device root changed");
    std::cout << "Eight-entry buffer and partial device object allocation checks passed\n";
}

// Synthetic calls after the boot checkpoint only. Never resume boot afterward.
inline void check_recompiled_manager(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t size) {
    const auto saved=rt.cpu();
    const auto before=inspect_manager(rt,manager,size);
    const auto original_flags=rt.memory().load32(manager+20);
    const auto free_block=std::find_if(before.blocks.begin(),before.blocks.end(),[](const auto &b){return !b.used;});
    if (free_block==before.blocks.end() ||
        std::count_if(before.blocks.begin(),before.blocks.end(),[](const auto &b){return !b.used;})!=1 ||
        free_block->size<128+256+32)
        throw std::runtime_error("Manager split test requires one sufficiently large free block");
    std::vector<std::pair<std::uint32_t,std::vector<std::uint8_t>>> live;
    for (const auto &b:before.blocks) if (b.used) {
        std::vector<std::uint8_t> bytes(b.size); rt.memory().copy_out(b.header+16,bytes);
        live.emplace_back(b.header+16,std::move(bytes));
    }
    rt.register_function(0x09ff1000,
        [](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &) { runtime.stop("manager test returned"); },
        "manager_test_return");
    auto call=[&](std::uint32_t entry,std::uint32_t argument) {
        rt.cpu()={}; auto &cpu=rt.cpu(); cpu.gpr[4]=argument;
        cpu.gpr[2]=0xfeed;
        cpu.gpr[28]=saved.gpr[28]; cpu.gpr[26]=saved.gpr[26];
        cpu.gpr[29]=0x09ff0000; cpu.gpr[31]=0x09ff1000;
        for (unsigned i=16;i<=23;++i) cpu.gpr[i]=0x12340000+i;
        rt.run(entry,20000);
        if (rt.stop_reason()!="manager test returned" || cpu.gpr[29]!=0x09ff0000)
            throw std::runtime_error("Recompiled manager call failed: "+rt.stop_reason());
        for (unsigned i=16;i<=23;++i)
            if (cpu.gpr[i]!=0x12340000+i) throw std::runtime_error("Manager callee-saved register changed");
        return cpu.gpr[2];
    };
    // This setter is void; it preserves v0 rather than returning the old mode.
    if (call(0x0893109c,0)!=0xfeed || rt.memory().load32(manager+20)!=(original_flags&~1u))
        throw std::runtime_error("Manager allocation mode clear failed");
    const auto high=call(0x089312ec,128);
    const auto intermediate=inspect_manager(rt,manager,size);
    if (high!=free_block->header+16+free_block->size-128 ||
        !std::any_of(intermediate.blocks.begin(),intermediate.blocks.end(),[&](const auto &b) {
        return b.used && b.header+16==high && b.size==128;
    })) throw std::runtime_error("Manager allocation pointer invalid");
    for (unsigned i=0;i<128;++i) rt.memory().store8(high+i,0x5a);
    if (call(0x0893109c,1)!=0xfeed || rt.memory().load32(manager+20)!=(original_flags|1u))
        throw std::runtime_error("Manager allocation mode set failed");
    const auto low=call(0x089312ec,256);
    const auto after=inspect_manager(rt,manager,size);
    if (low!=free_block->header+16 ||
        !std::any_of(after.blocks.begin(),after.blocks.end(),[&](const auto &b) {
            return b.used && b.header+16==low && b.size==256;
        }) || (high&15) || (low&15) || high<manager+0x40 || low<manager+0x40 ||
        static_cast<std::uint64_t>(high)+128>static_cast<std::uint64_t>(manager)+size ||
        static_cast<std::uint64_t>(low)+256>static_cast<std::uint64_t>(manager)+size ||
        !(low+256<=high || high+128<=low) || after.used!=before.used+384 ||
        after.blocks.size()!=before.blocks.size()+2)
        throw std::runtime_error("Manager split/allocation invariant failed");
    for (unsigned i=0;i<128;++i)
        if (rt.memory().load8(high+i)!=0x5a) throw std::runtime_error("Manager allocation data corrupted");
    for (const auto &[address,expected]:live) {
        std::vector<std::uint8_t> actual(expected.size()); rt.memory().copy_out(address,actual);
        if (actual!=expected) throw std::runtime_error("Live startup object corrupted by manager allocation");
    }
    if (call(0x0893109c,original_flags&1)!=0xfeed || rt.memory().load32(manager+20)!=original_flags)
        throw std::runtime_error("Manager mode restore failed");
    rt.cpu()=saved;
    std::cout << "Recompiled manager front/back splits, accounting, live-data and register checks passed\n";
}
}
