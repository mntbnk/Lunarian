// PSP GE software VRAM rasterizer implementation.
#include "software_rasterizer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ff4_runner::gpu {
namespace {

struct ScreenVertex {
    float x{}, y{}, z{}, inv_w{1.0f};
    float u{}, v{};
    std::uint32_t color{0xFFFFFFFFu}; // 0xAABBGGRR
};

constexpr std::uint32_t kFieldSize[4]{0u, 1u, 2u, 4u};

std::uint32_t align_up(std::uint32_t v, std::uint32_t a) noexcept {
    return a <= 1u ? v : ((v + a - 1u) & ~(a - 1u));
}

std::uint32_t resolve_ge_address(std::uint32_t addr) noexcept {
    return (addr & 0xFF000000u) == 0u ? (addr | 0x04000000u) : addr;
}

float read_signed(const psprecomp::GuestMemory &mem, std::uint32_t addr, std::uint32_t type) noexcept {
    if (type == 1u) return static_cast<float>(static_cast<std::int8_t>(mem.load8(addr)));
    if (type == 2u) return static_cast<float>(static_cast<std::int16_t>(mem.load16(addr)));
    if (type == 3u) {
        const std::uint32_t bits = mem.load32(addr);
        float f{};
        std::memcpy(&f, &bits, 4u);
        return f;
    }
    return 0.0f;
}

float read_unsigned(const psprecomp::GuestMemory &mem, std::uint32_t addr, std::uint32_t type) noexcept {
    if (type == 1u) return static_cast<float>(mem.load8(addr));
    if (type == 2u) return static_cast<float>(mem.load16(addr));
    if (type == 3u) {
        const std::uint32_t bits = mem.load32(addr);
        float f{};
        std::memcpy(&f, &bits, 4u);
        return f;
    }
    return 0.0f;
}

std::uint32_t decode_vertex_color(const psprecomp::GuestMemory &mem, std::uint32_t addr,
                                  std::uint32_t color_type) noexcept {
    switch (color_type) {
    case 4u: return expand_5650(mem.load16(addr));
    case 5u: return expand_5551(mem.load16(addr));
    case 6u: return expand_4444(mem.load16(addr));
    case 7u: return mem.load32(addr);
    default: return 0xFFFFFFFFu;
    }
}

struct VertexLayout {
    std::uint32_t uv_type{};
    std::uint32_t color_type{};
    std::uint32_t normal_type{};
    std::uint32_t pos_type{};
    std::uint32_t weight_type{};
    std::uint32_t index_type{};
    std::uint32_t weight_count{};
    std::uint32_t morph_count{};
    bool through{};

    std::uint32_t weight_off{};
    std::uint32_t uv_off{};
    std::uint32_t color_off{};
    std::uint32_t normal_off{};
    std::uint32_t pos_off{};
    std::uint32_t stride{};
};

VertexLayout compute_vertex_layout(std::uint32_t vtype) noexcept {
    VertexLayout l{};
    l.uv_type = vtype & 3u;
    l.color_type = (vtype >> 2u) & 7u;
    l.normal_type = (vtype >> 5u) & 3u;
    l.pos_type = (vtype >> 7u) & 3u;
    l.weight_type = (vtype >> 9u) & 3u;
    l.index_type = (vtype >> 11u) & 3u;
    l.weight_count = ((vtype >> 14u) & 7u) + 1u;
    l.morph_count = ((vtype >> 18u) & 7u) + 1u;
    l.through = ((vtype >> 23u) & 1u) != 0u;

    std::uint32_t off = 0u;
    std::uint32_t max_align = 1u;
    if (l.weight_type != 0u) {
        const std::uint32_t s = kFieldSize[l.weight_type];
        off = align_up(off, s);
        l.weight_off = off;
        off += s * l.weight_count;
        max_align = std::max(max_align, s);
    }
    if (l.uv_type != 0u) {
        const std::uint32_t s = kFieldSize[l.uv_type];
        off = align_up(off, s);
        l.uv_off = off;
        off += s * 2u;
        max_align = std::max(max_align, s);
    }
    if (l.color_type >= 4u && l.color_type <= 7u) {
        const std::uint32_t s = l.color_type == 7u ? 4u : 2u;
        off = align_up(off, s);
        l.color_off = off;
        off += s;
        max_align = std::max(max_align, s);
    }
    if (l.normal_type != 0u) {
        const std::uint32_t s = kFieldSize[l.normal_type];
        off = align_up(off, s);
        l.normal_off = off;
        off += s * 3u;
        max_align = std::max(max_align, s);
    }
    if (l.pos_type != 0u) {
        const std::uint32_t s = kFieldSize[l.pos_type];
        off = align_up(off, s);
        l.pos_off = off;
        off += s * 3u;
        max_align = std::max(max_align, s);
    }
    l.stride = align_up(off, max_align);
    return l;
}

ScreenVertex decode_and_transform_vertex(const psprecomp::GuestMemory &mem, const GeContext &ge,
                                         const VertexLayout &l, std::uint32_t vaddr) noexcept {
    ScreenVertex out{};
    out.color = (l.color_type >= 4u && l.color_type <= 7u)
        ? decode_vertex_color(mem, vaddr + l.color_off, l.color_type)
        : ge.material_ambient;

    if (l.uv_type != 0u) {
        const std::uint32_t s = kFieldSize[l.uv_type];
        if (l.through) {
            const float raw_u = read_unsigned(mem, vaddr + l.uv_off, l.uv_type);
            const float raw_v = read_unsigned(mem, vaddr + l.uv_off + s, l.uv_type);
            out.u = raw_u / static_cast<float>(std::max<std::uint16_t>(1u, ge.texture.width));
            out.v = raw_v / static_cast<float>(std::max<std::uint16_t>(1u, ge.texture.height));
        } else {
            const float scale = l.uv_type == 1u ? (1.0f / 128.0f) : (l.uv_type == 2u ? (1.0f / 32768.0f) : 1.0f);
            const float nu = read_unsigned(mem, vaddr + l.uv_off, l.uv_type) * scale;
            const float nv = read_unsigned(mem, vaddr + l.uv_off + s, l.uv_type) * scale;
            out.u = nu * ge.texture.scale_u + ge.texture.offset_u;
            out.v = nv * ge.texture.scale_v + ge.texture.offset_v;
        }
    }

    float px = 0.0f, py = 0.0f, pz = 0.0f;
    if (l.pos_type != 0u) {
        const std::uint32_t s = kFieldSize[l.pos_type];
        if (l.through) {
            px = read_signed(mem, vaddr + l.pos_off, l.pos_type);
            py = read_signed(mem, vaddr + l.pos_off + s, l.pos_type);
            pz = read_unsigned(mem, vaddr + l.pos_off + s * 2u, l.pos_type);
            out.x = px;
            out.y = py;
            out.z = pz;
            out.inv_w = 1.0f;
            return out;
        }
        const float scale = l.pos_type == 1u ? (1.0f / 128.0f) : (l.pos_type == 2u ? (1.0f / 32768.0f) : 1.0f);
        px = read_signed(mem, vaddr + l.pos_off, l.pos_type) * scale;
        py = read_signed(mem, vaddr + l.pos_off + s, l.pos_type) * scale;
        pz = read_signed(mem, vaddr + l.pos_off + s * 2u, l.pos_type) * scale;
    }

    // Optional bone skinning
    if (l.weight_type != 0u && !l.through) {
        const std::uint32_t ws = kFieldSize[l.weight_type];
        const float wscale = l.weight_type == 1u ? (1.0f / 128.0f) : (l.weight_type == 2u ? (1.0f / 32768.0f) : 1.0f);
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        for (std::uint32_t b = 0u; b < l.weight_count && b < 8u; ++b) {
            const float w = read_unsigned(mem, vaddr + l.weight_off + b * ws, l.weight_type) * wscale;
            if (w == 0.0f) continue;
            const float *m = ge.bones.data() + b * 12u;
            sx += w * (px * m[0] + py * m[3] + pz * m[6] + m[9]);
            sy += w * (px * m[1] + py * m[4] + pz * m[7] + m[10]);
            sz += w * (px * m[2] + py * m[5] + pz * m[8] + m[11]);
        }
        px = sx; py = sy; pz = sz;
    }

    // World (3x4) -> View (3x4) -> Projection (4x4)
    const float *w = ge.world.data();
    const float wx = px * w[0] + py * w[3] + pz * w[6] + w[9];
    const float wy = px * w[1] + py * w[4] + pz * w[7] + w[10];
    const float wz = px * w[2] + py * w[5] + pz * w[8] + w[11];

    const float *v = ge.view.data();
    const float vx = wx * v[0] + wy * v[3] + wz * v[6] + v[9];
    const float vy = wx * v[1] + wy * v[4] + wz * v[7] + v[10];
    const float vz = wx * v[2] + wy * v[5] + wz * v[8] + v[11];

    const float *p = ge.projection.data();
    const float cx = vx * p[0] + vy * p[4] + vz * p[8] + p[12];
    const float cy = vx * p[1] + vy * p[5] + vz * p[9] + p[13];
    const float cz = vx * p[2] + vy * p[6] + vz * p[10] + p[14];
    const float cw = vx * p[3] + vy * p[7] + vz * p[11] + p[15];

    const float inv_w = std::fabs(cw) > 1e-7f ? (1.0f / cw) : 1.0f;
    out.x = (cx * inv_w) * ge.vp_xscale + ge.vp_xoffset - ge.offset_x;
    out.y = (cy * inv_w) * ge.vp_yscale + ge.vp_yoffset - ge.offset_y;
    out.z = (cz * inv_w) * ge.vp_zscale + ge.vp_zoffset;
    out.inv_w = inv_w;
    return out;
}

const DecodedTexture *get_bound_texture(const psprecomp::GuestMemory &mem, GeContext &ge) {
    if (!ge.texture.enabled || ge.clear_mode) return nullptr;
    GeContext::TexCacheKey key{};
    key.address = ge.texture.address;
    key.stride = ge.texture.buffer_width;
    key.width = ge.texture.width;
    key.height = ge.texture.height;
    key.format = static_cast<std::uint8_t>(ge.texture.format);
    key.swizzled = ge.texture.swizzled;
    key.clut_address = ge.texture.clut_address;
    key.clut_format_word = ge.regs[0xC5u];
    key.epoch = ge.texture_cache_epoch;
    auto it = ge.texture_cache.find(key);
    if (it != ge.texture_cache.end()) return &it->second;
    auto [inserted, ok] = ge.texture_cache.emplace(
        key, decode_texture(mem, ge.texture, ge.clut_ram, ge.clut_ram_bytes));
    (void)ok;
    return &inserted->second;
}

bool passes_compare(std::uint32_t func, std::uint32_t a, std::uint32_t b) noexcept {
    switch (func & 7u) {
    case 0u: return false;  // NEVER
    case 1u: return true;   // ALWAYS
    case 2u: return a == b; // EQUAL
    case 3u: return a != b; // NOTEQUAL
    case 4u: return a < b;  // LESS
    case 5u: return a <= b; // LEQUAL
    case 6u: return a > b;  // GREATER
    case 7u: return a >= b; // GEQUAL
    default: return true;
    }
}

std::uint32_t load_fb_pixel(const psprecomp::GuestMemory &mem, const GeContext &ge,
                            std::int32_t x, std::int32_t y) noexcept {
    const std::uint32_t bpp = ge.fb_format == 3u ? 4u : 2u;
    const std::uint32_t addr = ge.fb_address + (static_cast<std::uint32_t>(y) * ge.fb_stride +
                                                static_cast<std::uint32_t>(x)) * bpp;
    if (!mem.contains(addr, bpp)) return 0u;
    if (ge.fb_format == 3u) return mem.load32(addr);
    const std::uint16_t raw = mem.load16(addr);
    if (ge.fb_format == 0u) return expand_5650(raw);
    if (ge.fb_format == 1u) return expand_5551(raw);
    return expand_4444(raw);
}

void store_fb_pixel(psprecomp::GuestMemory &mem, const GeContext &ge, std::int32_t x, std::int32_t y,
                    std::uint32_t rgba) noexcept {
    const std::uint32_t bpp = ge.fb_format == 3u ? 4u : 2u;
    const std::uint32_t addr = ge.fb_address + (static_cast<std::uint32_t>(y) * ge.fb_stride +
                                                static_cast<std::uint32_t>(x)) * bpp;
    if (!mem.contains(addr, bpp)) return;
    if (ge.fb_format == 3u) {
        if (ge.color_write_mask != 0u && !ge.clear_mode) {
            const std::uint32_t old = mem.load32(addr);
            rgba = (old & ge.color_write_mask) | (rgba & ~ge.color_write_mask);
        }
        mem.store32(addr, rgba);
    } else {
        std::uint16_t packed = 0u;
        if (ge.fb_format == 0u) packed = pack_5650(rgba);
        else if (ge.fb_format == 1u) packed = pack_5551(rgba);
        else packed = pack_4444(rgba);
        mem.store16(addr, packed);
    }
}

std::uint32_t blend_pixels(std::uint32_t src, std::uint32_t dst, const GeContext &ge) noexcept {
    const auto channel = [](std::uint32_t c, unsigned shift) noexcept { return (c >> shift) & 0xFFu; };
    const std::uint32_t sr = channel(src, 0u), sg = channel(src, 8u), sb = channel(src, 16u), sa = channel(src, 24u);
    const std::uint32_t dr = channel(dst, 0u), dg = channel(dst, 8u), db = channel(dst, 16u), da = channel(dst, 24u);

    const auto factor = [&](std::uint32_t mode, bool is_src, std::uint32_t ch_idx) noexcept -> std::uint32_t {
        const std::uint32_t shift = ch_idx * 8u;
        switch (mode) {
        case 0u: return is_src ? channel(dst, shift) : channel(src, shift);
        case 1u: return 255u - (is_src ? channel(dst, shift) : channel(src, shift));
        case 2u: return sa;
        case 3u: return 255u - sa;
        case 4u: return da;
        case 5u: return 255u - da;
        case 6u: return std::min<std::uint32_t>(255u, sa * 2u);
        case 7u: return 255u - std::min<std::uint32_t>(255u, sa * 2u);
        case 8u: return std::min<std::uint32_t>(255u, da * 2u);
        case 9u: return 255u - std::min<std::uint32_t>(255u, da * 2u);
        case 10u: return channel(is_src ? ge.blend_fixa : ge.blend_fixb, shift);
        default: return is_src ? 255u : 0u;
        }
    };

    const auto combine = [&](std::uint32_t s, std::uint32_t d, std::uint32_t fs, std::uint32_t fd) noexcept {
        const std::int32_t ts = static_cast<std::int32_t>((s * fs + 127u) / 255u);
        const std::int32_t td = static_cast<std::int32_t>((d * fd + 127u) / 255u);
        std::int32_t out = 0;
        switch (ge.blend_op) {
        case 0u: out = ts + td; break;
        case 1u: out = ts - td; break;
        case 2u: out = td - ts; break;
        case 3u: out = std::min(static_cast<std::int32_t>(s), static_cast<std::int32_t>(d)); break;
        case 4u: out = std::max(static_cast<std::int32_t>(s), static_cast<std::int32_t>(d)); break;
        case 5u: out = std::abs(ts - td); break;
        default: out = ts + td; break;
        }
        return static_cast<std::uint32_t>(std::clamp(out, 0, 255));
    };

    const std::uint32_t r = combine(sr, dr, factor(ge.blend_src, true, 0u), factor(ge.blend_dst, false, 0u));
    const std::uint32_t g = combine(sg, dg, factor(ge.blend_src, true, 1u), factor(ge.blend_dst, false, 1u));
    const std::uint32_t b = combine(sb, db, factor(ge.blend_src, true, 2u), factor(ge.blend_dst, false, 2u));
    return (da << 24u) | (b << 16u) | (g << 8u) | r;
}

void write_fragment(psprecomp::GuestMemory &mem, GeContext &ge, std::int32_t x, std::int32_t y,
                    std::uint16_t z16, std::uint32_t rgba) noexcept {
    if (x < ge.scissor_x1 || x > ge.scissor_x2 || y < ge.scissor_y1 || y > ge.scissor_y2) return;

    if (ge.clear_mode) {
        // CLEARMODE honors scissor, bypasses depth/alpha/blend/texture/PMSK,
        // and honors bits 8/9/10 (color/alpha/depth) independently.
        if (ge.clear_color || ge.clear_alpha) {
            if (ge.clear_color && (ge.clear_alpha || ge.fb_format == 0u)) {
                store_fb_pixel(mem, ge, x, y, rgba);
            } else {
                const std::uint32_t old = load_fb_pixel(mem, ge, x, y);
                std::uint32_t merged = old;
                if (ge.clear_color) merged = (merged & 0xFF000000u) | (rgba & 0x00FFFFFFu);
                if (ge.clear_alpha) merged = (merged & 0x00FFFFFFu) | (rgba & 0xFF000000u);
                store_fb_pixel(mem, ge, x, y, merged);
            }
        }
        if (ge.clear_depth && ge.zb_stride != 0u) {
            const std::uint32_t zaddr = ge.zb_address + (static_cast<std::uint32_t>(y) * ge.zb_stride +
                                                         static_cast<std::uint32_t>(x)) * 2u;
            if (mem.contains(zaddr, 2u)) mem.store16(zaddr, z16);
        }
        ++ge.stats.pixels_written;
        return;
    }

    if (ge.alpha_test_enabled) {
        const std::uint32_t a = ((rgba >> 24u) & 0xFFu) & ge.alpha_mask;
        const std::uint32_t ref = ge.alpha_ref & ge.alpha_mask;
        if (!passes_compare(ge.alpha_func, a, ref)) return;
    }

    if (ge.depth_test_enabled && ge.zb_stride != 0u) {
        const std::uint32_t zaddr = ge.zb_address + (static_cast<std::uint32_t>(y) * ge.zb_stride +
                                                     static_cast<std::uint32_t>(x)) * 2u;
        if (mem.contains(zaddr, 2u)) {
            const std::uint16_t old_z = mem.load16(zaddr);
            if (!passes_compare(ge.depth_func, z16, old_z)) return;
            if (ge.depth_write_enabled) mem.store16(zaddr, z16);
        }
    }

    std::uint32_t out_rgba = rgba;
    if (ge.blend_enabled) {
        const std::uint32_t dst = load_fb_pixel(mem, ge, x, y);
        out_rgba = blend_pixels(rgba, dst, ge);
    }
    store_fb_pixel(mem, ge, x, y, out_rgba);
    ++ge.stats.pixels_written;
}

void rasterize_sprite(psprecomp::GuestMemory &mem, GeContext &ge, const DecodedTexture *tex,
                      const ScreenVertex &v0, const ScreenVertex &v1) noexcept {
    const float min_x = std::min(v0.x, v1.x);
    const float max_x = std::max(v0.x, v1.x);
    const float min_y = std::min(v0.y, v1.y);
    const float max_y = std::max(v0.y, v1.y);

    std::int32_t x0 = std::max(ge.scissor_x1, static_cast<std::int32_t>(std::ceil(min_x)));
    std::int32_t x1 = std::min(ge.scissor_x2, static_cast<std::int32_t>(std::ceil(max_x)) - 1);
    std::int32_t y0 = std::max(ge.scissor_y1, static_cast<std::int32_t>(std::ceil(min_y)));
    std::int32_t y1 = std::min(ge.scissor_y2, static_cast<std::int32_t>(std::ceil(max_y)) - 1);
    if (x0 > x1 || y0 > y1) return;

    // PSP GU_SPRITES always takes flat color and depth from the SECOND vertex (v1).
    const std::uint32_t flat_color = v1.color;
    const auto z16 = static_cast<std::uint16_t>(std::clamp(v1.z, 0.0f, 65535.0f));
    const float dx = v1.x - v0.x;
    const float dy = v1.y - v0.y;
    const float du = v1.u - v0.u;
    const float dv = v1.v - v0.v;

    // Fast bulk clear path for RGBA8888 full color+alpha clears (like sceGuClear).
    if (ge.clear_mode && ge.clear_color && (ge.clear_alpha || ge.fb_format == 0u)) {
        for (std::int32_t y = y0; y <= y1; ++y) {
            for (std::int32_t x = x0; x <= x1; ++x) {
                store_fb_pixel(mem, ge, x, y, flat_color);
                if (ge.clear_depth && ge.zb_stride != 0u) {
                    const std::uint32_t zaddr = ge.zb_address + (static_cast<std::uint32_t>(y) * ge.zb_stride +
                                                                 static_cast<std::uint32_t>(x)) * 2u;
                    if (mem.contains(zaddr, 2u)) mem.store16(zaddr, z16);
                }
            }
            ge.stats.pixels_written += static_cast<std::uint64_t>(x1 - x0 + 1);
        }
        ++ge.stats.sprites;
        return;
    }

    const float inv_dx = std::fabs(dx) > 1e-6f ? (1.0f / dx) : 0.0f;
    const float inv_dy = std::fabs(dy) > 1e-6f ? (1.0f / dy) : 0.0f;

    for (std::int32_t y = y0; y <= y1; ++y) {
        const float ty = (static_cast<float>(y) + 0.5f - v0.y) * inv_dy;
        const float v = v0.v + ty * dv;
        for (std::int32_t x = x0; x <= x1; ++x) {
            std::uint32_t rgba = flat_color;
            if (tex != nullptr) {
                const float tx = (static_cast<float>(x) + 0.5f - v0.x) * inv_dx;
                const float u = v0.u + tx * du;
                const std::uint32_t texel = sample_texture(*tex, ge.texture, u, v);
                rgba = apply_texture_function(flat_color, texel, ge.texture);
            }
            write_fragment(mem, ge, x, y, z16, rgba);
        }
    }
    ++ge.stats.sprites;
}

std::uint32_t interpolate_color(std::uint32_t c0, std::uint32_t c1, std::uint32_t c2,
                                float w0, float w1, float w2) noexcept {
    const auto interp = [&](unsigned shift) noexcept {
        const float v = static_cast<float>((c0 >> shift) & 0xFFu) * w0 +
                        static_cast<float>((c1 >> shift) & 0xFFu) * w1 +
                        static_cast<float>((c2 >> shift) & 0xFFu) * w2;
        return static_cast<std::uint32_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
    };
    return (interp(24u) << 24u) | (interp(16u) << 16u) | (interp(8u) << 8u) | interp(0u);
}

void rasterize_triangle(psprecomp::GuestMemory &mem, GeContext &ge, const DecodedTexture *tex,
                        const ScreenVertex &a, const ScreenVertex &b, const ScreenVertex &c) noexcept {
    const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::fabs(area) < 1e-5f) return;
    if (ge.cull_enabled && !ge.clear_mode) {
        // PSP screen Y increases downward: positive area is CW, negative is CCW.
        if ((ge.cull_cw && area > 0.0f) || (!ge.cull_cw && area < 0.0f)) return;
    }

    const float min_x = std::min({a.x, b.x, c.x});
    const float max_x = std::max({a.x, b.x, c.x});
    const float min_y = std::min({a.y, b.y, c.y});
    const float max_y = std::max({a.y, b.y, c.y});

    const std::int32_t x0 = std::max(ge.scissor_x1, static_cast<std::int32_t>(std::floor(min_x)));
    const std::int32_t x1 = std::min(ge.scissor_x2, static_cast<std::int32_t>(std::ceil(max_x)));
    const std::int32_t y0 = std::max(ge.scissor_y1, static_cast<std::int32_t>(std::floor(min_y)));
    const std::int32_t y1 = std::min(ge.scissor_y2, static_cast<std::int32_t>(std::ceil(max_y)));
    if (x0 > x1 || y0 > y1) return;

    const float inv_area = 1.0f / area;
    for (std::int32_t y = y0; y <= y1; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (std::int32_t x = x0; x <= x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) * inv_area;
            const float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) * inv_area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

            const float z = w0 * a.z + w1 * b.z + w2 * c.z;
            const auto z16 = static_cast<std::uint16_t>(std::clamp(z, 0.0f, 65535.0f));
            std::uint32_t rgba = ge.shade_gouraud ? interpolate_color(a.color, b.color, c.color, w0, w1, w2) : c.color;
            if (tex != nullptr) {
                const float denom = w0 * a.inv_w + w1 * b.inv_w + w2 * c.inv_w;
                const float inv_d = std::fabs(denom) > 1e-7f ? (1.0f / denom) : 1.0f;
                const float u = (w0 * a.u * a.inv_w + w1 * b.u * b.inv_w + w2 * c.u * c.inv_w) * inv_d;
                const float v = (w0 * a.v * a.inv_w + w1 * b.v * b.inv_w + w2 * c.v * c.inv_w) * inv_d;
                const std::uint32_t texel = sample_texture(*tex, ge.texture, u, v);
                rgba = apply_texture_function(rgba, texel, ge.texture);
            }
            write_fragment(mem, ge, x, y, z16, rgba);
        }
    }
    ++ge.stats.triangles;
}

void rasterize_line(psprecomp::GuestMemory &mem, GeContext &ge, const DecodedTexture *tex,
                    const ScreenVertex &a, const ScreenVertex &b) noexcept {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(dx), std::fabs(dy)))));
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const auto x = static_cast<std::int32_t>(std::floor(a.x + dx * t));
        const auto y = static_cast<std::int32_t>(std::floor(a.y + dy * t));
        const auto z16 = static_cast<std::uint16_t>(std::clamp(a.z + (b.z - a.z) * t, 0.0f, 65535.0f));
        std::uint32_t rgba = ge.shade_gouraud ? interpolate_color(a.color, b.color, b.color, 1.0f - t, t, 0.0f) : b.color;
        if (tex != nullptr) {
            const float u = a.u + (b.u - a.u) * t;
            const float v = a.v + (b.v - a.v) * t;
            rgba = apply_texture_function(rgba, sample_texture(*tex, ge.texture, u, v), ge.texture);
        }
        write_fragment(mem, ge, x, y, z16, rgba);
    }
    ++ge.stats.lines;
}

} // namespace

void rasterize_primitive(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t prim_data) {
    const std::uint32_t prim_type = (prim_data >> 16u) & 7u;
    const std::uint32_t count = prim_data & 0xFFFFu;
    if (count == 0u) return;

    const VertexLayout layout = compute_vertex_layout(ge.vertex_type);
    if (layout.stride == 0u) return;

    std::vector<ScreenVertex> verts;
    verts.reserve(count);
    for (std::uint32_t i = 0u; i < count; ++i) {
        std::uint32_t vindex = i;
        if (layout.index_type == 1u) {
            if (!memory.contains(ge.index_address + i, 1u)) break;
            vindex = memory.load8(ge.index_address + i);
        } else if (layout.index_type == 2u) {
            if (!memory.contains(ge.index_address + i * 2u, 2u)) break;
            vindex = memory.load16(ge.index_address + i * 2u);
        }
        const std::uint32_t vaddr = ge.vertex_address + vindex * layout.stride;
        if (!memory.contains(vaddr, layout.stride)) break;
        verts.push_back(decode_and_transform_vertex(memory, ge, layout, vaddr));
    }

    // Advance consumed stream pointer exactly as PSP hardware does.
    if (layout.index_type == 1u) ge.index_address += count;
    else if (layout.index_type == 2u) ge.index_address += count * 2u;
    else ge.vertex_address += count * layout.stride;

    const DecodedTexture *tex = get_bound_texture(memory, ge);
    ++ge.stats.primitives;

    switch (prim_type) {
    case 0u: // POINTS
        for (const ScreenVertex &v : verts) {
            std::uint32_t rgba = v.color;
            if (tex != nullptr) rgba = apply_texture_function(rgba, sample_texture(*tex, ge.texture, v.u, v.v), ge.texture);
            write_fragment(memory, ge, static_cast<std::int32_t>(std::floor(v.x)),
                           static_cast<std::int32_t>(std::floor(v.y)),
                           static_cast<std::uint16_t>(std::clamp(v.z, 0.0f, 65535.0f)), rgba);
            ++ge.stats.points;
        }
        break;
    case 1u: // LINES
        for (std::size_t i = 0u; i + 1u < verts.size(); i += 2u)
            rasterize_line(memory, ge, tex, verts[i], verts[i + 1u]);
        break;
    case 2u: // LINE_STRIP
        for (std::size_t i = 0u; i + 1u < verts.size(); ++i)
            rasterize_line(memory, ge, tex, verts[i], verts[i + 1u]);
        break;
    case 3u: // TRIANGLES
        for (std::size_t i = 0u; i + 2u < verts.size(); i += 3u)
            rasterize_triangle(memory, ge, tex, verts[i], verts[i + 1u], verts[i + 2u]);
        break;
    case 4u: // TRIANGLE_STRIP
        for (std::size_t i = 0u; i + 2u < verts.size(); ++i) {
            if ((i & 1u) == 0u)
                rasterize_triangle(memory, ge, tex, verts[i], verts[i + 1u], verts[i + 2u]);
            else
                rasterize_triangle(memory, ge, tex, verts[i + 1u], verts[i], verts[i + 2u]);
        }
        break;
    case 5u: // TRIANGLE_FAN
        for (std::size_t i = 1u; i + 1u < verts.size(); ++i)
            rasterize_triangle(memory, ge, tex, verts[0], verts[i], verts[i + 1u]);
        break;
    case 6u: // SPRITES
        for (std::size_t i = 0u; i + 1u < verts.size(); i += 2u)
            rasterize_sprite(memory, ge, tex, verts[i], verts[i + 1u]);
        break;
    default:
        break;
    }
}

void execute_block_transfer(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t kick_data) {
    const std::uint32_t src_base = resolve_ge_address(((ge.regs[0xB3u] << 8u) & 0xFF000000u) | (ge.regs[0xB2u] & 0x00FFFFFFu));
    const std::uint32_t src_stride = ge.regs[0xB3u] & 0xFFFFu;
    const std::uint32_t dst_base = resolve_ge_address(((ge.regs[0xB5u] << 8u) & 0xFF000000u) | (ge.regs[0xB4u] & 0x00FFFFFFu));
    const std::uint32_t dst_stride = ge.regs[0xB5u] & 0xFFFFu;
    const std::uint32_t src_x = ge.regs[0xEBu] & 0x3FFu;
    const std::uint32_t src_y = (ge.regs[0xEBu] >> 10u) & 0x3FFu;
    const std::uint32_t dst_x = ge.regs[0xECu] & 0x3FFu;
    const std::uint32_t dst_y = (ge.regs[0xECu] >> 10u) & 0x3FFu;
    const std::uint32_t width = (ge.regs[0xEEu] & 0x3FFu) + 1u;
    const std::uint32_t height = ((ge.regs[0xEEu] >> 10u) & 0x3FFu) + 1u;
    const std::uint32_t bpp = (kick_data & 1u) != 0u ? 4u : 2u;
    const std::uint32_t row_bytes = width * bpp;

    std::vector<std::uint8_t> scratch(row_bytes);
    for (std::uint32_t y = 0u; y < height; ++y) {
        const std::uint32_t src_addr = src_base + ((src_y + y) * src_stride + src_x) * bpp;
        const std::uint32_t dst_addr = dst_base + ((dst_y + y) * dst_stride + dst_x) * bpp;
        if (!memory.contains(src_addr, row_bytes) || !memory.contains(dst_addr, row_bytes)) break;
        memory.copy_out(src_addr, scratch);
        memory.copy_in(dst_addr, scratch);
    }
    ge.invalidate_texture_cache();
    ++ge.stats.transfers;
}

void evaluate_bounding_box(const psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t count) {
    const VertexLayout layout = compute_vertex_layout(ge.vertex_type);
    if (layout.stride != 0u) {
        if (layout.index_type == 1u) ge.index_address += count;
        else if (layout.index_type == 2u) ge.index_address += count * 2u;
        else ge.vertex_address += count * layout.stride;
    }
    (void)memory;
    // Conservative visibility: never drop geometry on BBOX.
    ge.bbox_visible = true;
}

} // namespace ff4_runner::gpu
