#pragma once
#include "psprecomp/runtime.hpp"
#include <optional>

namespace ff4 {
// Per-process compatibility state; lifetime must exceed the bound runtime.
// Behavior reference and limitations are recorded in docs/services.md.
struct VersionServices {
    std::optional<std::uint32_t> sdk;
    std::optional<std::uint32_t> compiler;
    unsigned sdk_calls=0, compiler_calls=0;
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("SysMemUserForUser",0x1b4217bcu,
            [this](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
                sdk=ctx.gpr[4]; ++sdk_calls; ctx.set_gpr(2,0);
            });
        runtime.register_hle("SysMemUserForUser",0xf77d77cbu,
            [this](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
                compiler=ctx.gpr[4]; ++compiler_calls; ctx.set_gpr(2,0);
            });
    }
};
}
