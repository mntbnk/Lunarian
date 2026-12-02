// Built-in Windows Imaging Component (WIC) in-memory PNG decoder and bilinear scaler.
// Used to display the user's own PSP_GAME/PIC1.PNG from their legally dumped ISO.
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace ff4_launcher {

struct RgbaImage {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint32_t> pixels; // 0xAABBGGRR

    [[nodiscard]] bool empty() const noexcept {
        return width == 0u || height == 0u ||
               pixels.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    }
};

[[nodiscard]] bool decode_png_rgba_wic(std::span<const std::uint8_t> png_bytes, RgbaImage &out);
[[nodiscard]] bool write_png_rgba_wic(const std::filesystem::path &path,
                                      const std::vector<std::uint32_t> &rgba, std::uint32_t width,
                                      std::uint32_t height);
[[nodiscard]] RgbaImage resize_rgba_bilinear(const RgbaImage &src, std::uint32_t dst_w,
                                             std::uint32_t dst_h);

} // namespace ff4_launcher
