#pragma once
#include "locked-iso.hpp"
#include "psprecomp/runtime.hpp"
namespace ff4 {
struct UmdMediumServices {
    const LockedIso *image; // null is an explicitly empty drive, not a failed mount
    unsigned queries=0;
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("sceUmdUser",0x46ebb729,[this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            if (queries>=64) { rt.stop("Diagnostic UMD medium query capacity exhausted"); return; }
            bool inserted=false;
            try { inserted=image && image->present(); }
            catch (const std::exception &error) { rt.stop(error.what()); return; }
            ++queries; cpu.set_gpr(2,inserted?1:0);
        });
    }
};
}
