// Standalone FF4-Recomp profile installer.
#pragma once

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
};

// Installs the cooperative PSP kernel and all verified fail-closed HLE
// services into `runtime`. Returns the number of bound HLE imports.
std::size_t install_profile(psprecomp::Runtime &runtime, std::uint32_t gp, std::uint32_t image_end,
                            const ProfileOptions &options);

} // namespace ff4_runner
