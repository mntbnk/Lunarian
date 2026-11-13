#pragma once
#include "psprecomp/runtime.hpp"
#include <iostream>
#include <stdexcept>
// Exercise real generated malloc after the boot checkpoint; never resume it.
inline void check_recompiled_allocator(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t manager_size) {
    const auto saved=rt.cpu();
    rt.register_function(0x09ff1000,
        [](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &) { runtime.stop("allocator test returned"); },
        "allocator_test_return");
    auto allocate=[&](std::uint32_t size) {
        rt.cpu()={}; auto &cpu=rt.cpu(); cpu.gpr[4]=size;
        cpu.gpr[28]=saved.gpr[28]; cpu.gpr[26]=saved.gpr[26];
        cpu.gpr[29]=0x09ff0000; cpu.gpr[31]=0x09ff1000;
        rt.run(0x089ff4e0,20000);
        const auto base=cpu.gpr[2];
        if (rt.stop_reason()!="allocator test returned" || base<0x08b0a000 ||
            static_cast<std::uint64_t>(base)+size>0x09f0a000 || (base&15) || cpu.gpr[29]!=0x09ff0000)
            throw std::runtime_error("Recompiled allocator failed: "+rt.stop_reason());
        if (base<static_cast<std::uint64_t>(manager)+manager_size && manager<static_cast<std::uint64_t>(base)+size)
            throw std::runtime_error("Allocation overlaps game memory manager");
        return base;
    };
    const auto first=allocate(128);
    for (unsigned i=0;i<128;++i) rt.memory().store8(first+i,0x5a);
    const auto second=allocate(256);
    if (first<second+256 && second<first+128) throw std::runtime_error("Recompiled allocation overlap");
    for (unsigned i=0;i<128;++i)
        if (rt.memory().load8(first+i)!=0x5a) throw std::runtime_error("Allocation data corrupted");
    rt.cpu()=saved;
    std::cout << "Recompiled malloc alignment, bounds, distinct blocks and data-preservation checks passed\n";
}
