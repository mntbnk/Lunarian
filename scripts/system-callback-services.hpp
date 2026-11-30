#pragma once
#include "callback-services.hpp"
#include "version-services.hpp"
#include <array>

namespace ff4 {
// Registration and initial power notification only. No HOME, suspend/resume,
// shutdown, battery polling, callback delivery or power timing is implemented.
struct SystemCallbackServices {
    CallbackServices &callbacks;
    VersionServices &versions;
    bool ac_power,battery_exists;
    std::uint32_t battery_percent;
    std::optional<std::uint32_t> exit_id;
    std::array<std::uint32_t,16> power_slots{};
    unsigned exit_registrations=0,power_registrations=0;
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("LoadExecForUser",0x4ac57943,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto id=ctx.gpr[4];
                if (!callbacks.objects.contains(id)) {
                    if (!versions.sdk) { rt.stop("Invalid exit callback requires known SDK version"); return; }
                    ctx.set_gpr(2,*versions.sdk>=0x03090500?0x800200d2u:0u); return;
                }
                exit_id=id; ++exit_registrations; ctx.set_gpr(2,0);
            });
        rt.register_hle("scePower",0x04b7766e,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto request=ctx.gpr[4],id=ctx.gpr[5];
                const bool automatic=request==0xffffffff;
                if (!automatic && request>=32) { ctx.set_gpr(2,0x80000102); return; }
                if (!automatic && request>=16) { ctx.set_gpr(2,0x80000023); return; }
                if (!id) { ctx.set_gpr(2,0x80000100); return; }
                // The reference has a TODO for nonzero invalid IDs. Stop rather
                // than inventing firmware behavior or storing a dangling slot.
                if (!callbacks.objects.contains(id)) { rt.stop("Unverified power callback ID"); return; }
                std::uint32_t slot=request;
                if (automatic) {
                    slot=0;
                    while (slot<power_slots.size() && power_slots[slot]) ++slot;
                    if (slot==power_slots.size()) { ctx.set_gpr(2,0x80000022); return; }
                } else if (power_slots[slot]) { ctx.set_gpr(2,0x80000020); return; }
                if (battery_percent>100) { rt.stop("Unsupported virtual battery percentage"); return; }
                const auto status=(ac_power?0x1000u:0u)|(battery_exists?(0x80u|battery_percent):0u);
                if (!callbacks.queue_notification(rt,id,status)) return;
                power_slots[slot]=id; ++power_registrations;
                ctx.set_gpr(2,automatic?slot:0);
            });
    }
};
}
