#pragma once
#include "psprecomp/runtime.hpp"
namespace ff4 {
// Only replacement prohibition. Permit, eject and swap remain unbound.
struct UmdReplacementServices {
    bool permitted=false;
    unsigned calls=0,transitions=0;
    bool replacement_allowed() const { return permitted; }
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("sceUmdUser",0x87533940,[this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            if (calls>=4096) { rt.stop("UMD replacement policy trace capacity exhausted"); return; }
            ++calls;
            if (permitted) { permitted=false; ++transitions; }
            cpu.set_gpr(2,0);
        });
    }
};
}
