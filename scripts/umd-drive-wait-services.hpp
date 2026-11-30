#pragma once
#include "umd-activation-services.hpp"
#include <memory>
namespace ff4 {
// Only the observed unsatisfied non-CB readable wait. No wake/completion path.
struct UmdDriveWaitServices {
    struct State {
        std::shared_ptr<UmdActivationServices::State> activation;
        unsigned blocked=0;
    };
    std::shared_ptr<State> state;
    unsigned &blocked;
    explicit UmdDriveWaitServices(UmdActivationServices &act)
        : state(std::make_shared<State>(State{act.state,0})), blocked(state->blocked) {}
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("sceUmdUser",0x8ef08fce,[owned=state](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
            const auto mask=cpu.gpr[4];
            if (!(mask&0x3b)) { cpu.set_gpr(2,0x80010016); return; }
            if (mask!=0x20) { rt.stop("UMD drive wait mask/state unimplemented"); return; }
            auto &activation=*owned->activation;
            auto &threads=activation.threads;
            const auto owner=threads.current_id();
            if (!owner || !threads.threads.at(*owner).started ||
                psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner) ||
                activation.activated || !activation.activation_deadline ||
                *activation.activation_deadline<=threads.virtual_us || owned->blocked>=64) {
                rt.stop("Unsupported UMD drive wait owner/activation/deadline/capacity"); return;
            }
            try {
                if (!activation.media_present || !activation.media_present()) { rt.stop("UMD drive wait requires a verified image"); return; }
            } catch (const std::exception &error) { rt.stop(error.what()); return; }
            // Non-CB: pending owner notifications are deliberately untouched.
            if (threads.request_wait(rt,cpu,ThreadServices::WaitKind::umd,mask)) ++owned->blocked;
        });
    }
};
}
