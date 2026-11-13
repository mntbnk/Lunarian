#pragma once
#include "callback-services.hpp"
#include <optional>
namespace ff4 {
// Registration only: no disc presence, activation, reads, notifications or waits.
struct UmdCallbackServices {
    const CallbackServices &callbacks;
    std::optional<std::uint32_t> drive_callback;
    std::vector<std::uint32_t> registrations;
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("sceUmdUser",0xaee7404d,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
                const auto id=cpu.gpr[4];
                if (!callbacks.objects.contains(id)) { cpu.set_gpr(2,0x80010016); return; }
                if (registrations.size()>=64) { rt.stop("Diagnostic UMD callback registration capacity exhausted"); return; }
                registrations.push_back(id); drive_callback=id; cpu.set_gpr(2,0);
            });
    }
};
}
