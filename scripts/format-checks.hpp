#pragma once
#include "psprecomp/runtime.hpp"
#include <iostream>
#include <stdexcept>
// Run only after the boot trace stops; do not resume that trace afterward.
inline void check_recompiled_format(psprecomp::Runtime &rt) {
    const auto saved=rt.cpu();
    constexpr std::uint32_t dest=0x09ff2000, format=0x09ff2400, text=0x09ff2800;
    rt.register_function(0x09ff1000,
        [](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &) { runtime.stop("format test returned"); },
        "format_test_return");
    auto put=[&](auto at,const std::string &s) {
        for (std::size_t i=0;i<=s.size();++i) rt.memory().store8(at+static_cast<std::uint32_t>(i),i<s.size()?s[i]:0);
    };
    auto test=[&](const std::string &fmt,const std::string &expected,std::uint32_t arg) {
        rt.memory().zero(dest,128); put(format,fmt); put(text,"native");
        rt.memory().store8(dest+64,0xa5);
        rt.cpu()={}; auto &cpu=rt.cpu();
        cpu.gpr[28]=saved.gpr[28]; cpu.gpr[26]=saved.gpr[26];
        cpu.gpr[29]=0x09ff0000; cpu.gpr[31]=0x09ff1000;
        cpu.gpr[4]=dest; cpu.gpr[5]=format; cpu.gpr[6]=arg;
        rt.run(0x089ff284,20000);
        if (rt.stop_reason()!="format test returned" || cpu.gpr[2]!=expected.size() ||
            rt.memory().read_c_string(dest,64)!=expected || rt.memory().load8(dest+64)!=0xa5)
            throw std::runtime_error("Recompiled format check failed: "+fmt+" stop="+rt.stop_reason());
    };
    test("","",0); test("literal","literal",0); test("%s","native",text);
    rt.cpu()=saved;
    std::cout << "Recompiled formatter empty/literal/string output and return checks passed\n";
}
