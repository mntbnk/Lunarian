#pragma once
#include "locked-iso.hpp"
#include "psprecomp/runtime.hpp"
#include <memory>
namespace ff4 {
struct UmdMediumServices {
    struct State {
        const LockedIso *image=nullptr; // null is an explicitly empty drive, not a failed mount
        std::shared_ptr<const LockedIso> owned_image{};
        unsigned queries=0;
    };
    std::shared_ptr<State> state;
    unsigned &queries;
    explicit UmdMediumServices(const LockedIso *img)
        : state(std::make_shared<State>(State{img,{},0})), queries(state->queries) {}
    explicit UmdMediumServices(std::shared_ptr<const LockedIso> img)
        : state(std::make_shared<State>(State{img.get(),std::move(img),0})), queries(state->queries) {}
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("sceUmdUser",0x46ebb729,[owned=state](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            if (owned->queries>=64) { rt.stop("Diagnostic UMD medium query capacity exhausted"); return; }
            bool inserted=false;
            try { inserted=owned->image && owned->image->present(); }
            catch (const std::exception &error) { rt.stop(error.what()); return; }
            ++owned->queries; cpu.set_gpr(2,inserted?1:0);
        });
    }
};
}
