#pragma once
#include "callback-services.hpp"

namespace ff4 {
// Explicit virtual device profile, with no filesystem or host card access.
// Supports only FAT insert/eject callback registration, not general devctl.
struct MemoryStickServices {
    CallbackServices &callbacks;
    bool inserted,fat_ready;
    std::vector<std::uint32_t> registrations;
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("IoFileMgrForUser",0x54f5fb11,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                constexpr char device[]="fatms0:";
                const auto name=ctx.gpr[4],command=ctx.gpr[5],input=ctx.gpr[6],length=ctx.gpr[7];
                if (!rt.memory().contains(name,sizeof(device))) {
                    rt.stop("Unsupported devctl device name address"); return;
                }
                for (unsigned i=0;i<sizeof(device);++i) {
                    if (rt.memory().load8(name+i)!=static_cast<std::uint8_t>(device[i])) {
                        rt.stop("Unsupported devctl device"); return;
                    }
                }
                if (command!=0x02415821 || ctx.gpr[8] || ctx.gpr[9]) {
                    rt.stop("Unsupported Memory Stick devctl command/output"); return;
                }
                if (length<4 || !rt.memory().contains(input,length)) {
                    ctx.set_gpr(2,0x80010016); return;
                }
                const auto id=rt.memory().load32(input);
                if (!callbacks.objects.contains(id) || registrations.size()>=32) {
                    ctx.set_gpr(2,0x80010016); return;
                }
                // Keep duplicate registrations, as the inspected reference does.
                // Refused notification must not leave a successful registration.
                registrations.push_back(id);
                if (inserted && !callbacks.queue_notification(rt,id,fat_ready?1:0)) {
                    registrations.pop_back(); return;
                }
                ctx.set_gpr(2,0);
            });
    }
};
}
