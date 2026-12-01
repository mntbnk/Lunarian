// Headless PSP VRAM framebuffer decoder and zero-dependency PNG capture.
#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace ff4_runner::gpu {

struct FramebufferDesc {
    std::uint32_t address{};
    std::uint32_t stride{512u};
    std::uint32_t format{3u}; // 0:5650 1:5551 2:4444 3:8888
    std::uint32_t width{480u};
    std::uint32_t height{272u};
};

struct FrameSummary {
    std::uint32_t non_black_pixels{};
    std::uint64_t fnv1a_hash{};
};

// Decodes a PSP framebuffer from guest VRAM into tightly packed top-down RGBA8
// (0xAABBGGRR, width * height elements), reusing `rgba` storage.
void decode_framebuffer_rgba_into(const psprecomp::GuestMemory &memory, const FramebufferDesc &desc,
                                  std::vector<std::uint32_t> &rgba);

[[nodiscard]] std::vector<std::uint32_t> decode_framebuffer_rgba(const psprecomp::GuestMemory &memory,
                                                                 const FramebufferDesc &desc);

// Summarizes decoded RGBA8 pixels (non-black RGB pixel count + FNV-1a hash).
[[nodiscard]] FrameSummary summarize_rgba(const std::vector<std::uint32_t> &rgba) noexcept;

// Writes tightly packed RGBA8 pixels as a valid uncompressed-DEFLATE PNG file.
bool write_png_rgba(const std::filesystem::path &path, const std::vector<std::uint32_t> &rgba,
                    std::uint32_t width, std::uint32_t height);

} // namespace ff4_runner::gpu
