#pragma once
#include "psprecomp/runtime.hpp"
namespace ff4 {
// One modeled CPU mask/context. Bounded GE finish delivery is owned by its
// separate dispatcher; this is not a general PSP interrupt controller.
struct InterruptServices {
    bool enabled=true;
    bool in_interrupt=false;
    unsigned suspends=0,resumes=0;
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("Kernel_Library",0x092968f4,
            [this](psprecomp::Runtime &,psprecomp::AllegrexContext &ctx) {
                const auto previous=enabled; enabled=false; ++suspends;
                ctx.set_gpr(2,previous?1:0);
            });
        rt.register_hle("Kernel_Library",0x5f10d406,
            [this](psprecomp::Runtime &,psprecomp::AllegrexContext &ctx) {
                enabled=(ctx.gpr[4]&1)!=0; ++resumes; // void: preserve v0
            });
    }
};
}
