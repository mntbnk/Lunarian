#pragma once
#include "psprecomp/runtime.hpp"
#include <memory>
namespace ff4 {
// Only replacement prohibition. Permit, eject and swap remain unbound.
struct UmdReplacementServices {
    struct State {
        bool permitted=false;
        unsigned calls=0,transitions=0;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    bool &permitted=state->permitted;
    unsigned &calls=state->calls;
    unsigned &transitions=state->transitions;
    bool replacement_allowed() const { return state->permitted; }
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("sceUmdUser",0x87533940,[owned=state](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            if (owned->calls>=4096) { rt.stop("UMD replacement policy trace capacity exhausted"); return; }
            ++owned->calls;
            if (owned->permitted) { owned->permitted=false; ++owned->transitions; }
            cpu.set_gpr(2,0);
        });
    }
};
}
