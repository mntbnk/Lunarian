#pragma once
#include "manager-checks.hpp"
#include "lwmutex-services.hpp"

namespace ff4 {
inline void check_sound_pools(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t size,
                              const LwMutexServices &mutexes) {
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
    const auto collection_root=mem.load32(0x08ac9d98); allocation(collection_root,16);
    const auto collection=mem.load32(collection_root); allocation(collection,32);
    for (unsigned i=0;i<3;++i) {
        const auto container=mem.load32(collection+4*i); allocation(container,16);
        const auto data=pool(mem.load32(container+12),16,32,1);
        check(mem.load8(container)==0 && mem.load32(container+4)==0 && mem.load32(container+8)==data &&
              mem.load32(data)==0 && mem.load8(data+8)==0);
    }
    const auto sync=mem.load32(collection+12); allocation(sync,64);
    check(mem.load32(sync)==2 && mem.load32(sync+4)==0xffffffff && mem.load32(sync+8)==0 &&
          mem.load32(sync+12)==0 && mem.load32(sync+16)==0x08a6f138 && mem.load32(sync+20)==sync+24 &&
          mutexes.objects.contains(0x2005));
    const auto &host_mutex=mutexes.objects.at(0x2005);
    check(host_mutex.address==sync+24 && host_mutex.attributes==0x300 &&
          host_mutex.name==mem.read_c_string(0x08a6f138,128).substr(0,31));
    for (auto offset:{24u,28u,36u,44u,48u,52u}) check(mem.load32(sync+offset)==0);
    check(mem.load32(sync+32)==0x300 && mem.load32(sync+40)==0x2005);
    pool(mem.load32(collection+16),12,32,0);
    pool(mem.load32(collection+20),8,32,0);
    check(mem.load8(collection+24)==0 && owned.size()==41 && heap.blocks.size()==101 && heap.used==57872);
    std::cout << "Native sound state, 64/128-node pools, 72-byte record pool, bitmaps and distinct allocations checks passed\n";
    std::cout << "Native 448x4 and 64x64 pools, root/object pointers, serial ID and vtable checks passed\n";
    std::cout << "Native collection graph, three single-sentinel pools, lightweight mutex and empty 12/8-byte record pools checks passed\n";
}
}
