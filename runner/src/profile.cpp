// Standalone FF4-Recomp profile installer implementation.
#include "profile.hpp"

#include "hle/hle_common.hpp"
#include "kernel/kernel.hpp"
#include "qol/gameplay_boosts.hpp"

namespace psprecomp {
void recomp_unit_0016(Runtime &, AllegrexContext &);
void recomp_unit_0036(Runtime &, AllegrexContext &);
void recomp_unit_0050(Runtime &, AllegrexContext &);
} // namespace psprecomp

namespace ff4_runner {

std::size_t install_profile(psprecomp::Runtime &runtime, std::uint32_t gp, std::uint32_t image_end,
                            const ProfileOptions &options) {
    system_state() = SystemState{};
    kernel().install(runtime, gp, image_end);
    if (options.trace_kernel) kernel().set_trace(true);

    HleRegistrar hle(runtime, options.trace_hle);
    declare_known_unimplemented_nids(hle);
    register_threadman(hle);
    register_sysmem(hle);
    register_io(hle, options.disc_image, options.memory_stick, options.trace_io);
    register_system(hle);
    register_utility(hle, options.memory_stick, options.media.windowed);
    register_media(hle, options.media);
    register_audio(hle, options.media.windowed);
    register_psmf(hle);

    if (options.media.windowed || qol::gameplay_boosts().any_active()) {
        qol::install_gameplay_boost_hooks(runtime, &psprecomp::recomp_unit_0050,
                                          &psprecomp::recomp_unit_0036,
                                          &psprecomp::recomp_unit_0016);
    }
    return hle.count();
}

void shutdown_profile() {
    shutdown_psmf();
    shutdown_audio();
    shutdown_media();
}

} // namespace ff4_runner
