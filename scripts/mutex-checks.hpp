#pragma once
#include "psprecomp/runtime.hpp"
#include <iostream>
#include <stdexcept>
// These mutate the diagnostic runtime only after its boot checkpoint. Never
// resume that boot trace afterward. Both wrappers execute generated game code.
inline void check_recompiled_mutex(psprecomp::Runtime &rt,std::uint32_t expected_owner=0x100) {
    const auto saved=rt.cpu();
    rt.register_function(0x09ff1000,
        [](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &) { runtime.stop("mutex test returned"); },
        "mutex_test_return");
    auto call=[&](std::uint32_t entry) {
        rt.cpu()={}; auto &cpu=rt.cpu();
        cpu.gpr[28]=saved.gpr[28]; cpu.gpr[26]=saved.gpr[26];
        cpu.gpr[29]=0x09ff0000; cpu.gpr[31]=0x09ff1000;
        cpu.gpr[16]=0x12345678;
        rt.run(entry,1000);
        if (rt.stop_reason()!="mutex test returned" || cpu.gpr[2]!=0 ||
            cpu.gpr[29]!=0x09ff0000 || cpu.gpr[16]!=0x12345678)
            throw std::runtime_error("Recompiled mutex wrapper failed: "+rt.stop_reason());
    };
    auto state=[&](std::uint32_t count) {
        auto &mem=rt.memory();
        if (mem.load32(0x08af3f08)!=count || mem.load32(0x08af3f0c)!=(count?expected_owner:0u) ||
            mem.load32(0x08aca1e0)!=count)
            throw std::runtime_error("Recompiled mutex recursion/ownership state mismatch");
    };
    state(0);
    call(0x089319dc); state(1);
    call(0x089319dc); state(2);
    call(0x0893195c); state(1);
    call(0x0893195c); state(0);
    rt.cpu()=saved;
    std::cout << "Recompiled mutex nested lock/unlock, game counter, owner and preserved-register checks passed\n";
}
