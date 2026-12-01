// PSP GE texture decoder implementation.
// Adapted from Yakumo's MIT-licensed MHP3rd texture decoder
// (external/yakumo/profiles/mhp3rd/host/gpu/texture_decode.cpp, MIT License).
#include "texture_decode.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ff4_runner::gpu {
namespace {

std::uint32_t bits_per_texel(TextureFormat format) noexcept {
    switch (format) {
    case TextureFormat::Clut4: return 4u;
    case TextureFormat::Clut8: return 8u;
    case TextureFormat::Rgba5650:
    case TextureFormat::Rgba5551:
    case TextureFormat::Rgba4444:
    case TextureFormat::Clut16: return 16u;
    case TextureFormat::Rgba8888:
    case TextureFormat::Clut32: return 32u;
    default: return 0u;
    }
}

void unswizzle(std::vector<std::uint8_t> &data, std::uint32_t row_bytes, std::uint32_t rows) {
    if (row_bytes == 0u || rows == 0u || (row_bytes % 16u) != 0u || (rows % 8u) != 0u) return;
    const std::vector<std::uint8_t> source = data;
    const std::uint32_t block_columns = row_bytes / 16u;
    std::size_t offset = 0u;
    for (std::uint32_t block_row = 0; block_row < rows / 8u; ++block_row) {
        for (std::uint32_t block_column = 0; block_column < block_columns; ++block_column) {
            for (std::uint32_t row = 0; row < 8u; ++row) {
                const std::size_t dst = static_cast<std::size_t>(block_row * 8u + row) * row_bytes +
                                        static_cast<std::size_t>(block_column) * 16u;
                if (offset + 16u > source.size() || dst + 16u > data.size()) return;
                std::memcpy(data.data() + dst, source.data() + offset, 16u);
                offset += 16u;
            }
        }
    }
}

std::uint32_t lookup_clut(const psprecomp::GuestMemory &memory, const TextureState &tex,
                          const std::array<std::uint8_t, 2048> &clut_ram, std::uint32_t clut_ram_bytes,
                          std::uint32_t index) noexcept {
    const std::uint32_t entry = ((index >> tex.clut_shift) & tex.clut_mask) | (tex.clut_offset << 4u);
    const std::uint32_t bpe = tex.clut_format == 3u ? 4u : 2u;
    const std::uint32_t byte_off = entry * bpe;
    std::uint32_t raw = 0u;
    if (clut_ram_bytes >= byte_off + bpe && byte_off + bpe <= clut_ram.size()) {
        std::memcpy(&raw, clut_ram.data() + byte_off, bpe);
    } else if (tex.clut_address != 0u && memory.contains(tex.clut_address + byte_off, bpe)) {
        raw = bpe == 4u ? memory.load32(tex.clut_address + byte_off)
                        : memory.load16(tex.clut_address + byte_off);
    } else {
        return 0xFF000000u;
    }
    switch (tex.clut_format) {
    case 0u: return expand_5650(static_cast<std::uint16_t>(raw));
    case 1u: return expand_5551(static_cast<std::uint16_t>(raw));
    case 2u: return expand_4444(static_cast<std::uint16_t>(raw));
    default: return raw;
    }
}

std::uint32_t expand_dxt_565(std::uint16_t value) noexcept {
    const std::uint32_t r = ((value >> 11u) & 0x1Fu) * 255u / 31u;
    const std::uint32_t g = ((value >> 5u) & 0x3Fu) * 255u / 63u;
    const std::uint32_t b = (value & 0x1Fu) * 255u / 31u;
    return (b << 16u) | (g << 8u) | r;
}

void decode_dxt_block(const std::uint8_t *block, TextureFormat format, std::uint32_t *out,
                      std::uint32_t stride, std::uint32_t max_w, std::uint32_t max_h) noexcept {
    const std::uint8_t *indices = block;
    const std::uint8_t *alphas = block + 8u;
    const auto color0 = static_cast<std::uint16_t>(block[4] | (block[5] << 8u));
    const auto color1 = static_cast<std::uint16_t>(block[6] | (block[7] << 8u));
    std::array<std::uint32_t, 4> palette{};
    palette[0] = expand_dxt_565(color0);
    palette[1] = expand_dxt_565(color1);
    const auto lerp = [](std::uint32_t a, std::uint32_t b, std::uint32_t num, std::uint32_t den) {
        std::uint32_t res = 0u;
        for (std::uint32_t shift = 0u; shift < 24u; shift += 8u) {
            const std::uint32_t l = (a >> shift) & 0xFFu;
            const std::uint32_t r = (b >> shift) & 0xFFu;
            res |= ((l * (den - num) + r * num) / den) << shift;
        }
        return res;
    };
    const bool one_bit_alpha = format == TextureFormat::Dxt1 && color0 <= color1;
    palette[2] = one_bit_alpha ? lerp(palette[0], palette[1], 1u, 2u) : lerp(palette[0], palette[1], 1u, 3u);
    palette[3] = one_bit_alpha ? 0u : lerp(palette[0], palette[1], 2u, 3u);

    for (std::uint32_t row = 0u; row < 4u && row < max_h; ++row) {
        const std::uint8_t bits = indices[row];
        for (std::uint32_t col = 0u; col < 4u && col < max_w; ++col) {
            const std::uint32_t sel = (bits >> (col * 2u)) & 3u;
            std::uint32_t alpha = 0xFFu;
            if (format == TextureFormat::Dxt1) {
                if (one_bit_alpha && sel == 3u) alpha = 0u;
            } else if (format == TextureFormat::Dxt3) {
                const std::uint32_t ni = row * 4u + col;
                const std::uint8_t byte = alphas[ni / 2u];
                alpha = ((ni & 1u) != 0u ? (byte >> 4u) : (byte & 0xFu)) * 17u;
            } else {
                const std::uint32_t a0 = alphas[6];
                const std::uint32_t a1 = alphas[7];
                std::uint64_t codes = 0u;
                for (std::uint32_t i = 0u; i < 6u; ++i)
                    codes |= static_cast<std::uint64_t>(alphas[i]) << (i * 8u);
                const std::uint32_t code = static_cast<std::uint32_t>((codes >> ((row * 4u + col) * 3u)) & 7u);
                if (code == 0u) alpha = a0;
                else if (code == 1u) alpha = a1;
                else if (a0 > a1) alpha = ((8u - code) * a0 + (code - 1u) * a1) / 7u;
                else if (code < 6u) alpha = ((6u - code) * a0 + (code - 1u) * a1) / 5u;
                else alpha = code == 6u ? 0u : 255u;
            }
            out[row * stride + col] = (palette[sel] & 0x00FFFFFFu) | (alpha << 24u);
        }
    }
}

} // namespace

std::uint32_t expand_5650(std::uint16_t value) noexcept {
    const std::uint32_t r = (value & 0x1Fu) * 255u / 31u;
    const std::uint32_t g = ((value >> 5u) & 0x3Fu) * 255u / 63u;
    const std::uint32_t b = ((value >> 11u) & 0x1Fu) * 255u / 31u;
    return 0xFF000000u | (b << 16u) | (g << 8u) | r;
}

std::uint32_t expand_5551(std::uint16_t value) noexcept {
    const std::uint32_t r = (value & 0x1Fu) * 255u / 31u;
    const std::uint32_t g = ((value >> 5u) & 0x1Fu) * 255u / 31u;
    const std::uint32_t b = ((value >> 10u) & 0x1Fu) * 255u / 31u;
    const std::uint32_t a = ((value >> 15u) & 1u) * 255u;
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

std::uint32_t expand_4444(std::uint16_t value) noexcept {
    const std::uint32_t r = (value & 0xFu) * 17u;
    const std::uint32_t g = ((value >> 4u) & 0xFu) * 17u;
    const std::uint32_t b = ((value >> 8u) & 0xFu) * 17u;
    const std::uint32_t a = ((value >> 12u) & 0xFu) * 17u;
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

std::uint16_t pack_5650(std::uint32_t rgba) noexcept {
    const std::uint32_t r = (rgba & 0xFFu) >> 3u;
    const std::uint32_t g = ((rgba >> 8u) & 0xFFu) >> 2u;
    const std::uint32_t b = ((rgba >> 16u) & 0xFFu) >> 3u;
    return static_cast<std::uint16_t>(r | (g << 5u) | (b << 11u));
}

std::uint16_t pack_5551(std::uint32_t rgba) noexcept {
    const std::uint32_t r = (rgba & 0xFFu) >> 3u;
    const std::uint32_t g = ((rgba >> 8u) & 0xFFu) >> 3u;
    const std::uint32_t b = ((rgba >> 16u) & 0xFFu) >> 3u;
    const std::uint32_t a = ((rgba >> 24u) & 0xFFu) >= 0x80u ? 1u : 0u;
    return static_cast<std::uint16_t>(r | (g << 5u) | (b << 10u) | (a << 15u));
}

std::uint16_t pack_4444(std::uint32_t rgba) noexcept {
    const std::uint32_t r = (rgba & 0xFFu) >> 4u;
    const std::uint32_t g = ((rgba >> 8u) & 0xFFu) >> 4u;
    const std::uint32_t b = ((rgba >> 16u) & 0xFFu) >> 4u;
    const std::uint32_t a = ((rgba >> 24u) & 0xFFu) >> 4u;
    return static_cast<std::uint16_t>(r | (g << 4u) | (b << 8u) | (a << 12u));
}

DecodedTexture decode_texture(const psprecomp::GuestMemory &memory, const TextureState &texture,
                              const std::array<std::uint8_t, 2048> &clut_ram,
                              std::uint32_t clut_ram_bytes) {
    DecodedTexture out;
    out.width = std::clamp<std::uint32_t>(texture.width, 1u, 512u);
    out.height = std::clamp<std::uint32_t>(texture.height, 1u, 512u);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, 0xFFFFFFFFu);

    if (texture.address == 0u) return out;

    const std::uint32_t bpt = bits_per_texel(texture.format);
    if (bpt == 0u) {
        // DXT1/3/5 block-compressed textures
        const std::uint32_t block_bytes = texture.format == TextureFormat::Dxt1 ? 8u : 16u;
        const std::uint32_t stride_texels = std::max<std::uint32_t>(texture.buffer_width, out.width);
        const std::uint32_t stride_blocks = std::max<std::uint32_t>(1u, (stride_texels + 3u) / 4u);
        const std::uint32_t blocks_x = (out.width + 3u) / 4u;
        const std::uint32_t blocks_y = (out.height + 3u) / 4u;
        const std::size_t total_bytes = static_cast<std::size_t>(stride_blocks) * blocks_y * block_bytes;
        if (!memory.contains(texture.address, total_bytes)) return out;
        std::vector<std::uint8_t> raw(total_bytes);
        memory.copy_out(texture.address, raw);
        for (std::uint32_t by = 0u; by < blocks_y; ++by) {
            for (std::uint32_t bx = 0u; bx < blocks_x; ++bx) {
                const std::uint8_t *blk = raw.data() + (static_cast<std::size_t>(by) * stride_blocks + bx) * block_bytes;
                decode_dxt_block(blk, texture.format,
                                 out.rgba.data() + static_cast<std::size_t>(by * 4u) * out.width + bx * 4u,
                                 out.width, out.width - bx * 4u, out.height - by * 4u);
            }
        }
        return out;
    }

    const std::uint32_t stride_texels = texture.buffer_width != 0u ? texture.buffer_width : out.width;
    const std::uint32_t row_bytes = (stride_texels * bpt + 7u) / 8u;
    const std::uint32_t padded_rows = texture.swizzled ? ((out.height + 7u) & ~7u) : out.height;
    const std::size_t total_bytes = static_cast<std::size_t>(row_bytes) * padded_rows;
    if (total_bytes == 0u || !memory.contains(texture.address, total_bytes)) return out;

    std::vector<std::uint8_t> raw(total_bytes);
    memory.copy_out(texture.address, raw);
    if (texture.swizzled) unswizzle(raw, row_bytes, padded_rows);

    for (std::uint32_t y = 0u; y < out.height; ++y) {
        const std::uint8_t *row_ptr = raw.data() + static_cast<std::size_t>(y) * row_bytes;
        std::uint32_t *dst_row = out.rgba.data() + static_cast<std::size_t>(y) * out.width;
        for (std::uint32_t x = 0u; x < out.width; ++x) {
            switch (texture.format) {
            case TextureFormat::Rgba5650: {
                std::uint16_t v{};
                std::memcpy(&v, row_ptr + x * 2u, 2u);
                dst_row[x] = expand_5650(v);
                break;
            }
            case TextureFormat::Rgba5551: {
                std::uint16_t v{};
                std::memcpy(&v, row_ptr + x * 2u, 2u);
                dst_row[x] = expand_5551(v);
                break;
            }
            case TextureFormat::Rgba4444: {
                std::uint16_t v{};
                std::memcpy(&v, row_ptr + x * 2u, 2u);
                dst_row[x] = expand_4444(v);
                break;
            }
            case TextureFormat::Rgba8888: {
                std::uint32_t v{};
                std::memcpy(&v, row_ptr + x * 4u, 4u);
                dst_row[x] = v;
                break;
            }
            case TextureFormat::Clut4: {
                const std::uint8_t b = row_ptr[x >> 1u];
                const std::uint32_t idx = (x & 1u) != 0u ? (b >> 4u) : (b & 0xFu);
                dst_row[x] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, idx);
                break;
            }
            case TextureFormat::Clut8: {
                dst_row[x] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, row_ptr[x]);
                break;
            }
            case TextureFormat::Clut16: {
                std::uint16_t idx{};
                std::memcpy(&idx, row_ptr + x * 2u, 2u);
                dst_row[x] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, idx);
                break;
            }
            case TextureFormat::Clut32: {
                std::uint32_t idx{};
                std::memcpy(&idx, row_ptr + x * 4u, 4u);
                dst_row[x] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, idx);
                break;
            }
            default:
                break;
            }
        }
    }
    return out;
}

std::uint32_t sample_texture(const DecodedTexture &decoded, const TextureState &texture,
                             float u, float v) noexcept {
    if (decoded.rgba.empty() || decoded.width == 0u || decoded.height == 0u) return 0xFFFFFFFFu;
    const auto wrap = [](float c, std::uint32_t mode) noexcept {
        if (mode != 0u) return std::clamp(c, 0.0f, 1.0f);
        float f = c - std::floor(c);
        return f < 0.0f ? f + 1.0f : f;
    };
    const float wu = wrap(u, texture.wrap_s);
    const float wv = wrap(v, texture.wrap_t);
    const std::uint32_t tx = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(wu * static_cast<float>(decoded.width)), decoded.width - 1u);
    const std::uint32_t ty = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(wv * static_cast<float>(decoded.height)), decoded.height - 1u);
    return decoded.rgba[static_cast<std::size_t>(ty) * decoded.width + tx];
}

std::uint32_t apply_texture_function(std::uint32_t vertex_rgba, std::uint32_t texel_rgba,
                                     const TextureState &texture) noexcept {
    const std::uint32_t vr = vertex_rgba & 0xFFu;
    const std::uint32_t vg = (vertex_rgba >> 8u) & 0xFFu;
    const std::uint32_t vb = (vertex_rgba >> 16u) & 0xFFu;
    const std::uint32_t va = (vertex_rgba >> 24u) & 0xFFu;

    const std::uint32_t tr = texel_rgba & 0xFFu;
    const std::uint32_t tg = (texel_rgba >> 8u) & 0xFFu;
    const std::uint32_t tb = (texel_rgba >> 16u) & 0xFFu;
    const std::uint32_t ta = texture.alpha_from_texture ? ((texel_rgba >> 24u) & 0xFFu) : 0xFFu;

    std::uint32_t r = vr, g = vg, b = vb, a = va;
    switch (texture.function) {
    case 0u: // MODULATE
        r = (vr * tr + 127u) / 255u;
        g = (vg * tg + 127u) / 255u;
        b = (vb * tb + 127u) / 255u;
        a = texture.alpha_from_texture ? ((va * ta + 127u) / 255u) : va;
        break;
    case 1u: // DECAL
        if (texture.alpha_from_texture) {
            r = (vr * (255u - ta) + tr * ta + 127u) / 255u;
            g = (vg * (255u - ta) + tg * ta + 127u) / 255u;
            b = (vb * (255u - ta) + tb * ta + 127u) / 255u;
        } else {
            r = tr; g = tg; b = tb;
        }
        a = va;
        break;
    case 2u: { // BLEND
        const std::uint32_t er = texture.tex_env_color & 0xFFu;
        const std::uint32_t eg = (texture.tex_env_color >> 8u) & 0xFFu;
        const std::uint32_t eb = (texture.tex_env_color >> 16u) & 0xFFu;
        r = (vr * (255u - tr) + er * tr + 127u) / 255u;
        g = (vg * (255u - tg) + eg * tg + 127u) / 255u;
        b = (vb * (255u - tb) + eb * tb + 127u) / 255u;
        a = texture.alpha_from_texture ? ((va * ta + 127u) / 255u) : va;
        break;
    }
    case 3u: // REPLACE
        r = tr; g = tg; b = tb;
        a = texture.alpha_from_texture ? ta : va;
        break;
    case 4u: // ADD
        r = std::min<std::uint32_t>(255u, vr + tr);
        g = std::min<std::uint32_t>(255u, vg + tg);
        b = std::min<std::uint32_t>(255u, vb + tb);
        a = texture.alpha_from_texture ? ((va * ta + 127u) / 255u) : va;
        break;
    default:
        break;
    }
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

} // namespace ff4_runner::gpu
