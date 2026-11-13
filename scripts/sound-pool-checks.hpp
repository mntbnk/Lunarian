#pragma once
#include "manager-checks.hpp"

namespace ff4 {
inline void check_sound_pools(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t size) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native sound pool checkpoint mismatch"); };
    const auto heap=inspect_manager(rt,manager,size);
    auto &mem=rt.memory(); std::set<std::uint32_t> owned;
    auto allocation=[&](std::uint32_t pointer,std::uint32_t length) {
        check(owned.insert(pointer).second && std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length==b.size;
        }));
    };
    const auto state=mem.load32(0x08ac9d88); allocation(state,48);
    check(mem.load32(state)==state+8 && mem.load32(state+4)==state+20);
    for (unsigned i=8;i<37;++i) check(mem.load8(state+i)==0);
    auto pool=[&](std::uint32_t descriptor,std::uint32_t stride,std::uint32_t count,unsigned taken) {
        allocation(descriptor,32);
        const auto data=mem.load32(descriptor),bitmap=mem.load32(descriptor+8),words=count/32+1;
        allocation(data,(stride*count+4+15)&~15u); allocation(bitmap,(words*4+15)&~15u);
        check(mem.load32(descriptor+4)==stride*count && mem.load32(descriptor+12)==stride &&
              mem.load32(descriptor+16)==count);
        for (unsigned i=0;i<words;++i) check(mem.load32(bitmap+4*i)==(i==0?((1u<<taken)-1):0u));
        return data;
    };
    auto container=[&](std::uint32_t global,std::uint32_t count) {
        const auto object=mem.load32(global); allocation(object,32);
        const auto data=pool(mem.load32(object+16),16,count,2);
        check(mem.load32(object)==data && mem.load32(object+4)==data+16 &&
              mem.load32(object+8)==0 && mem.load8(object+12)==0);
        for (unsigned i=0;i<2;++i) {
            const auto node=data+16*i;
            check(mem.load32(node)==0 && mem.load32(node+4)==0xffffffff &&
                  mem.load32(node+8)==0 && mem.load32(node+12)==0);
        }
    };
    container(0x08ac9d8c,64);
    pool(mem.load32(0x08ac9d90),72,64,0);
    container(0x08ac9d94,128);
    pool(mem.load32(0x08ac9da0),4,448,0);
    const auto root=mem.load32(0x08ac9da8); allocation(root,16);
    pool(mem.load32(root+4),64,64,0);
    const auto object=mem.load32(root); allocation(object,48);
    check(mem.load32(object+12)==33 && mem.load32(object+32)==0x08af3370);
    for (auto offset:{0u,4u,8u,16u,20u,36u,40u,44u}) check(mem.load32(object+offset)==0);
    check(owned.size()==20 && heap.blocks.size()==80 && heap.used==55216);
    std::cout << "Native sound state, 64/128-node pools, 72-byte record pool, bitmaps and distinct allocations checks passed\n";
    std::cout << "Native 448x4 and 64x64 pools, root/object pointers, serial ID and vtable checks passed\n";
}
}
