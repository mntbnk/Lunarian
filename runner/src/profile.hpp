// Standalone FF4-Recomp profile installer.
#pragma once

#include "hle/hle_common.hpp"
#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <filesystem>

namespace ff4_runner {

struct ProfileOptions {
    std::filesystem::path disc_image;
    std::filesystem::path memory_stick;
    bool trace_hle{false};
    bool trace_kernel{false};
    bool trace_io{false};
    MediaOptions media{};
};

std::size_t install_profile(psprecomp::Runtime &runtime, std::uint32_t gp, std::uint32_t image_end,
                            const ProfileOptions &options);
void shutdown_profile();

} // namespace ff4_runner
