// PSP GE texture decoder (swizzled/linear RGBA, CLUT4/8/16/32, DXT1/3/5).
// Adapted from Yakumo's MIT-licensed MHP3rd texture decoder
// (external/yakumo/profiles/mhp3rd/host/gpu/texture_decode.hpp, MIT License).
#pragma once

#include "psprecomp/guest_memory.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace ff4_runner::gpu {

enum class TextureFormat : std::uint8_t {
    Rgba5650 = 0,
    Rgba5551 = 1,
    Rgba4444 = 2,
    Rgba8888 = 3,
    Clut4 = 4,
    Clut8 = 5,
    Clut16 = 6,
    Clut32 = 7,
    Dxt1 = 8,
    Dxt3 = 9,
    Dxt5 = 10,
};

struct TextureState {
    bool enabled{false};
    std::uint32_t address{};
    std::uint32_t buffer_width{};
    std::uint16_t width{1u};
    std::uint16_t height{1u};
    TextureFormat format{TextureFormat::Rgba5650};
    bool swizzled{false};
    std::uint32_t clut_address{};
    std::uint32_t clut_format{}; // 0:5650 1:5551 2:4444 3:8888
    std::uint32_t clut_shift{};
    std::uint32_t clut_mask{0xFFu};
    std::uint32_t clut_offset{};
    std::uint32_t function{};     // TFX: 0=Modulate, 1=Decal, 2=Blend, 3=Replace, 4=Add
    bool alpha_from_texture{false}; // TCC
    bool color_double{false};       // CD (0xC9 bit 16: 2x RGB)
    std::uint32_t tex_env_color{}; // TEC (0xCA) 0x00BBGGRR
    std::uint32_t min_filter{};
    std::uint32_t mag_filter{};
    std::uint32_t wrap_s{}; // 0=Repeat, 1=Clamp
    std::uint32_t wrap_t{};
    float scale_u{1.0f};
    float scale_v{1.0f};
    float offset_u{0.0f};
    float offset_v{0.0f};
};

struct DecodedTexture {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint32_t> rgba; // packed 0xAABBGGRR
};

[[nodiscard]] std::uint32_t expand_5650(std::uint16_t value) noexcept;
[[nodiscard]] std::uint32_t expand_5551(std::uint16_t value) noexcept;
[[nodiscard]] std::uint32_t expand_4444(std::uint16_t value) noexcept;
[[nodiscard]] std::uint16_t pack_5650(std::uint32_t rgba) noexcept;
[[nodiscard]] std::uint16_t pack_5551(std::uint32_t rgba) noexcept;
[[nodiscard]] std::uint16_t pack_4444(std::uint32_t rgba) noexcept;

[[nodiscard]] inline bool is_clut_format(TextureFormat format) noexcept {
    return format == TextureFormat::Clut4 || format == TextureFormat::Clut8 ||
           format == TextureFormat::Clut16 || format == TextureFormat::Clut32;
}

// Fast 64-bit content hash over arbitrary host bytes (for CLUT / texture cache validation).
[[nodiscard]] std::uint64_t fast_hash_bytes(const std::uint8_t *data, std::size_t length) noexcept;

// Computes a fast 64-bit content hash of the raw level-0 texture bytes in guest memory.
// Returns 0 if the texture is out of bounds or has zero size.
[[nodiscard]] std::uint64_t hash_texture_bytes(const psprecomp::GuestMemory &memory,
                                               const TextureState &texture) noexcept;

// Decodes level-0 PSP texture into RGBA8 (0xAABBGGRR). Uses `clut_ram` (loaded
// by CLOAD) when non-empty, falling back to reading guest memory at clut_address.
[[nodiscard]] DecodedTexture decode_texture(const psprecomp::GuestMemory &memory,
                                            const TextureState &texture,
                                            const std::array<std::uint8_t, 2048> &clut_ram,
                                            std::uint32_t clut_ram_bytes);

// Decodes level-0 PSP texture directly into an existing DecodedTexture buffer to avoid reallocation.
void decode_texture_into(const psprecomp::GuestMemory &memory, const TextureState &texture,
                         const std::array<std::uint8_t, 2048> &clut_ram, std::uint32_t clut_ram_bytes,
                         DecodedTexture &out);

// Samples `decoded` using PSP wrap/filter rules at normalized [0,1] coords.
[[nodiscard]] std::uint32_t sample_texture(const DecodedTexture &decoded,
                                           const TextureState &texture,
                                           float u, float v) noexcept;

// Combines vertex color and sampled texel using PSP TFX/TCC/TEC rules.
[[nodiscard]] std::uint32_t apply_texture_function(std::uint32_t vertex_rgba,
                                                   std::uint32_t texel_rgba,
                                                   const TextureState &texture) noexcept;

} // namespace ff4_runner::gpu
