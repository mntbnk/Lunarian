// PSP GE texture decoder implementation.
// Adapted from Yakumo's MIT-licensed MHP3rd texture decoder
// (external/yakumo/profiles/mhp3rd/host/gpu/texture_decode.cpp, MIT License).
#include "texture_decode.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ff4_runner::gpu {
namespace {

inline std::uint32_t mul255(std::uint32_t a, std::uint32_t b) noexcept {
    const std::uint32_t t = a * b + 128u;
    return (t + (t >> 8u)) >> 8u;
}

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

bool compute_texture_span(const TextureState &texture, std::uint32_t &out_w, std::uint32_t &out_h,
                          std::uint32_t &row_bytes, std::uint32_t &padded_rows,
                          std::size_t &total_bytes) noexcept {
    out_w = std::clamp<std::uint32_t>(texture.width, 1u, 512u);
    out_h = std::clamp<std::uint32_t>(texture.height, 1u, 512u);
    if (texture.address == 0u) return false;

    const std::uint32_t bpt = bits_per_texel(texture.format);
    if (bpt == 0u) {
        const std::uint32_t block_bytes = texture.format == TextureFormat::Dxt1 ? 8u : 16u;
        const std::uint32_t stride_texels = std::max<std::uint32_t>(texture.buffer_width, out_w);
        const std::uint32_t stride_blocks = std::max<std::uint32_t>(1u, (stride_texels + 3u) / 4u);
        const std::uint32_t blocks_y = (out_h + 3u) / 4u;
        row_bytes = stride_blocks * block_bytes;
        padded_rows = blocks_y;
        total_bytes = static_cast<std::size_t>(row_bytes) * blocks_y;
        return total_bytes != 0u;
    }

    const std::uint32_t stride_texels = texture.buffer_width != 0u ? texture.buffer_width : out_w;
    row_bytes = (stride_texels * bpt + 7u) / 8u;
    padded_rows = texture.swizzled ? ((out_h + 7u) & ~7u) : out_h;
    total_bytes = static_cast<std::size_t>(row_bytes) * padded_rows;
    return total_bytes != 0u;
}

void unswizzle_into(const std::uint8_t *src, std::size_t src_size, std::uint8_t *dst,
                    std::uint32_t row_bytes, std::uint32_t rows) noexcept {
    if (row_bytes == 0u || rows == 0u || (row_bytes % 16u) != 0u || (rows % 8u) != 0u) {
        std::memcpy(dst, src, src_size);
        return;
    }
    const std::uint32_t block_columns = row_bytes / 16u;
    std::size_t offset = 0u;
    for (std::uint32_t block_row = 0u; block_row < rows / 8u; ++block_row) {
        const std::size_t base_dst_row = static_cast<std::size_t>(block_row * 8u) * row_bytes;
        for (std::uint32_t block_column = 0u; block_column < block_columns; ++block_column) {
            std::size_t dst_off = base_dst_row + static_cast<std::size_t>(block_column) * 16u;
            for (std::uint32_t row = 0u; row < 8u; ++row) {
                if (offset + 16u > src_size || dst_off + 16u > src_size) return;
                std::memcpy(dst + dst_off, src + offset, 16u);
                offset += 16u;
                dst_off += row_bytes;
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

std::uint64_t fast_hash_bytes(const std::uint8_t *data, std::size_t length) noexcept {
    std::uint64_t h0 = 0x9E3779B185EBCA87ull ^ static_cast<std::uint64_t>(length);
    std::uint64_t h1 = 0xC2B2AE3D27D4EB4Full;
    std::size_t i = 0u;
    while (i + 16u <= length) {
        std::uint64_t w0{}, w1{};
        std::memcpy(&w0, data + i, 8u);
        std::memcpy(&w1, data + i + 8u, 8u);
        h0 = (h0 ^ w0) * 0x9E3779B185EBCA87ull;
        h1 = (h1 ^ w1) * 0xC2B2AE3D27D4EB4Full;
        i += 16u;
    }
    if (i + 8u <= length) {
        std::uint64_t w0{};
        std::memcpy(&w0, data + i, 8u);
        h0 = (h0 ^ w0) * 0x9E3779B185EBCA87ull;
        i += 8u;
    }
    if (i < length) {
        std::uint64_t tail = 0u;
        std::memcpy(&tail, data + i, length - i);
        h1 = (h1 ^ tail) * 0xC2B2AE3D27D4EB4Full;
    }
    std::uint64_t h = h0 ^ (h1 >> 17u) ^ (h1 << 47u);
    h ^= h >> 33u;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33u;
    return h != 0u ? h : 1u;
}

std::uint64_t hash_texture_bytes(const psprecomp::GuestMemory &memory, const TextureState &texture) noexcept {
    std::uint32_t out_w{}, out_h{}, row_bytes{}, padded_rows{};
    std::size_t total_bytes{};
    if (!compute_texture_span(texture, out_w, out_h, row_bytes, padded_rows, total_bytes)) return 0u;
    const std::uint8_t *raw = memory.raw_pointer(texture.address, total_bytes);
    if (raw != nullptr) return fast_hash_bytes(raw, total_bytes);
    if (!memory.contains(texture.address, total_bytes)) return 0u;
    thread_local std::vector<std::uint8_t> fallback;
    fallback.resize(total_bytes);
    memory.copy_out(texture.address, fallback);
    return fast_hash_bytes(fallback.data(), total_bytes);
}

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

void decode_texture_into(const psprecomp::GuestMemory &memory, const TextureState &texture,
                         const std::array<std::uint8_t, 2048> &clut_ram, std::uint32_t clut_ram_bytes,
                         DecodedTexture &out) {
    std::uint32_t out_w{}, out_h{}, row_bytes{}, padded_rows{};
    std::size_t total_bytes{};
    const bool valid = compute_texture_span(texture, out_w, out_h, row_bytes, padded_rows, total_bytes);
    out.width = out_w;
    out.height = out_h;
    const std::size_t pixel_count = static_cast<std::size_t>(out.width) * out.height;
    out.rgba.resize(pixel_count);

    if (!valid) {
        std::fill(out.rgba.begin(), out.rgba.end(), 0xFFFFFFFFu);
        return;
    }

    const std::uint8_t *raw_src = memory.raw_pointer(texture.address, total_bytes);
    thread_local std::vector<std::uint8_t> copy_buf;
    if (raw_src == nullptr) {
        if (!memory.contains(texture.address, total_bytes)) {
            std::fill(out.rgba.begin(), out.rgba.end(), 0xFFFFFFFFu);
            return;
        }
        copy_buf.resize(total_bytes);
        memory.copy_out(texture.address, copy_buf);
        raw_src = copy_buf.data();
    }

    const std::uint32_t bpt = bits_per_texel(texture.format);
    if (bpt == 0u) {
        const std::uint32_t block_bytes = texture.format == TextureFormat::Dxt1 ? 8u : 16u;
        const std::uint32_t stride_texels = std::max<std::uint32_t>(texture.buffer_width, out.width);
        const std::uint32_t stride_blocks = std::max<std::uint32_t>(1u, (stride_texels + 3u) / 4u);
        const std::uint32_t blocks_x = (out.width + 3u) / 4u;
        const std::uint32_t blocks_y = (out.height + 3u) / 4u;
        for (std::uint32_t by = 0u; by < blocks_y; ++by) {
            for (std::uint32_t bx = 0u; bx < blocks_x; ++bx) {
                const std::uint8_t *blk = raw_src + (static_cast<std::size_t>(by) * stride_blocks + bx) * block_bytes;
                decode_dxt_block(blk, texture.format,
                                 out.rgba.data() + static_cast<std::size_t>(by * 4u) * out.width + bx * 4u,
                                 out.width, out.width - bx * 4u, out.height - by * 4u);
            }
        }
        return;
    }

    const std::uint8_t *linear_src = raw_src;
    thread_local std::vector<std::uint8_t> unswizzle_buf;
    if (texture.swizzled) {
        unswizzle_buf.resize(total_bytes);
        unswizzle_into(raw_src, total_bytes, unswizzle_buf.data(), row_bytes, padded_rows);
        linear_src = unswizzle_buf.data();
    }

    const std::uint32_t w = out.width;
    const std::uint32_t h = out.height;
    std::uint32_t *dst_base = out.rgba.data();

    switch (texture.format) {
    case TextureFormat::Rgba5650:
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                std::uint16_t v{};
                std::memcpy(&v, row_ptr + x * 2u, 2u);
                dst_row[x] = expand_5650(v);
            }
        }
        break;
    case TextureFormat::Rgba5551:
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                std::uint16_t v{};
                std::memcpy(&v, row_ptr + x * 2u, 2u);
                dst_row[x] = expand_5551(v);
            }
        }
        break;
    case TextureFormat::Rgba4444:
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                std::uint16_t v{};
                std::memcpy(&v, row_ptr + x * 2u, 2u);
                dst_row[x] = expand_4444(v);
            }
        }
        break;
    case TextureFormat::Rgba8888:
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            std::memcpy(dst_row, row_ptr, static_cast<std::size_t>(w) * 4u);
        }
        break;
    case TextureFormat::Clut4: {
        std::array<std::uint32_t, 16> lut{};
        for (std::uint32_t i = 0u; i < 16u; ++i)
            lut[i] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, i);
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                const std::uint8_t b = row_ptr[x >> 1u];
                const std::uint32_t idx = (x & 1u) != 0u ? (b >> 4u) : (b & 0xFu);
                dst_row[x] = lut[idx];
            }
        }
        break;
    }
    case TextureFormat::Clut8: {
        std::array<std::uint32_t, 256> lut{};
        for (std::uint32_t i = 0u; i < 256u; ++i)
            lut[i] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, i);
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                dst_row[x] = lut[row_ptr[x]];
            }
        }
        break;
    }
    case TextureFormat::Clut16:
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                std::uint16_t idx{};
                std::memcpy(&idx, row_ptr + x * 2u, 2u);
                dst_row[x] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, idx);
            }
        }
        break;
    case TextureFormat::Clut32:
        for (std::uint32_t y = 0u; y < h; ++y) {
            const std::uint8_t *row_ptr = linear_src + static_cast<std::size_t>(y) * row_bytes;
            std::uint32_t *dst_row = dst_base + static_cast<std::size_t>(y) * w;
            for (std::uint32_t x = 0u; x < w; ++x) {
                std::uint32_t idx{};
                std::memcpy(&idx, row_ptr + x * 4u, 4u);
                dst_row[x] = lookup_clut(memory, texture, clut_ram, clut_ram_bytes, idx);
            }
        }
        break;
    default:
        std::fill(out.rgba.begin(), out.rgba.end(), 0xFFFFFFFFu);
        break;
    }
}

DecodedTexture decode_texture(const psprecomp::GuestMemory &memory, const TextureState &texture,
                              const std::array<std::uint8_t, 2048> &clut_ram,
                              std::uint32_t clut_ram_bytes) {
    DecodedTexture out;
    decode_texture_into(memory, texture, clut_ram, clut_ram_bytes, out);
    return out;
}

std::uint32_t sample_texture(const DecodedTexture &decoded, const TextureState &texture,
                             float u, float v) noexcept {
    if (decoded.rgba.empty() || decoded.width == 0u || decoded.height == 0u) return 0xFFFFFFFFu;
    const auto fast_floor_i = [](float x) noexcept -> std::int32_t {
        const auto i = static_cast<std::int32_t>(x);
        return x < static_cast<float>(i) ? (i - 1) : i;
    };
    const auto sample_coord = [&](float c, std::uint32_t mode, std::uint32_t dim) noexcept -> std::uint32_t {
        if (mode != 0u) {
            if (c <= 0.0f) return 0u;
            if (c >= 1.0f) return dim - 1u;
            const auto t = static_cast<std::uint32_t>(c * static_cast<float>(dim));
            return t < dim ? t : (dim - 1u);
        }
        const std::int32_t ti = fast_floor_i(c * static_cast<float>(dim));
        if ((dim & (dim - 1u)) == 0u) return static_cast<std::uint32_t>(ti) & (dim - 1u);
        const std::int32_t m = ti % static_cast<std::int32_t>(dim);
        return static_cast<std::uint32_t>(m < 0 ? m + static_cast<std::int32_t>(dim) : m);
    };
    const std::uint32_t tx = sample_coord(u, texture.wrap_s, decoded.width);
    const std::uint32_t ty = sample_coord(v, texture.wrap_t, decoded.height);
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
        r = mul255(vr, tr);
        g = mul255(vg, tg);
        b = mul255(vb, tb);
        a = texture.alpha_from_texture ? mul255(va, ta) : va;
        break;
    case 1u: // DECAL
        if (texture.alpha_from_texture) {
            const std::uint32_t inv_ta = 255u - ta;
            r = mul255(vr, inv_ta) + mul255(tr, ta);
            g = mul255(vg, inv_ta) + mul255(tg, ta);
            b = mul255(vb, inv_ta) + mul255(tb, ta);
            if (r > 255u) r = 255u;
            if (g > 255u) g = 255u;
            if (b > 255u) b = 255u;
        } else {
            r = tr; g = tg; b = tb;
        }
        a = va;
        break;
    case 2u: { // BLEND
        const std::uint32_t er = texture.tex_env_color & 0xFFu;
        const std::uint32_t eg = (texture.tex_env_color >> 8u) & 0xFFu;
        const std::uint32_t eb = (texture.tex_env_color >> 16u) & 0xFFu;
        r = mul255(vr, 255u - tr) + mul255(er, tr);
        g = mul255(vg, 255u - tg) + mul255(eg, tg);
        b = mul255(vb, 255u - tb) + mul255(eb, tb);
        if (r > 255u) r = 255u;
        if (g > 255u) g = 255u;
        if (b > 255u) b = 255u;
        a = texture.alpha_from_texture ? mul255(va, ta) : va;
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
        a = texture.alpha_from_texture ? mul255(va, ta) : va;
        break;
    default:
        break;
    }
    if (texture.color_double) {
        r = std::min<std::uint32_t>(255u, r << 1u);
        g = std::min<std::uint32_t>(255u, g << 1u);
        b = std::min<std::uint32_t>(255u, b << 1u);
    }
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

} // namespace ff4_runner::gpu
