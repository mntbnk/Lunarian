// PSP GE software VRAM rasterizer implementation (raw-VRAM fast paths + early-Z).
#include "software_rasterizer.hpp"
#include "d3d11_ge_backend.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace ff4_runner::gpu {
namespace {

constexpr std::uint32_t kFieldSize[4]{0u, 1u, 2u, 4u};

inline std::uint32_t align_up(std::uint32_t v, std::uint32_t a) noexcept {
    return a <= 1u ? v : ((v + a - 1u) & ~(a - 1u));
}

inline std::uint32_t resolve_ge_address(std::uint32_t addr) noexcept {
    return (addr & 0xFF000000u) == 0u ? (addr | 0x04000000u) : addr;
}

inline std::uint32_t mul255(std::uint32_t a, std::uint32_t b) noexcept {
    const std::uint32_t t = a * b + 128u;
    return (t + (t >> 8u)) >> 8u;
}

inline std::int32_t fast_floor_i(float x) noexcept {
    const auto i = static_cast<std::int32_t>(x);
    return x < static_cast<float>(i) ? (i - 1) : i;
}

inline std::int64_t snap_fp4(float x) noexcept {
    const float s = x * 16.0f;
    return static_cast<std::int64_t>(s >= 0.0f ? (s + 0.5f) : (s - 0.5f));
}

inline float read_signed_ptr(const std::uint8_t *p, std::uint32_t type) noexcept {
    if (type == 1u) return static_cast<float>(static_cast<std::int8_t>(p[0]));
    if (type == 2u) {
        std::int16_t v{};
        std::memcpy(&v, p, 2u);
        return static_cast<float>(v);
    }
    if (type == 3u) {
        float f{};
        std::memcpy(&f, p, 4u);
        return f;
    }
    return 0.0f;
}

inline float read_unsigned_ptr(const std::uint8_t *p, std::uint32_t type) noexcept {
    if (type == 1u) return static_cast<float>(p[0]);
    if (type == 2u) {
        std::uint16_t v{};
        std::memcpy(&v, p, 2u);
        return static_cast<float>(v);
    }
    if (type == 3u) {
        float f{};
        std::memcpy(&f, p, 4u);
        return f;
    }
    return 0.0f;
}

inline std::uint32_t decode_vertex_color_ptr(const std::uint8_t *p, std::uint32_t color_type) noexcept {
    if (color_type == 7u) {
        std::uint32_t v{};
        std::memcpy(&v, p, 4u);
        return v;
    }
    std::uint16_t v{};
    std::memcpy(&v, p, 2u);
    if (color_type == 4u) return expand_5650(v);
    if (color_type == 5u) return expand_5551(v);
    if (color_type == 6u) return expand_4444(v);
    return 0xFFFFFFFFu;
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

// Column-major 4x4 matrix = Projection * View * World for non-skinned 3D vertices.
void build_mvp_matrix(const GeContext &ge, float mvp[16]) noexcept {
    // wv (3x4, column-major: cols 0..3 of length 3) = view * world
    const float *w = ge.world.data();
    const float *v = ge.view.data();
    float wv[12];
    for (int col = 0; col < 3; ++col) {
        const float wx = w[col * 3 + 0], wy = w[col * 3 + 1], wz = w[col * 3 + 2];
        wv[col * 3 + 0] = wx * v[0] + wy * v[3] + wz * v[6];
        wv[col * 3 + 1] = wx * v[1] + wy * v[4] + wz * v[7];
        wv[col * 3 + 2] = wx * v[2] + wy * v[5] + wz * v[8];
    }
    wv[9] = w[9] * v[0] + w[10] * v[3] + w[11] * v[6] + v[9];
    wv[10] = w[9] * v[1] + w[10] * v[4] + w[11] * v[7] + v[10];
    wv[11] = w[9] * v[2] + w[10] * v[5] + w[11] * v[8] + v[11];

    const float *p = ge.projection.data();
    for (int col = 0; col < 3; ++col) {
        const float vx = wv[col * 3 + 0], vy = wv[col * 3 + 1], vz = wv[col * 3 + 2];
        mvp[col * 4 + 0] = vx * p[0] + vy * p[4] + vz * p[8];
        mvp[col * 4 + 1] = vx * p[1] + vy * p[5] + vz * p[9];
        mvp[col * 4 + 2] = vx * p[2] + vy * p[6] + vz * p[10];
        mvp[col * 4 + 3] = vx * p[3] + vy * p[7] + vz * p[11];
    }
    const float tx = wv[9], ty = wv[10], tz = wv[11];
    mvp[12] = tx * p[0] + ty * p[4] + tz * p[8] + p[12];
    mvp[13] = tx * p[1] + ty * p[5] + tz * p[9] + p[13];
    mvp[14] = tx * p[2] + ty * p[6] + tz * p[10] + p[14];
    mvp[15] = tx * p[3] + ty * p[7] + tz * p[11] + p[15];
}

inline void compute_vertex_lighting(const GeContext &ge, bool has_vcolor, std::uint32_t vcolor,
                                    float px, float py, float pz, bool has_normal,
                                    float nx, float ny, float nz,
                                    std::uint32_t &out_color, std::uint32_t &out_spec) noexcept {
    constexpr float kInv255 = 1.0f / 255.0f;
    const auto ch_f = [](std::uint32_t c, unsigned shift) noexcept -> float {
        return static_cast<float>((c >> shift) & 0xFFu) * kInv255;
    };

    const std::uint32_t mu = has_vcolor ? ge.material_update : 0u;
    const std::uint32_t amb_src = (mu & 1u) != 0u ? vcolor : ge.material_ambient;
    const std::uint32_t diff_src = (mu & 2u) != 0u ? vcolor : ge.material_diffuse;
    const std::uint32_t spec_src = (mu & 4u) != 0u ? vcolor : ge.material_specular;

    const float ma_r = ch_f(amb_src, 0u), ma_g = ch_f(amb_src, 8u), ma_b = ch_f(amb_src, 16u);
    const float md_r = ch_f(diff_src, 0u), md_g = ch_f(diff_src, 8u), md_b = ch_f(diff_src, 16u);
    const float ms_r = ch_f(spec_src, 0u), ms_g = ch_f(spec_src, 8u), ms_b = ch_f(spec_src, 16u);

    float c0_r = ch_f(ge.material_emissive, 0u) + ma_r * ch_f(ge.ambient_color, 0u);
    float c0_g = ch_f(ge.material_emissive, 8u) + ma_g * ch_f(ge.ambient_color, 8u);
    float c0_b = ch_f(ge.material_emissive, 16u) + ma_b * ch_f(ge.ambient_color, 16u);
    float c1_r = 0.0f, c1_g = 0.0f, c1_b = 0.0f;

    const std::uint32_t amb_a = (amb_src >> 24u) & 0xFFu;
    const std::uint32_t out_a = mul255(amb_a, ge.ambient_alpha & 0xFFu);

    const float *w = ge.world.data();
    float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
    if (has_normal) {
        if (ge.reverse_normal) {
            nx = -nx;
            ny = -ny;
            nz = -nz;
        }
        wnx = nx * w[0] + ny * w[3] + nz * w[6];
        wny = nx * w[1] + ny * w[4] + nz * w[7];
        wnz = nx * w[2] + ny * w[5] + nz * w[8];
        const float nlen2 = wnx * wnx + wny * wny + wnz * wnz;
        if (nlen2 > 1e-12f) {
            const float inv_n = 1.0f / std::sqrt(nlen2);
            wnx *= inv_n;
            wny *= inv_n;
            wnz *= inv_n;
        }
    }

    float wpx = 0.0f, wpy = 0.0f, wpz = 0.0f;
    bool have_wpos = false;
    float vx = 0.0f, vy = 0.0f, vz = 1.0f;
    bool have_view = false;

    for (std::uint32_t i = 0u; i < 4u; ++i) {
        if (!ge.light_enabled[i]) continue;
        const std::uint32_t lt = ge.light_type[i];
        const std::uint32_t comp = lt & 3u;
        const std::uint32_t kind = (lt >> 8u) & 3u;

        float lx = ge.light_pos[i][0];
        float ly = ge.light_pos[i][1];
        float lz = ge.light_pos[i][2];
        float att = 1.0f;

        if (kind != 0u) { // Point or spot light
            if (!have_wpos) {
                wpx = px * w[0] + py * w[3] + pz * w[6] + w[9];
                wpy = px * w[1] + py * w[4] + pz * w[7] + w[10];
                wpz = px * w[2] + py * w[5] + pz * w[8] + w[11];
                have_wpos = true;
            }
            lx -= wpx;
            ly -= wpy;
            lz -= wpz;
            const float d2 = lx * lx + ly * ly + lz * lz;
            const float dist = d2 > 1e-12f ? std::sqrt(d2) : 0.0f;
            if (dist > 1e-6f) {
                const float inv_d = 1.0f / dist;
                lx *= inv_d;
                ly *= inv_d;
                lz *= inv_d;
            }
            const float denom = ge.light_att[i][0] + ge.light_att[i][1] * dist + ge.light_att[i][2] * d2;
            att = denom > 1e-6f ? std::clamp(1.0f / denom, 0.0f, 1.0f) : 1.0f;
            if (kind == 2u) { // Spot light
                float dx = ge.light_dir[i][0];
                float dy = ge.light_dir[i][1];
                float dz = ge.light_dir[i][2];
                const float dl2 = dx * dx + dy * dy + dz * dz;
                if (dl2 > 1e-12f) {
                    const float inv_dl = 1.0f / std::sqrt(dl2);
                    dx *= inv_dl;
                    dy *= inv_dl;
                    dz *= inv_dl;
                }
                const float spot = -(lx * dx + ly * dy + lz * dz);
                if (spot < ge.light_spot_cutoff[i] || spot <= 0.0f) {
                    att = 0.0f;
                } else if (ge.light_spot_exp[i] > 0.0f) {
                    att *= std::pow(spot, ge.light_spot_exp[i]);
                }
            }
        } else { // Directional light
            const float l2 = lx * lx + ly * ly + lz * lz;
            if (l2 > 1e-12f) {
                const float inv_l = 1.0f / std::sqrt(l2);
                lx *= inv_l;
                ly *= inv_l;
                lz *= inv_l;
            }
        }

        if (att <= 0.0f) continue;

        const std::uint32_t la = ge.light_ambient[i];
        if (la != 0u) {
            c0_r += att * ma_r * ch_f(la, 0u);
            c0_g += att * ma_g * ch_f(la, 8u);
            c0_b += att * ma_b * ch_f(la, 16u);
        }

        if (!has_normal) continue;
        const float ndotl = wnx * lx + wny * ly + wnz * lz;
        if (ndotl <= 0.0f) continue;

        const std::uint32_t ld = ge.light_diffuse[i];
        if (comp == 2u) {
            const float pd = ge.material_specular_coef > 0.0f ? std::pow(ndotl, ge.material_specular_coef) : 1.0f;
            const float f = att * pd;
            c0_r += f * md_r * ch_f(ld, 0u);
            c0_g += f * md_g * ch_f(ld, 8u);
            c0_b += f * md_b * ch_f(ld, 16u);
        } else {
            const float f = att * ndotl;
            c0_r += f * md_r * ch_f(ld, 0u);
            c0_g += f * md_g * ch_f(ld, 8u);
            c0_b += f * md_b * ch_f(ld, 16u);

            if (comp == 1u) {
                const std::uint32_t ls = ge.light_specular[i];
                if (ls != 0u && spec_src != 0u) {
                    if (!have_view) {
                        vx = ge.view[2];
                        vy = ge.view[5];
                        vz = ge.view[8];
                        const float v2 = vx * vx + vy * vy + vz * vz;
                        if (v2 > 1e-12f) {
                            const float inv_v = 1.0f / std::sqrt(v2);
                            vx *= inv_v;
                            vy *= inv_v;
                            vz *= inv_v;
                        } else {
                            vx = 0.0f;
                            vy = 0.0f;
                            vz = 1.0f;
                        }
                        have_view = true;
                    }
                    float hx = lx + vx;
                    float hy = ly + vy;
                    float hz = lz + vz;
                    const float h2 = hx * hx + hy * hy + hz * hz;
                    if (h2 > 1e-12f) {
                        const float inv_h = 1.0f / std::sqrt(h2);
                        const float ndoth = (wnx * hx + wny * hy + wnz * hz) * inv_h;
                        if (ndoth > 0.0f) {
                            const float sp = ge.material_specular_coef > 0.0f
                                ? std::pow(ndoth, ge.material_specular_coef)
                                : 1.0f;
                            const float sf = att * sp;
                            c1_r += sf * ms_r * ch_f(ls, 0u);
                            c1_g += sf * ms_g * ch_f(ls, 8u);
                            c1_b += sf * ms_b * ch_f(ls, 16u);
                        }
                    }
                }
            }
        }
    }

    if (!ge.light_separate_specular) {
        c0_r += c1_r;
        c0_g += c1_g;
        c0_b += c1_b;
        c1_r = c1_g = c1_b = 0.0f;
    }

    const auto to_u8 = [](float x) noexcept -> std::uint32_t {
        return static_cast<std::uint32_t>(std::clamp(x * 255.0f + 0.5f, 0.0f, 255.0f));
    };
    out_color = (out_a << 24u) | (to_u8(c0_b) << 16u) | (to_u8(c0_g) << 8u) | to_u8(c0_r);
    out_spec = (to_u8(c1_b) << 16u) | (to_u8(c1_g) << 8u) | to_u8(c1_r);
}

inline std::uint32_t add_specular_rgb(std::uint32_t rgba, std::uint32_t spec) noexcept {
    if (spec == 0u) return rgba;
    const std::uint32_t r = std::min<std::uint32_t>((rgba & 0xFFu) + (spec & 0xFFu), 255u);
    const std::uint32_t g = std::min<std::uint32_t>(((rgba >> 8u) & 0xFFu) + ((spec >> 8u) & 0xFFu), 255u);
    const std::uint32_t b = std::min<std::uint32_t>(((rgba >> 16u) & 0xFFu) + ((spec >> 16u) & 0xFFu), 255u);
    return (rgba & 0xFF000000u) | (b << 16u) | (g << 8u) | r;
}

inline ScreenVertex decode_and_transform_vertex_ptr(const std::uint8_t *vptr, const GeContext &ge,
                                                    const VertexLayout &l, const float *mvp) noexcept {
    ScreenVertex out{};
    const bool has_vcolor = l.color_type >= 4u && l.color_type <= 7u;
    const std::uint32_t raw_vcolor =
        has_vcolor ? decode_vertex_color_ptr(vptr + l.color_off, l.color_type) : ge.material_ambient;
    out.color = raw_vcolor;

    if (l.uv_type != 0u) {
        const std::uint32_t s = kFieldSize[l.uv_type];
        if (l.through) {
            // Keep THROUGH-mode UVs in exact texel coordinates (no lossy normalize/denormalize round-trip).
            out.u = read_unsigned_ptr(vptr + l.uv_off, l.uv_type);
            out.v = read_unsigned_ptr(vptr + l.uv_off + s, l.uv_type);
        } else {
            const float scale = l.uv_type == 1u ? (1.0f / 128.0f) : (l.uv_type == 2u ? (1.0f / 32768.0f) : 1.0f);
            const float nu = read_unsigned_ptr(vptr + l.uv_off, l.uv_type) * scale;
            const float nv = read_unsigned_ptr(vptr + l.uv_off + s, l.uv_type) * scale;
            out.u = nu * ge.texture.scale_u + ge.texture.offset_u;
            out.v = nv * ge.texture.scale_v + ge.texture.offset_v;
        }
    }

    float px = 0.0f, py = 0.0f, pz = 0.0f;
    if (l.pos_type != 0u) {
        const std::uint32_t s = kFieldSize[l.pos_type];
        if (l.through) {
            out.x = read_signed_ptr(vptr + l.pos_off, l.pos_type);
            out.y = read_signed_ptr(vptr + l.pos_off + s, l.pos_type);
            out.z = read_unsigned_ptr(vptr + l.pos_off + s * 2u, l.pos_type);
            out.inv_w = 1.0f;
            return out;
        }
        const float scale = l.pos_type == 1u ? (1.0f / 128.0f) : (l.pos_type == 2u ? (1.0f / 32768.0f) : 1.0f);
        px = read_signed_ptr(vptr + l.pos_off, l.pos_type) * scale;
        py = read_signed_ptr(vptr + l.pos_off + s, l.pos_type) * scale;
        pz = read_signed_ptr(vptr + l.pos_off + s * 2u, l.pos_type) * scale;
    }

    float nx = 0.0f, ny = 0.0f, nz = 0.0f;
    const bool has_normal = l.normal_type != 0u && ge.lighting_enabled && !ge.clear_mode;
    if (has_normal) {
        const std::uint32_t ns = kFieldSize[l.normal_type];
        const float nscale = l.normal_type == 1u ? (1.0f / 127.0f) : (l.normal_type == 2u ? (1.0f / 32767.0f) : 1.0f);
        nx = read_signed_ptr(vptr + l.normal_off, l.normal_type) * nscale;
        ny = read_signed_ptr(vptr + l.normal_off + ns, l.normal_type) * nscale;
        nz = read_signed_ptr(vptr + l.normal_off + ns * 2u, l.normal_type) * nscale;
    }

    if (l.weight_type != 0u) {
        const std::uint32_t ws = kFieldSize[l.weight_type];
        const float wscale = l.weight_type == 1u ? (1.0f / 128.0f) : (l.weight_type == 2u ? (1.0f / 32768.0f) : 1.0f);
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        float snx = 0.0f, sny = 0.0f, snz = 0.0f;
        for (std::uint32_t b = 0u; b < l.weight_count && b < 8u; ++b) {
            const float w = read_unsigned_ptr(vptr + l.weight_off + b * ws, l.weight_type) * wscale;
            if (w == 0.0f) continue;
            const float *m = ge.bones.data() + b * 12u;
            sx += w * (px * m[0] + py * m[3] + pz * m[6] + m[9]);
            sy += w * (px * m[1] + py * m[4] + pz * m[7] + m[10]);
            sz += w * (px * m[2] + py * m[5] + pz * m[8] + m[11]);
            if (has_normal) {
                snx += w * (nx * m[0] + ny * m[3] + nz * m[6]);
                sny += w * (nx * m[1] + ny * m[4] + nz * m[7]);
                snz += w * (nx * m[2] + ny * m[5] + nz * m[8]);
            }
        }
        px = sx; py = sy; pz = sz;
        if (has_normal) {
            nx = snx; ny = sny; nz = snz;
        }
    }

    if (ge.lighting_enabled && !ge.clear_mode) {
        compute_vertex_lighting(ge, has_vcolor, raw_vcolor, px, py, pz, has_normal, nx, ny, nz, out.color, out.spec);
    }

    const float cx = px * mvp[0] + py * mvp[4] + pz * mvp[8] + mvp[12];
    const float cy = px * mvp[1] + py * mvp[5] + pz * mvp[9] + mvp[13];
    const float cz = px * mvp[2] + py * mvp[6] + pz * mvp[10] + mvp[14];
    const float cw = px * mvp[3] + py * mvp[7] + pz * mvp[11] + mvp[15];

    const float inv_w = std::fabs(cw) > 1e-7f ? (1.0f / cw) : 1.0f;
    out.x = (cx * inv_w) * ge.vp_xscale + ge.vp_xoffset - ge.offset_x;
    out.y = (cy * inv_w) * ge.vp_yscale + ge.vp_yoffset - ge.offset_y;
    out.z = (cz * inv_w) * ge.vp_zscale + ge.vp_zoffset;
    out.inv_w = inv_w;
    return out;
}

std::uint32_t estimate_texture_bytes(const TextureState &t) noexcept {
    const std::uint32_t w = std::clamp<std::uint32_t>(t.width, 1u, 512u);
    const std::uint32_t h = std::clamp<std::uint32_t>(t.height, 1u, 512u);
    const std::uint32_t stride = t.buffer_width != 0u ? t.buffer_width : w;
    const std::uint32_t rows = t.swizzled ? ((h + 7u) & ~7u) : h;
    std::uint32_t bpt = 32u;
    switch (t.format) {
    case TextureFormat::Clut4: bpt = 4u; break;
    case TextureFormat::Clut8: bpt = 8u; break;
    case TextureFormat::Rgba5650:
    case TextureFormat::Rgba5551:
    case TextureFormat::Rgba4444:
    case TextureFormat::Clut16: bpt = 16u; break;
    case TextureFormat::Rgba8888:
    case TextureFormat::Clut32: bpt = 32u; break;
    default: bpt = 8u; break;
    }
    return ((stride * bpt + 7u) / 8u) * rows;
}

const DecodedTexture *get_bound_texture(const psprecomp::GuestMemory &mem, GeContext &ge) {
    if (!ge.texture.enabled || ge.clear_mode) return nullptr;
    const bool clut = is_clut_format(ge.texture.format);
    GeContext::TexCacheKey key{};
    key.address = ge.texture.address;
    key.stride = ge.texture.buffer_width;
    key.width = ge.texture.width;
    key.height = ge.texture.height;
    key.format = static_cast<std::uint8_t>(ge.texture.format);
    key.swizzled = ge.texture.swizzled;
    key.clut_hash = clut
        ? (ge.clut_ram_bytes != 0u ? ge.clut_ram_hash : static_cast<std::uint64_t>(ge.texture.clut_address))
        : 0u;
    key.clut_format_word = clut ? ge.regs[0xC5u] : 0u;

    const std::uint32_t canon_addr = ge.texture.address & 0x0FFFFFFFu;
    const bool in_vram = canon_addr < psprecomp::GuestMemory::kPhysicalBase;
    auto it = ge.texture_cache.find(key);
    if (it != ge.texture_cache.end()) {
        auto &entry = it->second;
        if (entry.validated_epoch == ge.validation_epoch) {
            if (!in_vram || entry.validated_vram_epoch == ge.vram_validation_epoch) {
                ++ge.stats.tex_cache_hits;
                return &entry.decoded;
            }
            // If VRAM was written+flushed in a disjoint range, skip re-hashing this texture.
            const std::uint32_t tex_hi = canon_addr + estimate_texture_bytes(ge.texture);
            if (tex_hi <= ge.flushed_vram_lo || canon_addr >= ge.flushed_vram_hi) {
                entry.validated_vram_epoch = ge.vram_validation_epoch;
                ++ge.stats.tex_cache_hits;
                return &entry.decoded;
            }
        }
        // Re-validate texture source bytes once per GE list (or after overlapping VRAM write + TEXFLUSH).
        const auto t0 = std::chrono::steady_clock::now();
        const std::uint64_t new_hash = hash_texture_bytes(mem, ge.texture);
        if (new_hash != 0u && new_hash == entry.raw_hash) {
            entry.validated_epoch = ge.validation_epoch;
            entry.validated_vram_epoch = ge.vram_validation_epoch;
            const auto t1 = std::chrono::steady_clock::now();
            ge.stats.tex_decode_us +=
                static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
            ++ge.stats.tex_cache_hits;
            return &entry.decoded;
        }
        ++ge.stats.tex_cache_misses;
        decode_texture_into(mem, ge.texture, ge.clut_ram, ge.clut_ram_bytes, entry.decoded);
        entry.raw_hash = new_hash;
        entry.validated_epoch = ge.validation_epoch;
        entry.validated_vram_epoch = ge.vram_validation_epoch;
        const auto t1 = std::chrono::steady_clock::now();
        ge.stats.tex_decode_us +=
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
        return &entry.decoded;
    }

    if (ge.texture_cache.size() >= 512u) ge.texture_cache.clear();
    ++ge.stats.tex_cache_misses;
    const auto t0 = std::chrono::steady_clock::now();
    GeContext::CachedTexture fresh{};
    fresh.raw_hash = hash_texture_bytes(mem, ge.texture);
    decode_texture_into(mem, ge.texture, ge.clut_ram, ge.clut_ram_bytes, fresh.decoded);
    fresh.validated_epoch = ge.validation_epoch;
    fresh.validated_vram_epoch = ge.vram_validation_epoch;
    const auto t1 = std::chrono::steady_clock::now();
    ge.stats.tex_decode_us +=
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
    auto [inserted, ok] = ge.texture_cache.emplace(key, std::move(fresh));
    (void)ok;
    return &inserted->second.decoded;
}

inline bool passes_compare(std::uint32_t func, std::uint32_t a, std::uint32_t b) noexcept {
    switch (func & 7u) {
    case 0u: return false;
    case 1u: return true;
    case 2u: return a == b;
    case 3u: return a != b;
    case 4u: return a < b;
    case 5u: return a <= b;
    case 6u: return a > b;
    case 7u: return a >= b;
    default: return true;
    }
}

struct RenderTargets {
    std::uint8_t *fb_base{nullptr};
    std::uint32_t fb_stride{};
    std::uint32_t fb_format{3u};
    std::uint32_t fb_bpp{4u};
    std::int32_t fb_max_y{-1};

    std::uint16_t *zb_base{nullptr};
    std::uint32_t zb_stride{};
    std::int32_t zb_max_y{-1};
};

RenderTargets resolve_render_targets(psprecomp::GuestMemory &mem, const GeContext &ge) noexcept {
    RenderTargets rt{};
    rt.fb_stride = ge.fb_stride;
    rt.fb_format = ge.fb_format;
    rt.fb_bpp = ge.fb_format == 3u ? 4u : 2u;
    const std::int32_t max_y = std::max<std::int32_t>(ge.scissor_y2, 0);
    if (rt.fb_stride != 0u) {
        const std::size_t fb_bytes = static_cast<std::size_t>(max_y + 1) * rt.fb_stride * rt.fb_bpp;
        rt.fb_base = mem.raw_pointer(ge.fb_address, fb_bytes);
        if (rt.fb_base != nullptr) rt.fb_max_y = max_y;
    }
    rt.zb_stride = ge.zb_stride;
    if (rt.zb_stride != 0u) {
        const std::size_t zb_bytes = static_cast<std::size_t>(max_y + 1) * rt.zb_stride * 2u;
        std::uint8_t *zraw = mem.raw_pointer(ge.zb_address, zb_bytes);
        if (zraw != nullptr) {
            rt.zb_base = reinterpret_cast<std::uint16_t *>(zraw);
            rt.zb_max_y = max_y;
        }
    }
    return rt;
}

inline std::uint32_t load_fb_fast(const RenderTargets &rt, std::int32_t x, std::int32_t y) noexcept {
    const std::size_t idx = static_cast<std::size_t>(y) * rt.fb_stride + static_cast<std::size_t>(x);
    if (rt.fb_format == 3u) return reinterpret_cast<const std::uint32_t *>(rt.fb_base)[idx];
    const std::uint16_t raw = reinterpret_cast<const std::uint16_t *>(rt.fb_base)[idx];
    if (rt.fb_format == 0u) return expand_5650(raw);
    if (rt.fb_format == 1u) return expand_5551(raw);
    return expand_4444(raw);
}

inline std::uint32_t apply_dither_rgb(std::uint32_t rgba, const GeContext &ge,
                                      std::int32_t x, std::int32_t y) noexcept {
    if (!ge.dither_enabled) return rgba;
    const std::int32_t d = ge.dither_matrix[y & 3][x & 3];
    if (d == 0) return rgba;
    const auto r = static_cast<std::uint32_t>(std::clamp<std::int32_t>(static_cast<std::int32_t>(rgba & 0xFFu) + d, 0, 255));
    const auto g = static_cast<std::uint32_t>(std::clamp<std::int32_t>(static_cast<std::int32_t>((rgba >> 8u) & 0xFFu) + d, 0, 255));
    const auto b = static_cast<std::uint32_t>(std::clamp<std::int32_t>(static_cast<std::int32_t>((rgba >> 16u) & 0xFFu) + d, 0, 255));
    return (rgba & 0xFF000000u) | (b << 16u) | (g << 8u) | r;
}

inline void store_fb_fast(const RenderTargets &rt, const GeContext &ge, std::int32_t x, std::int32_t y,
                          std::uint32_t rgba) noexcept {
    const std::size_t idx = static_cast<std::size_t>(y) * rt.fb_stride + static_cast<std::size_t>(x);
    if (rt.fb_format == 3u) {
        auto *dst = reinterpret_cast<std::uint32_t *>(rt.fb_base) + idx;
        if (ge.color_write_mask != 0u && !ge.clear_mode) {
            rgba = (*dst & ge.color_write_mask) | (rgba & ~ge.color_write_mask);
        }
        *dst = rgba;
    } else {
        const std::uint32_t d = apply_dither_rgb(rgba, ge, x, y);
        auto *dst = reinterpret_cast<std::uint16_t *>(rt.fb_base) + idx;
        if (rt.fb_format == 0u) *dst = pack_5650(d);
        else if (rt.fb_format == 1u) *dst = pack_5551(d);
        else *dst = pack_4444(d);
    }
}

inline std::uint32_t blend_src_alpha_fast(std::uint32_t src, std::uint32_t dst) noexcept {
    const std::uint32_t sa = src >> 24u;
    if (sa == 255u) return (dst & 0xFF000000u) | (src & 0x00FFFFFFu);
    if (sa == 0u) return dst;
    const std::uint32_t inv_sa = 255u - sa;
    const std::uint32_t sr = src & 0xFFu, sg = (src >> 8u) & 0xFFu, sb = (src >> 16u) & 0xFFu;
    const std::uint32_t dr = dst & 0xFFu, dg = (dst >> 8u) & 0xFFu, db = (dst >> 16u) & 0xFFu;
    std::uint32_t r = mul255(sr, sa) + mul255(dr, inv_sa);
    std::uint32_t g = mul255(sg, sa) + mul255(dg, inv_sa);
    std::uint32_t b = mul255(sb, sa) + mul255(db, inv_sa);
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (dst & 0xFF000000u) | (b << 16u) | (g << 8u) | r;
}

inline std::uint32_t read_stencil_from_fb(std::uint32_t dst_rgba, std::uint32_t fb_format) noexcept {
    if (fb_format == 0u) return 0u;
    const std::uint32_t a = (dst_rgba >> 24u) & 0xFFu;
    if (fb_format == 1u) return a >= 128u ? 0xFFu : 0u;
    return a;
}

inline std::uint32_t apply_stencil_op(std::uint32_t op, std::uint32_t fb_format,
                                      std::uint32_t cur, std::uint32_t ref) noexcept {
    switch (op & 7u) {
    case 0u: return cur;
    case 1u: return 0u;
    case 2u: return ref;
    case 3u: return (~cur) & 0xFFu;
    case 4u:
        if (fb_format == 0u) return 0u;
        if (fb_format == 1u) return 0xFFu;
        if (fb_format == 2u) return cur < 0xF0u ? (cur + 0x10u) : cur;
        return cur < 0xFFu ? (cur + 1u) : cur;
    case 5u:
        if (fb_format == 0u || fb_format == 1u) return 0u;
        if (fb_format == 2u) return cur >= 0x10u ? (cur - 0x10u) : cur;
        return cur > 0u ? (cur - 1u) : 0u;
    default: return cur;
    }
}

inline bool passes_color_test(const GeContext &ge, std::uint32_t rgba) noexcept {
    const std::uint32_t rgb = (rgba & 0x00FFFFFFu) & ge.color_test_mask;
    const std::uint32_t ref = ge.color_test_ref & ge.color_test_mask;
    switch (ge.color_test_func & 3u) {
    case 0u: return false;
    case 1u: return true;
    case 2u: return rgb == ref;
    default: return rgb != ref;
    }
}

inline std::uint32_t apply_logic_op(std::uint32_t op, std::uint32_t src, std::uint32_t dst) noexcept {
    const std::uint32_t s = src & 0x00FFFFFFu;
    const std::uint32_t d = dst & 0x00FFFFFFu;
    std::uint32_t r = s;
    switch (op & 0xFu) {
    case 0u: r = 0u; break;
    case 1u: r = s & d; break;
    case 2u: r = s & ~d; break;
    case 3u: r = s; break;
    case 4u: r = ~s & d; break;
    case 5u: r = d; break;
    case 6u: r = s ^ d; break;
    case 7u: r = s | d; break;
    case 8u: r = ~(s | d); break;
    case 9u: r = ~(s ^ d); break;
    case 10u: r = ~d; break;
    case 11u: r = s | ~d; break;
    case 12u: r = ~s; break;
    case 13u: r = ~s | d; break;
    case 14u: r = ~(s & d); break;
    default: r = 0x00FFFFFFu; break;
    }
    return (src & 0xFF000000u) | (r & 0x00FFFFFFu);
}

std::uint32_t blend_pixels(std::uint32_t src, std::uint32_t dst, const GeContext &ge) noexcept {
    if (ge.blend_op == 0u) {
        if (ge.blend_src == 2u && ge.blend_dst == 3u) {
            return blend_src_alpha_fast(src, dst);
        }
        if (ge.blend_dst == 10u && (ge.blend_fixb & 0x00FFFFFFu) == 0x00FFFFFFu) {
            if (ge.blend_src == 2u) {
                const std::uint32_t sa = src >> 24u;
                const std::uint32_t fa = sa * 2u + 1u;
                const std::uint32_t r = std::min<std::uint32_t>(255u, ((((src & 0xFFu) * 2u + 1u) * fa) >> 10u) + (dst & 0xFFu));
                const std::uint32_t g = std::min<std::uint32_t>(255u, (((((src >> 8u) & 0xFFu) * 2u + 1u) * fa) >> 10u) + ((dst >> 8u) & 0xFFu));
                const std::uint32_t b = std::min<std::uint32_t>(255u, (((((src >> 16u) & 0xFFu) * 2u + 1u) * fa) >> 10u) + ((dst >> 16u) & 0xFFu));
                return (dst & 0xFF000000u) | (b << 16u) | (g << 8u) | r;
            }
            if (ge.blend_src == 10u && (ge.blend_fixa & 0x00FFFFFFu) == 0x00FFFFFFu) {
                const std::uint32_t r = std::min<std::uint32_t>(255u, (src & 0xFFu) + (dst & 0xFFu));
                const std::uint32_t g = std::min<std::uint32_t>(255u, ((src >> 8u) & 0xFFu) + ((dst >> 8u) & 0xFFu));
                const std::uint32_t b = std::min<std::uint32_t>(255u, ((src >> 16u) & 0xFFu) + ((dst >> 16u) & 0xFFu));
                return (dst & 0xFF000000u) | (b << 16u) | (g << 8u) | r;
            }
        }
    }
    const auto channel = [](std::uint32_t c, unsigned shift) noexcept -> std::int32_t {
        return static_cast<std::int32_t>((c >> shift) & 0xFFu);
    };
    const std::int32_t sr = channel(src, 0u), sg = channel(src, 8u), sb = channel(src, 16u), sa = channel(src, 24u);
    const std::int32_t dr = channel(dst, 0u), dg = channel(dst, 8u), db = channel(dst, 16u), da = channel(dst, 24u);

    const auto factor = [&](std::uint32_t mode, bool is_src, std::uint32_t ch_idx) noexcept -> std::int32_t {
        const std::uint32_t shift = ch_idx * 8u;
        switch (mode) {
        case 0u: return is_src ? channel(dst, shift) : channel(src, shift);
        case 1u: return 255 - (is_src ? channel(dst, shift) : channel(src, shift));
        case 2u: return sa;
        case 3u: return 255 - sa;
        case 4u: return da;
        case 5u: return 255 - da;
        case 6u: return sa * 2;
        case 7u: return 255 - sa * 2;
        case 8u: return da * 2;
        case 9u: return 255 - da * 2;
        case 10u: return channel(is_src ? ge.blend_fixa : ge.blend_fixb, shift);
        default: return is_src ? 255 : 0;
        }
    };

    const auto term = [](std::int32_t c, std::int32_t f) noexcept -> std::int32_t {
        const std::int32_t mag = ((c * 2 + 1) * (std::abs(f) * 2 + 1)) >> 10;
        return f < 0 ? -mag : mag;
    };

    const auto combine = [&](std::int32_t s, std::int32_t d, std::int32_t fs, std::int32_t fd) noexcept {
        std::int32_t out = 0;
        switch (ge.blend_op) {
        case 0u: out = term(s, fs) + term(d, fd); break;
        case 1u: out = term(s, fs) - term(d, fd); break;
        case 2u: out = term(d, fd) - term(s, fs); break;
        case 3u: out = std::min(s, d); break;
        case 4u: out = std::max(s, d); break;
        case 5u: out = std::abs(s - d); break;
        default: out = term(s, fs) + term(d, fd); break;
        }
        return static_cast<std::uint32_t>(std::clamp(out, 0, 255));
    };

    const std::uint32_t r = combine(sr, dr, factor(ge.blend_src, true, 0u), factor(ge.blend_dst, false, 0u));
    const std::uint32_t g = combine(sg, dg, factor(ge.blend_src, true, 1u), factor(ge.blend_dst, false, 1u));
    const std::uint32_t b = combine(sb, db, factor(ge.blend_src, true, 2u), factor(ge.blend_dst, false, 2u));
    return (static_cast<std::uint32_t>(da) << 24u) | (b << 16u) | (g << 8u) | r;
}

inline std::uint32_t lerp_rgba8(std::uint32_t c0, std::uint32_t c1, std::uint32_t t) noexcept {
    const std::uint32_t it = 256u - t;
    const std::uint32_t rb = (((c0 & 0x00FF00FFu) * it + (c1 & 0x00FF00FFu) * t + 0x00800080u) >> 8u) & 0x00FF00FFu;
    const std::uint32_t ag =
        ((((c0 >> 8u) & 0x00FF00FFu) * it + ((c1 >> 8u) & 0x00FF00FFu) * t + 0x00800080u) & 0xFF00FF00u);
    return rb | ag;
}

struct FastSampler {
    const std::uint32_t *pixels{nullptr};
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t row_stride{};
    std::uint32_t w_mask{};
    std::uint32_t h_mask{};
    float w_f{};
    float h_f{};
    bool pow2_w{false};
    bool pow2_h{false};
    bool clamp_s{false};
    bool clamp_t{false};
    bool bilinear{false};

    FastSampler() noexcept = default;

    FastSampler(const std::uint32_t *px, std::uint32_t w, std::uint32_t h, std::uint32_t stride,
                const TextureState &ts) noexcept {
        if (px != nullptr && w != 0u && h != 0u && stride != 0u) {
            pixels = px;
            width = w;
            height = h;
            row_stride = stride;
            w_mask = width - 1u;
            h_mask = height - 1u;
            w_f = static_cast<float>(width);
            h_f = static_cast<float>(height);
            pow2_w = (width & w_mask) == 0u;
            pow2_h = (height & h_mask) == 0u;
            clamp_s = ts.wrap_s != 0u;
            clamp_t = ts.wrap_t != 0u;
            bilinear = ((ts.mag_filter & 1u) != 0u) || ((ts.min_filter & 1u) != 0u);
        }
    }

    explicit FastSampler(const DecodedTexture *tex, const TextureState &ts) noexcept
        : FastSampler(tex != nullptr && !tex->rgba.empty() ? tex->rgba.data() : nullptr,
                      tex != nullptr ? tex->width : 0u,
                      tex != nullptr ? tex->height : 0u,
                      tex != nullptr ? tex->width : 0u,
                      ts) {}

    inline std::uint32_t wrap_coord(std::int32_t ti, std::uint32_t dim, std::uint32_t mask,
                                    bool pow2, bool clamp) const noexcept {
        if (clamp) {
            if (ti <= 0) return 0u;
            const auto u = static_cast<std::uint32_t>(ti);
            return u >= dim ? mask : u;
        }
        if (pow2) return static_cast<std::uint32_t>(ti) & mask;
        const std::int32_t m = ti % static_cast<std::int32_t>(dim);
        return static_cast<std::uint32_t>(m < 0 ? m + static_cast<std::int32_t>(dim) : m);
    }

    inline std::uint32_t sample_texels(float tx_f, float ty_f) const noexcept {
        if (bilinear) {
            const float ux = tx_f - 0.5f;
            const float uy = ty_f - 0.5f;
            const std::int32_t ix0 = fast_floor_i(ux);
            const std::int32_t iy0 = fast_floor_i(uy);
            const auto fx = static_cast<std::uint32_t>((ux - static_cast<float>(ix0)) * 256.0f + 0.5f);
            const auto fy = static_cast<std::uint32_t>((uy - static_cast<float>(iy0)) * 256.0f + 0.5f);
            const std::uint32_t x0 = wrap_coord(ix0, width, w_mask, pow2_w, clamp_s);
            const std::uint32_t y0 = wrap_coord(iy0, height, h_mask, pow2_h, clamp_t);
            if (fx == 0u && fy == 0u) {
                return pixels[static_cast<std::size_t>(y0) * row_stride + x0];
            }
            const std::uint32_t x1 = wrap_coord(ix0 + 1, width, w_mask, pow2_w, clamp_s);
            const std::uint32_t y1 = wrap_coord(iy0 + 1, height, h_mask, pow2_h, clamp_t);
            const std::uint32_t *r0 = pixels + static_cast<std::size_t>(y0) * row_stride;
            const std::uint32_t *r1 = pixels + static_cast<std::size_t>(y1) * row_stride;
            const std::uint32_t top = lerp_rgba8(r0[x0], r0[x1], fx);
            const std::uint32_t bot = lerp_rgba8(r1[x0], r1[x1], fx);
            return lerp_rgba8(top, bot, fy);
        }
        std::uint32_t tx{};
        if (clamp_s) {
            if (tx_f <= 0.0f) tx = 0u;
            else if (tx_f >= w_f) tx = w_mask;
            else {
                tx = static_cast<std::uint32_t>(tx_f);
                if (tx >= width) tx = w_mask;
            }
        } else {
            const std::int32_t ti = fast_floor_i(tx_f);
            if (pow2_w) {
                tx = static_cast<std::uint32_t>(ti) & w_mask;
            } else {
                const std::int32_t m = ti % static_cast<std::int32_t>(width);
                tx = static_cast<std::uint32_t>(m < 0 ? m + static_cast<std::int32_t>(width) : m);
            }
        }
        std::uint32_t ty{};
        if (clamp_t) {
            if (ty_f <= 0.0f) ty = 0u;
            else if (ty_f >= h_f) ty = h_mask;
            else {
                ty = static_cast<std::uint32_t>(ty_f);
                if (ty >= height) ty = h_mask;
            }
        } else {
            const std::int32_t ti = fast_floor_i(ty_f);
            if (pow2_h) {
                ty = static_cast<std::uint32_t>(ti) & h_mask;
            } else {
                const std::int32_t m = ti % static_cast<std::int32_t>(height);
                ty = static_cast<std::uint32_t>(m < 0 ? m + static_cast<std::int32_t>(height) : m);
            }
        }
        return pixels[static_cast<std::size_t>(ty) * row_stride + tx];
    }

    inline std::uint32_t sample(float u, float v) const noexcept {
        return sample_texels(u * w_f, v * h_f);
    }
};

FastSampler resolve_sampler(const psprecomp::GuestMemory &mem, GeContext &ge) {
    if (!ge.texture.enabled || ge.clear_mode) return FastSampler{};
    // Zero-copy direct memory sampling for unswizzled RGBA8888 (e.g. VRAM render-to-texture / battle transitions).
    if (!ge.texture.swizzled && ge.texture.format == TextureFormat::Rgba8888 && ge.texture.address != 0u) {
        const std::uint32_t w = std::clamp<std::uint32_t>(ge.texture.width, 1u, 512u);
        const std::uint32_t h = std::clamp<std::uint32_t>(ge.texture.height, 1u, 512u);
        const std::uint32_t stride = ge.texture.buffer_width != 0u ? ge.texture.buffer_width : w;
        const std::size_t total_bytes = static_cast<std::size_t>(stride) * h * 4u;
        const std::uint8_t *raw = mem.raw_pointer(ge.texture.address, total_bytes);
        if (raw != nullptr && (reinterpret_cast<std::uintptr_t>(raw) & 3u) == 0u) {
            ++ge.stats.tex_cache_hits;
            return FastSampler(reinterpret_cast<const std::uint32_t *>(raw), w, h, stride, ge.texture);
        }
    }
    return FastSampler(get_bound_texture(mem, ge), ge.texture);
}

inline std::uint32_t apply_tex_fast(std::uint32_t vertex_rgba, std::uint32_t texel_rgba,
                                    const TextureState &ts) noexcept {
    if (!ts.color_double) {
        if (ts.function == 0u) { // MODULATE (overwhelmingly common)
            if (vertex_rgba == 0xFFFFFFFFu) {
                return ts.alpha_from_texture ? texel_rgba : (texel_rgba | 0xFF000000u);
            }
            const std::uint32_t r = mul255(vertex_rgba & 0xFFu, texel_rgba & 0xFFu);
            const std::uint32_t g = mul255((vertex_rgba >> 8u) & 0xFFu, (texel_rgba >> 8u) & 0xFFu);
            const std::uint32_t b = mul255((vertex_rgba >> 16u) & 0xFFu, (texel_rgba >> 16u) & 0xFFu);
            const std::uint32_t va = vertex_rgba >> 24u;
            const std::uint32_t a = ts.alpha_from_texture ? mul255(va, texel_rgba >> 24u) : va;
            return (a << 24u) | (b << 16u) | (g << 8u) | r;
        }
        if (ts.function == 3u) { // REPLACE
            return ts.alpha_from_texture ? texel_rgba : ((vertex_rgba & 0xFF000000u) | (texel_rgba & 0x00FFFFFFu));
        }
    }
    return apply_texture_function(vertex_rgba, texel_rgba, ts);
}

// Generic fragment writer (also used for CLEARMODE, stencil, color test, logic op, and points/lines).
void write_fragment_generic(psprecomp::GuestMemory &mem, const RenderTargets &rt, GeContext &ge,
                            std::int32_t x, std::int32_t y, std::uint16_t z16, std::uint32_t rgba) noexcept {
    if (x < ge.scissor_x1 || x > ge.scissor_x2 || y < ge.scissor_y1 || y > ge.scissor_y2) return;
    const bool fast_fb = rt.fb_base != nullptr && y <= rt.fb_max_y && x >= 0 && static_cast<std::uint32_t>(x) < rt.fb_stride;
    const bool fast_zb = rt.zb_base != nullptr && y <= rt.zb_max_y && x >= 0 && static_cast<std::uint32_t>(x) < rt.zb_stride;

    auto read_fb = [&]() noexcept -> std::uint32_t {
        if (fast_fb) return load_fb_fast(rt, x, y);
        const std::uint32_t addr = ge.fb_address + (static_cast<std::uint32_t>(y) * ge.fb_stride +
                                                    static_cast<std::uint32_t>(x)) * rt.fb_bpp;
        if (!mem.contains(addr, rt.fb_bpp)) return 0u;
        if (ge.fb_format == 3u) return mem.load32(addr);
        const std::uint16_t raw = mem.load16(addr);
        if (ge.fb_format == 0u) return expand_5650(raw);
        if (ge.fb_format == 1u) return expand_5551(raw);
        return expand_4444(raw);
    };
    auto write_fb_raw = [&](std::uint32_t color, bool apply_mask) noexcept {
        if (fast_fb) {
            if (rt.fb_format == 3u) {
                auto *dst = reinterpret_cast<std::uint32_t *>(rt.fb_base) +
                            static_cast<std::size_t>(y) * rt.fb_stride + static_cast<std::size_t>(x);
                if (apply_mask && ge.color_write_mask != 0u) {
                    color = (*dst & ge.color_write_mask) | (color & ~ge.color_write_mask);
                }
                *dst = color;
            } else {
                const std::uint32_t d = apply_dither_rgb(color, ge, x, y);
                auto *dst = reinterpret_cast<std::uint16_t *>(rt.fb_base) +
                            static_cast<std::size_t>(y) * rt.fb_stride + static_cast<std::size_t>(x);
                if (rt.fb_format == 0u) *dst = pack_5650(d);
                else if (rt.fb_format == 1u) *dst = pack_5551(d);
                else *dst = pack_4444(d);
            }
            return;
        }
        const std::uint32_t addr = ge.fb_address + (static_cast<std::uint32_t>(y) * ge.fb_stride +
                                                    static_cast<std::uint32_t>(x)) * rt.fb_bpp;
        if (!mem.contains(addr, rt.fb_bpp)) return;
        if (ge.fb_format == 3u) {
            if (apply_mask && ge.color_write_mask != 0u) {
                color = (mem.load32(addr) & ge.color_write_mask) | (color & ~ge.color_write_mask);
            }
            mem.store32(addr, color);
        } else {
            const std::uint16_t packed =
                ge.fb_format == 0u ? pack_5650(color) : (ge.fb_format == 1u ? pack_5551(color) : pack_4444(color));
            mem.store16(addr, packed);
        }
    };
    auto write_stencil_only = [&](std::uint32_t dst_rgba, std::uint32_t new_stencil) noexcept {
        if (ge.fb_format == 0u) return;
        const std::uint32_t pmska = (ge.color_write_mask >> 24u) & 0xFFu;
        const std::uint32_t old_a = (dst_rgba >> 24u) & 0xFFu;
        const std::uint32_t out_a = (new_stencil & ~pmska) | (old_a & pmska);
        write_fb_raw((dst_rgba & 0x00FFFFFFu) | (out_a << 24u), false);
    };

    if (ge.clear_mode) {
        if (ge.clear_color || ge.clear_alpha) {
            if (ge.clear_color && (ge.clear_alpha || ge.fb_format == 0u)) {
                write_fb_raw(rgba, false);
            } else {
                const std::uint32_t old = read_fb();
                std::uint32_t merged = old;
                if (ge.clear_color) merged = (merged & 0xFF000000u) | (rgba & 0x00FFFFFFu);
                if (ge.clear_alpha) merged = (merged & 0x00FFFFFFu) | (rgba & 0xFF000000u);
                write_fb_raw(merged, false);
            }
        }
        if (ge.clear_depth && ge.zb_stride != 0u) {
            if (fast_zb) {
                rt.zb_base[static_cast<std::size_t>(y) * rt.zb_stride + static_cast<std::size_t>(x)] = z16;
            } else {
                const std::uint32_t zaddr = ge.zb_address + (static_cast<std::uint32_t>(y) * ge.zb_stride +
                                                             static_cast<std::uint32_t>(x)) * 2u;
                if (mem.contains(zaddr, 2u)) mem.store16(zaddr, z16);
            }
        }
        ++ge.stats.pixels_written;
        return;
    }

    if (ge.color_test_enabled && !passes_color_test(ge, rgba)) return;

    if (ge.alpha_test_enabled) {
        const std::uint32_t a = ((rgba >> 24u) & 0xFFu) & ge.alpha_mask;
        const std::uint32_t ref = ge.alpha_ref & ge.alpha_mask;
        if (!passes_compare(ge.alpha_func, a, ref)) return;
    }

    const bool need_dst = ge.stencil_test_enabled || ge.blend_enabled || ge.logic_op_enabled || ge.color_write_mask != 0u;
    const std::uint32_t dst_rgba = need_dst ? read_fb() : 0u;
    std::uint32_t cur_stencil = ge.stencil_test_enabled ? read_stencil_from_fb(dst_rgba, ge.fb_format) : 0u;

    if (ge.stencil_test_enabled) {
        // PSP STENCILTEST compares (ref & mask) <func> (dst_stencil & mask).
        if (!passes_compare(ge.stencil_func, ge.stencil_ref & ge.stencil_mask, cur_stencil & ge.stencil_mask)) {
            const std::uint32_t next_s = apply_stencil_op(ge.stencil_sfail, ge.fb_format, cur_stencil, ge.stencil_ref);
            if (next_s != cur_stencil) write_stencil_only(dst_rgba, next_s);
            return;
        }
    }

    if (ge.depth_test_enabled && ge.zb_stride != 0u) {
        bool z_pass = true;
        if (fast_zb) {
            std::uint16_t &zp = rt.zb_base[static_cast<std::size_t>(y) * rt.zb_stride + static_cast<std::size_t>(x)];
            z_pass = passes_compare(ge.depth_func, z16, zp);
            if (z_pass && ge.depth_write_enabled) zp = z16;
        } else {
            const std::uint32_t zaddr = ge.zb_address + (static_cast<std::uint32_t>(y) * ge.zb_stride +
                                                         static_cast<std::uint32_t>(x)) * 2u;
            if (mem.contains(zaddr, 2u)) {
                z_pass = passes_compare(ge.depth_func, z16, mem.load16(zaddr));
                if (z_pass && ge.depth_write_enabled) mem.store16(zaddr, z16);
            }
        }
        if (!z_pass) {
            if (ge.stencil_test_enabled) {
                const std::uint32_t next_s =
                    apply_stencil_op(ge.stencil_zfail, ge.fb_format, cur_stencil, ge.stencil_ref);
                if (next_s != cur_stencil) write_stencil_only(dst_rgba, next_s);
            }
            return;
        }
    }

    std::uint32_t out_rgba = rgba;
    if (ge.blend_enabled) out_rgba = blend_pixels(rgba, dst_rgba, ge);
    if (ge.logic_op_enabled) out_rgba = apply_logic_op(ge.logic_op, out_rgba, dst_rgba);
    if (ge.stencil_test_enabled) {
        const std::uint32_t next_s = apply_stencil_op(ge.stencil_zpass, ge.fb_format, cur_stencil, ge.stencil_ref);
        out_rgba = (out_rgba & 0x00FFFFFFu) | (next_s << 24u);
    }
    write_fb_raw(out_rgba, true);
    ++ge.stats.pixels_written;
}

void rasterize_sprite(psprecomp::GuestMemory &mem, const RenderTargets &rt, GeContext &ge,
                      const FastSampler &sampler, const ScreenVertex &v0, const ScreenVertex &v1,
                      bool through) noexcept {
    const float min_x = std::min(v0.x, v1.x);
    const float max_x = std::max(v0.x, v1.x);
    const float min_y = std::min(v0.y, v1.y);
    const float max_y = std::max(v0.y, v1.y);

    const std::int32_t x0 = std::max(ge.scissor_x1, static_cast<std::int32_t>(std::ceil(min_x)));
    const std::int32_t x1 = std::min(ge.scissor_x2, static_cast<std::int32_t>(std::ceil(max_x)) - 1);
    const std::int32_t y0 = std::max(ge.scissor_y1, static_cast<std::int32_t>(std::ceil(min_y)));
    const std::int32_t y1 = std::min(ge.scissor_y2, static_cast<std::int32_t>(std::ceil(max_y)) - 1);
    if (x0 > x1 || y0 > y1) return;

    // PSP GU_SPRITES always takes flat color and depth from the SECOND vertex (v1).
    const std::uint32_t flat_color = v1.color;
    const auto z16 = static_cast<std::uint16_t>(std::clamp(v1.z, 0.0f, 65535.0f));
    const std::size_t span_w = static_cast<std::size_t>(x1 - x0 + 1);
    const bool fast_fb = rt.fb_base != nullptr && y1 <= rt.fb_max_y && x0 >= 0 &&
                         static_cast<std::uint32_t>(x1) < rt.fb_stride;
    const bool fast_zb = rt.zb_base != nullptr && y1 <= rt.zb_max_y && x0 >= 0 &&
                         static_cast<std::uint32_t>(x1) < rt.zb_stride;

    // Fast bulk clear path for CLEARMODE color+alpha (and optional depth).
    if (ge.clear_mode && fast_fb && ge.clear_color && (ge.clear_alpha || rt.fb_format == 0u)) {
        if (rt.fb_format == 3u) {
            for (std::int32_t y = y0; y <= y1; ++y) {
                auto *row = reinterpret_cast<std::uint32_t *>(rt.fb_base) + static_cast<std::size_t>(y) * rt.fb_stride + x0;
                std::fill_n(row, span_w, flat_color);
            }
        } else {
            const std::uint16_t packed =
                rt.fb_format == 0u ? pack_5650(flat_color)
                                   : (rt.fb_format == 1u ? pack_5551(flat_color) : pack_4444(flat_color));
            for (std::int32_t y = y0; y <= y1; ++y) {
                auto *row = reinterpret_cast<std::uint16_t *>(rt.fb_base) + static_cast<std::size_t>(y) * rt.fb_stride + x0;
                std::fill_n(row, span_w, packed);
            }
        }
        if (ge.clear_depth && fast_zb) {
            for (std::int32_t y = y0; y <= y1; ++y) {
                std::fill_n(rt.zb_base + static_cast<std::size_t>(y) * rt.zb_stride + x0, span_w, z16);
            }
        }
        ge.stats.pixels_written += span_w * static_cast<std::uint64_t>(y1 - y0 + 1);
        ++ge.stats.sprites;
        return;
    }

    const float dx = v1.x - v0.x;
    const float dy = v1.y - v0.y;
    const float du = v1.u - v0.u;
    const float dv = v1.v - v0.v;
    const float du_dx = (through && std::fabs(dx) == std::fabs(du) && dx != 0.0f)
        ? ((dx * du >= 0.0f) ? 1.0f : -1.0f)
        : (std::fabs(dx) > 1e-6f ? (du / dx) : 0.0f);
    const float dv_dy = (through && std::fabs(dy) == std::fabs(dv) && dy != 0.0f)
        ? ((dy * dv >= 0.0f) ? 1.0f : -1.0f)
        : (std::fabs(dy) > 1e-6f ? (dv / dy) : 0.0f);
    const float u_start = v0.u + (static_cast<float>(x0) + 0.5f - v0.x) * du_dx;
    const float v_start = v0.v + (static_cast<float>(y0) + 0.5f - v0.y) * dv_dy;

    const bool stencil_fast = ge.stencil_test_enabled &&
                              (rt.fb_format == 3u || rt.fb_format == 0u) &&
                              ge.stencil_func == 1u &&
                              ge.stencil_zpass <= 2u &&
                              (!ge.depth_test_enabled || ge.stencil_zfail == 0u);
    const bool complex_ops = (ge.stencil_test_enabled && !stencil_fast) ||
                             ge.color_test_enabled || ge.logic_op_enabled;
    const std::uint32_t flat_spec = v1.spec;
    if (ge.clear_mode || !fast_fb || complex_ops) {
        float v = v_start;
        for (std::int32_t y = y0; y <= y1; ++y, v += dv_dy) {
            float u = u_start;
            for (std::int32_t x = x0; x <= x1; ++x, u += du_dx) {
                std::uint32_t rgba = flat_color;
                if (sampler.pixels != nullptr) {
                    const std::uint32_t texel = through ? sampler.sample_texels(u, v) : sampler.sample(u, v);
                    rgba = apply_tex_fast(flat_color, texel, ge.texture);
                }
                if (flat_spec != 0u) rgba = add_specular_rgb(rgba, flat_spec);
                write_fragment_generic(mem, rt, ge, x, y, z16, rgba);
            }
        }
        ++ge.stats.sprites;
        return;
    }

    const bool has_tex = sampler.pixels != nullptr;
    const bool do_alpha = ge.alpha_test_enabled;
    const bool do_depth = ge.depth_test_enabled && fast_zb;
    const bool early_z = do_depth && !do_alpha;
    const bool do_zwrite = ge.depth_write_enabled;
    const bool fb_is_8888 = (rt.fb_format == 3u);
    const bool blend_is_replace = ge.blend_enabled && (fb_is_8888 || rt.fb_format == 0u) &&
                                  ge.blend_op == 0u &&
                                  ge.blend_src == 10u && (ge.blend_fixa & 0x00FFFFFFu) == 0x00FFFFFFu &&
                                  ge.blend_dst == 10u && (ge.blend_fixb & 0x00FFFFFFu) == 0x000000u;
    const bool do_blend = ge.blend_enabled && !blend_is_replace;
    const bool fast_src_alpha = do_blend && ge.blend_op == 0u && ge.blend_src == 2u && ge.blend_dst == 3u;
    const bool stencil_keep_alpha = stencil_fast && fb_is_8888 && ge.stencil_zpass == 0u;
    const bool stencil_set_alpha = stencil_fast && fb_is_8888 && (ge.stencil_zpass == 1u || ge.stencil_zpass == 2u);
    const std::uint32_t stencil_alpha_bits =
        (ge.stencil_zpass == 2u) ? ((ge.stencil_ref & 0xFFu) << 24u) : 0u;
    const std::uint32_t color_mask =
        ge.color_write_mask |
        (((stencil_keep_alpha && !do_blend) || (blend_is_replace && fb_is_8888 && !stencil_set_alpha)) ? 0xFF000000u : 0u);
    const std::uint32_t alpha_ref_masked = ge.alpha_ref & ge.alpha_mask;
    std::uint64_t written = 0u;

    float v = v_start;
    for (std::int32_t y = y0; y <= y1; ++y, v += dv_dy) {
        float u = u_start;
        auto *fb_row32 = fb_is_8888
            ? (reinterpret_cast<std::uint32_t *>(rt.fb_base) + static_cast<std::size_t>(y) * rt.fb_stride)
            : nullptr;
        std::uint16_t *zb_row = do_depth ? (rt.zb_base + static_cast<std::size_t>(y) * rt.zb_stride) : nullptr;

        for (std::int32_t x = x0; x <= x1; ++x, u += du_dx) {
            if (early_z) {
                if (!passes_compare(ge.depth_func, z16, zb_row[x])) continue;
            }
            std::uint32_t rgba = flat_color;
            if (has_tex) {
                const std::uint32_t texel = through ? sampler.sample_texels(u, v) : sampler.sample(u, v);
                rgba = apply_tex_fast(flat_color, texel, ge.texture);
            }
            if (flat_spec != 0u) rgba = add_specular_rgb(rgba, flat_spec);
            if (do_alpha) {
                if (!passes_compare(ge.alpha_func, ((rgba >> 24u) & 0xFFu) & ge.alpha_mask, alpha_ref_masked))
                    continue;
                if (do_depth) {
                    if (!passes_compare(ge.depth_func, z16, zb_row[x])) continue;
                }
            }
            if (do_depth && do_zwrite) zb_row[x] = z16;

            if (fb_is_8888) {
                std::uint32_t out = rgba;
                std::uint32_t dst = 0u;
                const bool loaded_dst = do_blend || color_mask != 0u;
                if (loaded_dst) dst = fb_row32[x];
                if (do_blend) {
                    out = fast_src_alpha ? blend_src_alpha_fast(rgba, dst) : blend_pixels(rgba, dst, ge);
                }
                if (stencil_set_alpha) out = (out & 0x00FFFFFFu) | stencil_alpha_bits;
                if (color_mask != 0u) out = (dst & color_mask) | (out & ~color_mask);
                fb_row32[x] = out;
            } else {
                std::uint32_t out = rgba;
                if (do_blend) {
                    const std::uint32_t dst = load_fb_fast(rt, x, y);
                    out = fast_src_alpha ? blend_src_alpha_fast(rgba, dst) : blend_pixels(rgba, dst, ge);
                }
                store_fb_fast(rt, ge, x, y, out);
            }
            ++written;
        }
    }
    ge.stats.pixels_written += written;
    ++ge.stats.sprites;
}

void rasterize_triangle(psprecomp::GuestMemory &mem, const RenderTargets &rt, GeContext &ge,
                        const FastSampler &sampler, const ScreenVertex &a, const ScreenVertex &b,
                        const ScreenVertex &c, bool through) noexcept {
    // PSP flat shading always takes color (and specular) from the last vertex (c) before winding normalization.
    const std::uint32_t flat_vcolor = c.color;
    const std::uint32_t flat_vspec = c.spec;

    // Snap vertices to PSP 16.4 fixed-point subpixel grid for crack-free top-left edge evaluation.
    std::int64_t ax = snap_fp4(a.x), ay = snap_fp4(a.y);
    std::int64_t bx = snap_fp4(b.x), by = snap_fp4(b.y);
    std::int64_t cx = snap_fp4(c.x), cy = snap_fp4(c.y);
    std::int64_t area2 = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (area2 == 0) return;

    // PSP hardware disables back-face culling in THROUGH mode (VTYPE bit 23 = 1).
    if (!through && ge.cull_enabled && !ge.clear_mode) {
        if ((ge.cull_cw && area2 > 0) || (!ge.cull_cw && area2 < 0)) return;
    }

    const ScreenVertex *va = &a;
    const ScreenVertex *vb = &b;
    const ScreenVertex *vc = &c;
    if (area2 < 0) {
        std::swap(bx, cx);
        std::swap(by, cy);
        std::swap(vb, vc);
        area2 = -area2;
    }

    const std::int64_t min_x_fp = std::min({ax, bx, cx});
    const std::int64_t max_x_fp = std::max({ax, bx, cx});
    const std::int64_t min_y_fp = std::min({ay, by, cy});
    const std::int64_t max_y_fp = std::max({ay, by, cy});

    const std::int32_t x0 = std::max<std::int32_t>(ge.scissor_x1, static_cast<std::int32_t>((min_x_fp - 8) >> 4));
    const std::int32_t x1 = std::min<std::int32_t>(ge.scissor_x2, static_cast<std::int32_t>((max_x_fp + 8) >> 4));
    const std::int32_t y0 = std::max<std::int32_t>(ge.scissor_y1, static_cast<std::int32_t>((min_y_fp - 8) >> 4));
    const std::int32_t y1 = std::min<std::int32_t>(ge.scissor_y2, static_cast<std::int32_t>((max_y_fp + 8) >> 4));
    if (x0 > x1 || y0 > y1) return;

    const std::int64_t dx0 = cx - bx, dy0 = cy - by; // edge vb -> vc (opposite va)
    const std::int64_t dx1 = ax - cx, dy1 = ay - cy; // edge vc -> va (opposite vb)
    const std::int64_t dx2 = bx - ax, dy2 = by - ay; // edge va -> vb (opposite vc)

    const auto top_left_bias = [](std::int64_t dx, std::int64_t dy) noexcept -> std::int64_t {
        return (dy < 0 || (dy == 0 && dx > 0)) ? 0 : -1;
    };
    const std::int64_t bias0 = top_left_bias(dx0, dy0);
    const std::int64_t bias1 = top_left_bias(dx1, dy1);
    const std::int64_t bias2 = top_left_bias(dx2, dy2);

    const std::int64_t start_px = static_cast<std::int64_t>(x0) * 16 + 8;
    const std::int64_t start_py = static_cast<std::int64_t>(y0) * 16 + 8;
    const std::int64_t e0_raw = dx0 * (start_py - by) - dy0 * (start_px - bx);
    const std::int64_t e1_raw = dx1 * (start_py - cy) - dy1 * (start_px - cx);
    const std::int64_t e2_raw = dx2 * (start_py - ay) - dy2 * (start_px - ax);
    std::int64_t e0_row = e0_raw + bias0;
    std::int64_t e1_row = e1_raw + bias1;
    std::int64_t e2_row = e2_raw + bias2;

    const std::int64_t de0_dx = -dy0 * 16, de0_dy = dx0 * 16;
    const std::int64_t de1_dx = -dy1 * 16, de1_dy = dx1 * 16;
    const std::int64_t de2_dx = -dy2 * 16, de2_dy = dx2 * 16;

    const float inv_area = 1.0f / static_cast<float>(area2);
    const float w0_start = static_cast<float>(e0_raw) * inv_area;
    const float w1_start = static_cast<float>(e1_raw) * inv_area;
    const float dw0_dx = static_cast<float>(de0_dx) * inv_area;
    const float dw0_dy = static_cast<float>(de0_dy) * inv_area;
    const float dw1_dx = static_cast<float>(de1_dx) * inv_area;
    const float dw1_dy = static_cast<float>(de1_dy) * inv_area;

    // Incremental Z
    const float z_ac = va->z - vc->z, z_bc = vb->z - vc->z;
    const float dz_dx = dw0_dx * z_ac + dw1_dx * z_bc;
    const float dz_dy = dw0_dy * z_ac + dw1_dy * z_bc;
    float z_row = vc->z + w0_start * z_ac + w1_start * z_bc;

    // Incremental UV (affine vs perspective-correct)
    const bool has_tex = sampler.pixels != nullptr;
    const bool affine = !has_tex || (std::fabs(va->inv_w - vb->inv_w) < 1e-6f && std::fabs(va->inv_w - vc->inv_w) < 1e-6f);
    float uw_row = 0.0f, duw_dx = 0.0f, duw_dy = 0.0f;
    float vw_row = 0.0f, dvw_dx = 0.0f, dvw_dy = 0.0f;
    float iw_row = 1.0f, diw_dx = 0.0f, diw_dy = 0.0f;
    if (has_tex) {
        if (affine) {
            const float u_ac = va->u - vc->u, u_bc = vb->u - vc->u;
            const float v_ac = va->v - vc->v, v_bc = vb->v - vc->v;
            duw_dx = dw0_dx * u_ac + dw1_dx * u_bc;
            duw_dy = dw0_dy * u_ac + dw1_dy * u_bc;
            dvw_dx = dw0_dx * v_ac + dw1_dx * v_bc;
            dvw_dy = dw0_dy * v_ac + dw1_dy * v_bc;
            uw_row = vc->u + w0_start * u_ac + w1_start * u_bc;
            vw_row = vc->v + w0_start * v_ac + w1_start * v_bc;
        } else {
            const float auw = va->u * va->inv_w, buw = vb->u * vb->inv_w, cuw = vc->u * vc->inv_w;
            const float avw = va->v * va->inv_w, bvw = vb->v * vb->inv_w, cvw = vc->v * vc->inv_w;
            const float uw_ac = auw - cuw, uw_bc = buw - cuw;
            const float vw_ac = avw - cvw, vw_bc = bvw - cvw;
            const float iw_ac = va->inv_w - vc->inv_w, iw_bc = vb->inv_w - vc->inv_w;
            duw_dx = dw0_dx * uw_ac + dw1_dx * uw_bc;
            duw_dy = dw0_dy * uw_ac + dw1_dy * uw_bc;
            dvw_dx = dw0_dx * vw_ac + dw1_dx * vw_bc;
            dvw_dy = dw0_dy * vw_ac + dw1_dy * vw_bc;
            diw_dx = dw0_dx * iw_ac + dw1_dx * iw_bc;
            diw_dy = dw0_dy * iw_ac + dw1_dy * iw_bc;
            uw_row = cuw + w0_start * uw_ac + w1_start * uw_bc;
            vw_row = cvw + w0_start * vw_ac + w1_start * vw_bc;
            iw_row = vc->inv_w + w0_start * iw_ac + w1_start * iw_bc;
        }
    }

    // Incremental Gouraud color (skip completely when flat or all 3 vertex colors match!)
    const bool flat_color = !ge.shade_gouraud || (va->color == vb->color && va->color == vc->color);
    float r_row = 0.0f, dr_dx = 0.0f, dr_dy = 0.0f;
    float g_row = 0.0f, dg_dx = 0.0f, dg_dy = 0.0f;
    float b_row = 0.0f, db_dx = 0.0f, db_dy = 0.0f;
    float a_row = 0.0f, da_dx = 0.0f, da_dy = 0.0f;
    if (!flat_color) {
        const float ar = static_cast<float>(va->color & 0xFFu), br = static_cast<float>(vb->color & 0xFFu), cr = static_cast<float>(vc->color & 0xFFu);
        const float ag = static_cast<float>((va->color >> 8u) & 0xFFu), bg = static_cast<float>((vb->color >> 8u) & 0xFFu), cg = static_cast<float>((vc->color >> 8u) & 0xFFu);
        const float ab = static_cast<float>((va->color >> 16u) & 0xFFu), bb = static_cast<float>((vb->color >> 16u) & 0xFFu), cb = static_cast<float>((vc->color >> 16u) & 0xFFu);
        const float aa = static_cast<float>((va->color >> 24u) & 0xFFu), ba = static_cast<float>((vb->color >> 24u) & 0xFFu), ca = static_cast<float>((vc->color >> 24u) & 0xFFu);
        dr_dx = dw0_dx * (ar - cr) + dw1_dx * (br - cr); dr_dy = dw0_dy * (ar - cr) + dw1_dy * (br - cr);
        dg_dx = dw0_dx * (ag - cg) + dw1_dx * (bg - cg); dg_dy = dw0_dy * (ag - cg) + dw1_dy * (bg - cg);
        db_dx = dw0_dx * (ab - cb) + dw1_dx * (bb - cb); db_dy = dw0_dy * (ab - cb) + dw1_dy * (bb - cb);
        da_dx = dw0_dx * (aa - ca) + dw1_dx * (ba - ca); da_dy = dw0_dy * (aa - ca) + dw1_dy * (ba - ca);
        r_row = cr + 0.5f + w0_start * (ar - cr) + w1_start * (br - cr);
        g_row = cg + 0.5f + w0_start * (ag - cg) + w1_start * (bg - cg);
        b_row = cb + 0.5f + w0_start * (ab - cb) + w1_start * (bb - cb);
        a_row = ca + 0.5f + w0_start * (aa - ca) + w1_start * (ba - ca);
    }

    // Incremental separate specular color (skipped completely unless at least one vertex has non-zero specular!)
    const bool has_spec = (va->spec | vb->spec | vc->spec) != 0u;
    const bool flat_spec = !has_spec || !ge.shade_gouraud || (va->spec == vb->spec && va->spec == vc->spec);
    float sr_row = 0.0f, dsr_dx = 0.0f, dsr_dy = 0.0f;
    float sg_row = 0.0f, dsg_dx = 0.0f, dsg_dy = 0.0f;
    float sb_row = 0.0f, dsb_dx = 0.0f, dsb_dy = 0.0f;
    if (has_spec && !flat_spec) {
        const float asr = static_cast<float>(va->spec & 0xFFu), bsr = static_cast<float>(vb->spec & 0xFFu), csr = static_cast<float>(vc->spec & 0xFFu);
        const float asg = static_cast<float>((va->spec >> 8u) & 0xFFu), bsg = static_cast<float>((vb->spec >> 8u) & 0xFFu), csg = static_cast<float>((vc->spec >> 8u) & 0xFFu);
        const float asb = static_cast<float>((va->spec >> 16u) & 0xFFu), bsb = static_cast<float>((vb->spec >> 16u) & 0xFFu), csb = static_cast<float>((vc->spec >> 16u) & 0xFFu);
        dsr_dx = dw0_dx * (asr - csr) + dw1_dx * (bsr - csr); dsr_dy = dw0_dy * (asr - csr) + dw1_dy * (bsr - csr);
        dsg_dx = dw0_dx * (asg - csg) + dw1_dx * (bsg - csg); dsg_dy = dw0_dy * (asg - csg) + dw1_dy * (bsg - csg);
        dsb_dx = dw0_dx * (asb - csb) + dw1_dx * (bsb - csb); dsb_dy = dw0_dy * (asb - csb) + dw1_dy * (bsb - csb);
        sr_row = csr + 0.5f + w0_start * (asr - csr) + w1_start * (bsr - csr);
        sg_row = csg + 0.5f + w0_start * (asg - csg) + w1_start * (bsg - csg);
        sb_row = csb + 0.5f + w0_start * (asb - csb) + w1_start * (bsb - csb);
    }

    const bool stencil_fast = ge.stencil_test_enabled &&
                              (rt.fb_format == 3u || rt.fb_format == 0u) &&
                              ge.stencil_func == 1u &&
                              ge.stencil_zpass <= 2u &&
                              (!ge.depth_test_enabled || ge.stencil_zfail == 0u);
    const bool complex_ops = (ge.stencil_test_enabled && !stencil_fast) ||
                             ge.color_test_enabled || ge.logic_op_enabled;
    const bool fast_fb = !ge.clear_mode && !complex_ops && rt.fb_base != nullptr && y1 <= rt.fb_max_y && x0 >= 0 &&
                         static_cast<std::uint32_t>(x1) < rt.fb_stride;
    const bool fast_zb = rt.zb_base != nullptr && y1 <= rt.zb_max_y && x0 >= 0 &&
                         static_cast<std::uint32_t>(x1) < rt.zb_stride;
    const bool do_alpha = ge.alpha_test_enabled;
    const bool do_depth = ge.depth_test_enabled && fast_zb;
    const bool early_z = do_depth && !do_alpha;
    const bool do_zwrite = ge.depth_write_enabled;
    const bool fb_is_8888 = (rt.fb_format == 3u);
    const bool blend_is_replace = ge.blend_enabled && (fb_is_8888 || rt.fb_format == 0u) &&
                                  ge.blend_op == 0u &&
                                  ge.blend_src == 10u && (ge.blend_fixa & 0x00FFFFFFu) == 0x00FFFFFFu &&
                                  ge.blend_dst == 10u && (ge.blend_fixb & 0x00FFFFFFu) == 0x000000u;
    const bool do_blend = ge.blend_enabled && !blend_is_replace;
    const bool fast_src_alpha = do_blend && ge.blend_op == 0u && ge.blend_src == 2u && ge.blend_dst == 3u;
    const bool stencil_keep_alpha = stencil_fast && fb_is_8888 && ge.stencil_zpass == 0u;
    const bool stencil_set_alpha = stencil_fast && fb_is_8888 && (ge.stencil_zpass == 1u || ge.stencil_zpass == 2u);
    const std::uint32_t stencil_alpha_bits =
        (ge.stencil_zpass == 2u) ? ((ge.stencil_ref & 0xFFu) << 24u) : 0u;
    const std::uint32_t color_mask =
        ge.color_write_mask |
        (((stencil_keep_alpha && !do_blend) || (blend_is_replace && fb_is_8888 && !stencil_set_alpha)) ? 0xFF000000u : 0u);
    const std::uint32_t alpha_ref_masked = ge.alpha_ref & ge.alpha_mask;
    std::uint64_t written = 0u;

    for (std::int32_t y = y0; y <= y1; ++y) {
        std::int64_t e0 = e0_row, e1 = e1_row, e2 = e2_row;
        float z = z_row;
        float uw = uw_row, vw = vw_row, iw = iw_row;
        float cr = r_row, cg = g_row, cb = b_row, ca = a_row;
        float sr = sr_row, sg = sg_row, sb = sb_row;
        auto *fb_row32 = (fast_fb && fb_is_8888)
            ? (reinterpret_cast<std::uint32_t *>(rt.fb_base) + static_cast<std::size_t>(y) * rt.fb_stride)
            : nullptr;
        std::uint16_t *zb_row = do_depth ? (rt.zb_base + static_cast<std::size_t>(y) * rt.zb_stride) : nullptr;
        bool entered = false;

        for (std::int32_t x = x0; x <= x1; ++x) {
            if ((e0 | e1 | e2) >= 0) {
                entered = true;
                const auto z16 = static_cast<std::uint16_t>(z <= 0.0f ? 0.0f : (z >= 65535.0f ? 65535.0f : z));

                if (fast_fb) {
                    if (early_z && !passes_compare(ge.depth_func, z16, zb_row[x])) {
                        // Early-Z reject: skip perspective divide, texture sample, color interp, and blend!
                    } else {
                        std::uint32_t rgba = flat_vcolor;
                        if (!flat_color) {
                            const auto ir = static_cast<std::uint32_t>(std::clamp(cr, 0.0f, 255.0f));
                            const auto ig = static_cast<std::uint32_t>(std::clamp(cg, 0.0f, 255.0f));
                            const auto ib = static_cast<std::uint32_t>(std::clamp(cb, 0.0f, 255.0f));
                            const auto ia = static_cast<std::uint32_t>(std::clamp(ca, 0.0f, 255.0f));
                            rgba = (ia << 24u) | (ib << 16u) | (ig << 8u) | ir;
                        }
                        if (has_tex) {
                            float u{}, v{};
                            if (affine) {
                                u = uw;
                                v = vw;
                            } else {
                                const float inv_d = std::fabs(iw) > 1e-7f ? (1.0f / iw) : 1.0f;
                                u = uw * inv_d;
                                v = vw * inv_d;
                            }
                            const std::uint32_t texel = through ? sampler.sample_texels(u, v) : sampler.sample(u, v);
                            rgba = apply_tex_fast(rgba, texel, ge.texture);
                        }
                        if (has_spec) {
                            std::uint32_t sp = flat_vspec;
                            if (!flat_spec) {
                                const auto isr = static_cast<std::uint32_t>(std::clamp(sr, 0.0f, 255.0f));
                                const auto isg = static_cast<std::uint32_t>(std::clamp(sg, 0.0f, 255.0f));
                                const auto isb = static_cast<std::uint32_t>(std::clamp(sb, 0.0f, 255.0f));
                                sp = (isb << 16u) | (isg << 8u) | isr;
                            }
                            rgba = add_specular_rgb(rgba, sp);
                        }
                        bool alive = true;
                        if (do_alpha) {
                            if (!passes_compare(ge.alpha_func, ((rgba >> 24u) & 0xFFu) & ge.alpha_mask, alpha_ref_masked)) {
                                alive = false;
                            } else if (do_depth && !passes_compare(ge.depth_func, z16, zb_row[x])) {
                                alive = false;
                            }
                        }
                        if (alive) {
                            if (do_depth && do_zwrite) zb_row[x] = z16;
                            if (fb_is_8888) {
                                std::uint32_t out = rgba;
                                std::uint32_t dst = 0u;
                                if (do_blend || color_mask != 0u) dst = fb_row32[x];
                                if (do_blend) {
                                    out = fast_src_alpha ? blend_src_alpha_fast(rgba, dst) : blend_pixels(rgba, dst, ge);
                                }
                                if (stencil_set_alpha) out = (out & 0x00FFFFFFu) | stencil_alpha_bits;
                                if (color_mask != 0u) out = (dst & color_mask) | (out & ~color_mask);
                                fb_row32[x] = out;
                            } else {
                                std::uint32_t out = rgba;
                                if (do_blend) {
                                    const std::uint32_t dst = load_fb_fast(rt, x, y);
                                    out = fast_src_alpha ? blend_src_alpha_fast(rgba, dst) : blend_pixels(rgba, dst, ge);
                                }
                                store_fb_fast(rt, ge, x, y, out);
                            }
                            ++written;
                        }
                    }
                } else {
                    std::uint32_t rgba = flat_vcolor;
                    if (!flat_color) {
                        const auto ir = static_cast<std::uint32_t>(std::clamp(cr, 0.0f, 255.0f));
                        const auto ig = static_cast<std::uint32_t>(std::clamp(cg, 0.0f, 255.0f));
                        const auto ib = static_cast<std::uint32_t>(std::clamp(cb, 0.0f, 255.0f));
                        const auto ia = static_cast<std::uint32_t>(std::clamp(ca, 0.0f, 255.0f));
                        rgba = (ia << 24u) | (ib << 16u) | (ig << 8u) | ir;
                    }
                    if (has_tex) {
                        const float inv_d = affine ? 1.0f : (std::fabs(iw) > 1e-7f ? (1.0f / iw) : 1.0f);
                        const float u = uw * inv_d, v = vw * inv_d;
                        const std::uint32_t texel = through ? sampler.sample_texels(u, v) : sampler.sample(u, v);
                        rgba = apply_tex_fast(rgba, texel, ge.texture);
                    }
                    if (has_spec) {
                        std::uint32_t sp = flat_vspec;
                        if (!flat_spec) {
                            const auto isr = static_cast<std::uint32_t>(std::clamp(sr, 0.0f, 255.0f));
                            const auto isg = static_cast<std::uint32_t>(std::clamp(sg, 0.0f, 255.0f));
                            const auto isb = static_cast<std::uint32_t>(std::clamp(sb, 0.0f, 255.0f));
                            sp = (isb << 16u) | (isg << 8u) | isr;
                        }
                        rgba = add_specular_rgb(rgba, sp);
                    }
                    write_fragment_generic(mem, rt, ge, x, y, z16, rgba);
                }
            } else if (entered) {
                break; // Convex triangle: exited right edge on this scanline.
            }

            e0 += de0_dx;
            e1 += de1_dx;
            e2 += de2_dx;
            z += dz_dx;
            if (has_tex) {
                uw += duw_dx;
                vw += dvw_dx;
                if (!affine) iw += diw_dx;
            }
            if (!flat_color) {
                cr += dr_dx;
                cg += dg_dx;
                cb += db_dx;
                ca += da_dx;
            }
            if (has_spec && !flat_spec) {
                sr += dsr_dx;
                sg += dsg_dx;
                sb += dsb_dx;
            }
        }

        e0_row += de0_dy;
        e1_row += de1_dy;
        e2_row += de2_dy;
        z_row += dz_dy;
        if (has_tex) {
            uw_row += duw_dy;
            vw_row += dvw_dy;
            if (!affine) iw_row += diw_dy;
        }
        if (!flat_color) {
            r_row += dr_dy;
            g_row += dg_dy;
            b_row += db_dy;
            a_row += da_dy;
        }
        if (has_spec && !flat_spec) {
            sr_row += dsr_dy;
            sg_row += dsg_dy;
            sb_row += dsb_dy;
        }
    }

    ge.stats.pixels_written += written;
    ++ge.stats.triangles;
}

std::uint32_t interpolate_color_2(std::uint32_t c0, std::uint32_t c1, float t) noexcept {
    const float w0 = 1.0f - t;
    const auto interp = [&](unsigned shift) noexcept {
        const float v = static_cast<float>((c0 >> shift) & 0xFFu) * w0 +
                        static_cast<float>((c1 >> shift) & 0xFFu) * t;
        return static_cast<std::uint32_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
    };
    return (interp(24u) << 24u) | (interp(16u) << 16u) | (interp(8u) << 8u) | interp(0u);
}

void rasterize_line(psprecomp::GuestMemory &mem, const RenderTargets &rt, GeContext &ge,
                    const FastSampler &sampler, const ScreenVertex &a, const ScreenVertex &b,
                    bool through) noexcept {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float adx = std::fabs(dx);
    const float ady = std::fabs(dy);

    // Quick scissor bounding-box reject before stepping.
    const float min_lx = std::min(a.x, b.x);
    const float max_lx = std::max(a.x, b.x);
    const float min_ly = std::min(a.y, b.y);
    const float max_ly = std::max(a.y, b.y);
    if (max_lx + 1.0f < static_cast<float>(ge.scissor_x1) || min_lx - 1.0f > static_cast<float>(ge.scissor_x2) ||
        max_ly + 1.0f < static_cast<float>(ge.scissor_y1) || min_ly - 1.0f > static_cast<float>(ge.scissor_y2)) {
        ++ge.stats.lines;
        return;
    }

    const bool stencil_fast = ge.stencil_test_enabled &&
                              (rt.fb_format == 3u || rt.fb_format == 0u) &&
                              ge.stencil_func == 1u &&
                              ge.stencil_zpass <= 2u &&
                              (!ge.depth_test_enabled || ge.stencil_zfail == 0u);
    const bool complex_ops = (ge.stencil_test_enabled && !stencil_fast) ||
                             ge.color_test_enabled || ge.logic_op_enabled;
    const bool can_fast_fb = !ge.clear_mode && !complex_ops && rt.fb_base != nullptr &&
                             ge.scissor_x1 >= 0 && ge.scissor_y1 >= 0 &&
                             ge.scissor_y2 <= rt.fb_max_y &&
                             static_cast<std::uint32_t>(ge.scissor_x2) < rt.fb_stride;
    const bool can_fast_zb = rt.zb_base != nullptr && ge.scissor_x1 >= 0 && ge.scissor_y1 >= 0 &&
                             ge.scissor_y2 <= rt.zb_max_y &&
                             static_cast<std::uint32_t>(ge.scissor_x2) < rt.zb_stride;
    const bool do_alpha = ge.alpha_test_enabled;
    const bool do_depth = ge.depth_test_enabled && can_fast_zb;
    const bool do_zwrite = ge.depth_write_enabled;
    const bool fb_is_8888 = (rt.fb_format == 3u);
    const bool blend_is_replace = ge.blend_enabled && (fb_is_8888 || rt.fb_format == 0u) &&
                                  ge.blend_op == 0u &&
                                  ge.blend_src == 10u && (ge.blend_fixa & 0x00FFFFFFu) == 0x00FFFFFFu &&
                                  ge.blend_dst == 10u && (ge.blend_fixb & 0x00FFFFFFu) == 0x000000u;
    const bool do_blend = ge.blend_enabled && !blend_is_replace;
    const bool fast_src_alpha = do_blend && ge.blend_op == 0u && ge.blend_src == 2u && ge.blend_dst == 3u;
    const bool stencil_keep_alpha = stencil_fast && fb_is_8888 && ge.stencil_zpass == 0u;
    const bool stencil_set_alpha = stencil_fast && fb_is_8888 && (ge.stencil_zpass == 1u || ge.stencil_zpass == 2u);
    const std::uint32_t stencil_alpha_bits =
        (ge.stencil_zpass == 2u) ? ((ge.stencil_ref & 0xFFu) << 24u) : 0u;
    const std::uint32_t color_mask =
        ge.color_write_mask |
        (((stencil_keep_alpha && !do_blend) || (blend_is_replace && fb_is_8888 && !stencil_set_alpha)) ? 0xFF000000u : 0u);
    const std::uint32_t alpha_ref_masked = ge.alpha_ref & ge.alpha_mask;
    std::uint64_t written = 0u;

    auto emit_frag = [&](std::int32_t x, std::int32_t y, std::uint16_t z16, std::uint32_t rgba) noexcept {
        if (x < ge.scissor_x1 || x > ge.scissor_x2 || y < ge.scissor_y1 || y > ge.scissor_y2) return;
        if (!can_fast_fb || (ge.depth_test_enabled && !can_fast_zb)) {
            write_fragment_generic(mem, rt, ge, x, y, z16, rgba);
            return;
        }
        if (do_alpha &&
            !passes_compare(ge.alpha_func, ((rgba >> 24u) & 0xFFu) & ge.alpha_mask, alpha_ref_masked)) {
            return;
        }
        if (do_depth) {
            std::uint16_t &zp = rt.zb_base[static_cast<std::size_t>(y) * rt.zb_stride + static_cast<std::size_t>(x)];
            if (!passes_compare(ge.depth_func, z16, zp)) return;
            if (do_zwrite) zp = z16;
        }
        if (fb_is_8888) {
            auto *dst_ptr = reinterpret_cast<std::uint32_t *>(rt.fb_base) +
                            static_cast<std::size_t>(y) * rt.fb_stride + static_cast<std::size_t>(x);
            std::uint32_t out = rgba;
            std::uint32_t dst = 0u;
            if (do_blend || color_mask != 0u) dst = *dst_ptr;
            if (do_blend) {
                out = fast_src_alpha ? blend_src_alpha_fast(rgba, dst) : blend_pixels(rgba, dst, ge);
            }
            if (stencil_set_alpha) out = (out & 0x00FFFFFFu) | stencil_alpha_bits;
            if (color_mask != 0u) out = (dst & color_mask) | (out & ~color_mask);
            *dst_ptr = out;
        } else {
            std::uint32_t out = rgba;
            if (do_blend) {
                const std::uint32_t dst = load_fb_fast(rt, x, y);
                out = fast_src_alpha ? blend_src_alpha_fast(rgba, dst) : blend_pixels(rgba, dst, ge);
            }
            store_fb_fast(rt, ge, x, y, out);
        }
        ++written;
    };

    const bool has_spec = (a.spec | b.spec) != 0u;
    const bool flat_color = !ge.shade_gouraud || a.color == b.color;
    const bool flat_spec = !has_spec || !ge.shade_gouraud || a.spec == b.spec;

    // PSP hardware GE_CMD_ANTIALIASENABLE (0x25): smooth line coverage + screen-space texture lookup.
    // Games such as FF4 bind the active draw framebuffer as a 512x512 RGBA8888 texture with
    // GU_LINE_SMOOTH enabled to anti-alias 3D polygon silhouettes without sampling vertex UVs
    // (which would otherwise reach rows >= 272 into Z-buffer / FeedBackTex VRAM).
    if (ge.antialias_enabled && !ge.clear_mode) {
        const bool steep = ady > adx;
        const ScreenVertex *p0 = &a;
        const ScreenVertex *p1 = &b;
        if (steep ? (p1->y < p0->y) : (p1->x < p0->x)) std::swap(p0, p1);
        const float major0 = steep ? p0->y : p0->x;
        const float major1 = steep ? p1->y : p1->x;
        const float minor0 = steep ? p0->x : p0->y;
        const float minor1 = steep ? p1->x : p1->y;
        const float dmajor = major1 - major0;
        const float inv_dmajor = dmajor > 1e-6f ? (1.0f / dmajor) : 0.0f;

        const std::int32_t sc_min_maj = steep ? ge.scissor_y1 : ge.scissor_x1;
        const std::int32_t sc_max_maj = steep ? ge.scissor_y2 : ge.scissor_x2;
        const std::int32_t m_start = std::max(sc_min_maj, fast_floor_i(major0));
        const std::int32_t m_end = std::min(sc_max_maj, fast_floor_i(major1));

        const bool tex_is_fb = sampler.pixels != nullptr &&
                               (ge.texture.address & 0x0FFFFFFFu) == (ge.fb_address & 0x0FFFFFFFu);
        const std::int32_t max_sx = sampler.pixels != nullptr
            ? std::max<std::int32_t>(0, std::min<std::int32_t>(ge.scissor_x2, static_cast<std::int32_t>(sampler.width) - 1))
            : 0;
        const std::int32_t max_sy = sampler.pixels != nullptr
            ? std::max<std::int32_t>(0, std::min<std::int32_t>(ge.scissor_y2, static_cast<std::int32_t>(sampler.height) - 1))
            : 0;
        const std::int32_t min_sx = std::clamp(ge.scissor_x1, 0, max_sx);
        const std::int32_t min_sy = std::clamp(ge.scissor_y1, 0, max_sy);

        for (std::int32_t m = m_start; m <= m_end; ++m) {
            const float t = dmajor > 1e-6f
                ? std::clamp((static_cast<float>(m) + 0.5f - major0) * inv_dmajor, 0.0f, 1.0f)
                : 0.0f;
            const float mf = minor0 + (minor1 - minor0) * t;
            const std::int32_t i0 = fast_floor_i(mf);
            const float frac = mf - static_cast<float>(i0);
            const auto z16 = static_cast<std::uint16_t>(std::clamp(p0->z + (p1->z - p0->z) * t, 0.0f, 65535.0f));
            const std::uint32_t vcol = flat_color ? b.color : interpolate_color_2(p0->color, p1->color, t);
            const std::uint32_t vspec = !has_spec ? 0u : (flat_spec ? b.spec : interpolate_color_2(p0->spec, p1->spec, t));

            const std::int32_t x0 = steep ? i0 : m;
            const std::int32_t y0 = steep ? m : i0;
            const std::int32_t x1 = steep ? (i0 + 1) : m;
            const std::int32_t y1 = steep ? m : (i0 + 1);

            if (sampler.pixels != nullptr) {
                const float sx0 = static_cast<float>(std::clamp(x0, min_sx, max_sx));
                const float sy0 = static_cast<float>(std::clamp(y0, min_sy, max_sy));
                const float sx1 = static_cast<float>(std::clamp(x1, min_sx, max_sx));
                const float sy1 = static_cast<float>(std::clamp(y1, min_sy, max_sy));
                // Sample both straddling screen pixels before writing either so FB aliasing stays coherent.
                const std::uint32_t t0 = sampler.sample_texels(sx0, sy0);
                const std::uint32_t t1 = sampler.sample_texels(sx1, sy1);
                if (tex_is_fb) {
                    const float cov = std::min(frac, 1.0f - frac); // 0 on gridlines, 0.5 on half-pixel diagonals
                    const auto aa_a = static_cast<std::uint32_t>(std::clamp(cov * 255.0f + 0.5f, 0.0f, 128.0f));
                    if (aa_a != 0u) {
                        std::uint32_t c0 = apply_tex_fast(vcol, t1, ge.texture);
                        std::uint32_t c1 = apply_tex_fast(vcol, t0, ge.texture);
                        if (vspec != 0u) {
                            c0 = add_specular_rgb(c0, vspec);
                            c1 = add_specular_rgb(c1, vspec);
                        }
                        emit_frag(x0, y0, z16, (c0 & 0x00FFFFFFu) | (aa_a << 24u));
                        emit_frag(x1, y1, z16, (c1 & 0x00FFFFFFu) | (aa_a << 24u));
                    }
                } else {
                    const auto a0 = static_cast<std::uint32_t>(std::clamp((1.0f - frac) * 128.0f + 0.5f, 0.0f, 128.0f));
                    const auto a1 = static_cast<std::uint32_t>(std::clamp(frac * 128.0f + 0.5f, 0.0f, 128.0f));
                    if (a0 != 0u) {
                        std::uint32_t c0 = apply_tex_fast(vcol, t0, ge.texture);
                        if (vspec != 0u) c0 = add_specular_rgb(c0, vspec);
                        emit_frag(x0, y0, z16, (c0 & 0x00FFFFFFu) | (a0 << 24u));
                    }
                    if (a1 != 0u) {
                        std::uint32_t c1 = apply_tex_fast(vcol, t1, ge.texture);
                        if (vspec != 0u) c1 = add_specular_rgb(c1, vspec);
                        emit_frag(x1, y1, z16, (c1 & 0x00FFFFFFu) | (a1 << 24u));
                    }
                }
            } else {
                const std::uint32_t base_rgb = (vspec != 0u ? add_specular_rgb(vcol, vspec) : vcol) & 0x00FFFFFFu;
                const std::uint32_t va = (vcol >> 24u) & 0xFFu;
                const auto a0 = mul255(va, static_cast<std::uint32_t>(std::clamp((1.0f - frac) * 255.0f + 0.5f, 0.0f, 255.0f)));
                const auto a1 = mul255(va, static_cast<std::uint32_t>(std::clamp(frac * 255.0f + 0.5f, 0.0f, 255.0f)));
                if (a0 != 0u) emit_frag(x0, y0, z16, base_rgb | (a0 << 24u));
                if (a1 != 0u) emit_frag(x1, y1, z16, base_rgb | (a1 << 24u));
            }
        }
        ge.stats.pixels_written += written;
        ++ge.stats.lines;
        return;
    }

    const int steps = std::max(1, static_cast<int>(std::ceil(std::max(adx, ady))));
    const float inv_steps = 1.0f / static_cast<float>(steps);
    const bool affine_uv = sampler.pixels == nullptr || through || std::fabs(a.inv_w - b.inv_w) < 1e-6f;
    const float auw = a.u * a.inv_w, buw = b.u * b.inv_w;
    const float avw = a.v * a.inv_w, bvw = b.v * b.inv_w;

    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) * inv_steps;
        const auto x = fast_floor_i(a.x + dx * t);
        const auto y = fast_floor_i(a.y + dy * t);
        const auto z16 = static_cast<std::uint16_t>(std::clamp(a.z + (b.z - a.z) * t, 0.0f, 65535.0f));
        std::uint32_t rgba = flat_color ? b.color : interpolate_color_2(a.color, b.color, t);
        if (sampler.pixels != nullptr) {
            float u{}, v{};
            if (affine_uv) {
                u = a.u + (b.u - a.u) * t;
                v = a.v + (b.v - a.v) * t;
            } else {
                const float iw = a.inv_w + (b.inv_w - a.inv_w) * t;
                const float inv_d = std::fabs(iw) > 1e-7f ? (1.0f / iw) : 1.0f;
                u = (auw + (buw - auw) * t) * inv_d;
                v = (avw + (bvw - avw) * t) * inv_d;
            }
            const std::uint32_t texel = through ? sampler.sample_texels(u, v) : sampler.sample(u, v);
            rgba = apply_tex_fast(rgba, texel, ge.texture);
        }
        if (has_spec) {
            const std::uint32_t sp = flat_spec ? b.spec : interpolate_color_2(a.spec, b.spec, t);
            rgba = add_specular_rgb(rgba, sp);
        }
        emit_frag(x, y, z16, rgba);
    }
    ge.stats.pixels_written += written;
    ++ge.stats.lines;
}

} // namespace

void rasterize_primitive(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t prim_data) {
    const std::uint32_t prim_type = (prim_data >> 16u) & 7u;
    const std::uint32_t count = prim_data & 0xFFFFu;
    if (count == 0u) return;

    const VertexLayout layout = compute_vertex_layout(ge.vertex_type);
    if (layout.stride == 0u) return;

    float mvp[16]{};
    if (!layout.through) build_mvp_matrix(ge, mvp);

    thread_local std::vector<ScreenVertex> verts;
    verts.clear();
    verts.reserve(count);

    if (layout.index_type == 0u) {
        const std::size_t total_vbytes = static_cast<std::size_t>(count) * layout.stride;
        const std::uint8_t *vbase = memory.raw_pointer(ge.vertex_address, total_vbytes);
        if (vbase != nullptr) {
            for (std::uint32_t i = 0u; i < count; ++i) {
                verts.push_back(decode_and_transform_vertex_ptr(vbase + static_cast<std::size_t>(i) * layout.stride,
                                                                ge, layout, mvp));
            }
        } else {
            for (std::uint32_t i = 0u; i < count; ++i) {
                const std::uint32_t vaddr = ge.vertex_address + i * layout.stride;
                const std::uint8_t *vp = memory.raw_pointer(vaddr, layout.stride);
                if (vp == nullptr) break;
                verts.push_back(decode_and_transform_vertex_ptr(vp, ge, layout, mvp));
            }
        }
        ge.vertex_address += count * layout.stride;
    } else {
        const std::uint32_t isize = layout.index_type == 1u ? 1u : 2u;
        const std::uint8_t *ibase = memory.raw_pointer(ge.index_address, static_cast<std::size_t>(count) * isize);
        for (std::uint32_t i = 0u; i < count; ++i) {
            std::uint32_t vindex = 0u;
            if (ibase != nullptr) {
                if (isize == 1u) {
                    vindex = ibase[i];
                } else {
                    std::uint16_t idx16{};
                    std::memcpy(&idx16, ibase + static_cast<std::size_t>(i) * 2u, 2u);
                    vindex = idx16;
                }
            } else {
                const std::uint32_t iaddr = ge.index_address + i * isize;
                if (!memory.contains(iaddr, isize)) break;
                vindex = isize == 1u ? memory.load8(iaddr) : memory.load16(iaddr);
            }
            const std::uint32_t vaddr = ge.vertex_address + vindex * layout.stride;
            const std::uint8_t *vp = memory.raw_pointer(vaddr, layout.stride);
            if (vp == nullptr) break;
            verts.push_back(decode_and_transform_vertex_ptr(vp, ge, layout, mvp));
        }
        ge.index_address += count * isize;
    }

    const RenderTargets rt = resolve_render_targets(memory, ge);
    ++ge.stats.primitives;
    const std::uint32_t fb_rows = static_cast<std::uint32_t>(std::max<std::int32_t>(ge.scissor_y2 + 1, 1));
    ge.mark_vram_written(ge.fb_address, fb_rows * rt.fb_stride * rt.fb_bpp);

    if (ge.hw_backend != nullptr && ge.hw_backend->ready()) {
        ge.hw_backend->submit_primitive(memory, ge, prim_type, verts, layout.through);
        return;
    }

    const FastSampler sampler = resolve_sampler(memory, ge);

    switch (prim_type) {
    case 0u: // POINTS
        for (const ScreenVertex &v : verts) {
            std::uint32_t rgba = v.color;
            if (sampler.pixels != nullptr) {
                const std::uint32_t texel = layout.through ? sampler.sample_texels(v.u, v.v) : sampler.sample(v.u, v.v);
                rgba = apply_tex_fast(rgba, texel, ge.texture);
            }
            if (v.spec != 0u) rgba = add_specular_rgb(rgba, v.spec);
            write_fragment_generic(memory, rt, ge, static_cast<std::int32_t>(std::floor(v.x)),
                                   static_cast<std::int32_t>(std::floor(v.y)),
                                   static_cast<std::uint16_t>(std::clamp(v.z, 0.0f, 65535.0f)), rgba);
            ++ge.stats.points;
        }
        break;
    case 1u: // LINES
        for (std::size_t i = 0u; i + 1u < verts.size(); i += 2u)
            rasterize_line(memory, rt, ge, sampler, verts[i], verts[i + 1u], layout.through);
        break;
    case 2u: // LINE_STRIP
        for (std::size_t i = 0u; i + 1u < verts.size(); ++i)
            rasterize_line(memory, rt, ge, sampler, verts[i], verts[i + 1u], layout.through);
        break;
    case 3u: // TRIANGLES
        for (std::size_t i = 0u; i + 2u < verts.size(); i += 3u)
            rasterize_triangle(memory, rt, ge, sampler, verts[i], verts[i + 1u], verts[i + 2u], layout.through);
        break;
    case 4u: // TRIANGLE_STRIP
        for (std::size_t i = 0u; i + 2u < verts.size(); ++i) {
            if ((i & 1u) == 0u)
                rasterize_triangle(memory, rt, ge, sampler, verts[i], verts[i + 1u], verts[i + 2u], layout.through);
            else
                rasterize_triangle(memory, rt, ge, sampler, verts[i + 1u], verts[i], verts[i + 2u], layout.through);
        }
        break;
    case 5u: // TRIANGLE_FAN
        for (std::size_t i = 1u; i + 1u < verts.size(); ++i)
            rasterize_triangle(memory, rt, ge, sampler, verts[0], verts[i], verts[i + 1u], layout.through);
        break;
    case 6u: // SPRITES
        for (std::size_t i = 0u; i + 1u < verts.size(); i += 2u)
            rasterize_sprite(memory, rt, ge, sampler, verts[i], verts[i + 1u], layout.through);
        break;
    default:
        break;
    }
}

namespace {

void eval_bspline_basis(std::uint32_t count, std::uint32_t type, std::uint32_t patch, float t,
                        float out[4]) noexcept {
    // Knot vector for cubic B-spline (degree 3) with n = count control points.
    // On PSP: bit 0 of type = open start, bit 1 = open end (0 = clamped both ends, 3 = uniform open).
    const bool open_start = (type & 1u) != 0u;
    const bool open_end = (type & 2u) != 0u;
    const float max_knot = static_cast<float>(count - 3u);
    auto knot = [&](int idx) noexcept -> float {
        const float raw = static_cast<float>(idx - 3);
        if (!open_start && raw < 0.0f) return 0.0f;
        if (!open_end && raw > max_knot) return max_knot;
        return raw;
    };

    const float u = static_cast<float>(patch) + t;
    const int k0 = static_cast<int>(patch);
    // Cox-de Boor recursion for the 4 active basis functions N_{k0..k0+3, 3}(u).
    float n[4]{0.0f, 0.0f, 0.0f, 1.0f}; // degree 0: only span [k0+3, k0+4) is active -> index 3
    for (int d = 1; d <= 3; ++d) {
        float next[4]{0.0f, 0.0f, 0.0f, 0.0f};
        for (int i = 3 - d; i <= 3; ++i) {
            const int ki = k0 + i;
            const float d1 = knot(ki + d) - knot(ki);
            const float d2 = knot(ki + d + 1) - knot(ki + 1);
            float val = 0.0f;
            if (d1 > 1e-6f) val += ((u - knot(ki)) / d1) * n[i];
            if (i + 1 <= 3 && d2 > 1e-6f) val += ((knot(ki + d + 1) - u) / d2) * n[i + 1];
            next[i] = val;
        }
        for (int i = 0; i < 4; ++i) n[i] = next[i];
    }
    for (int i = 0; i < 4; ++i) out[i] = n[i];
}

void rasterize_patch_surface(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t ucount,
                             std::uint32_t vcount, bool is_spline, std::uint32_t utype,
                             std::uint32_t vtype) {
    if (ucount < 4u || vcount < 4u) return;

    const VertexLayout layout = compute_vertex_layout(ge.vertex_type);
    if (layout.stride == 0u) return;

    const std::uint32_t total_cp = ucount * vcount;
    struct ControlPoint {
        float x{}, y{}, z{};
        float u{}, v{};
        float r{255.0f}, g{255.0f}, b{255.0f}, a{255.0f};
    };

    const float pos_scale =
        layout.through ? 1.0f : (layout.pos_type == 1u ? (1.0f / 128.0f) : (layout.pos_type == 2u ? (1.0f / 32768.0f) : 1.0f));
    const float uv_scale =
        layout.uv_type == 1u ? (1.0f / 128.0f) : (layout.uv_type == 2u ? (1.0f / 32768.0f) : 1.0f);

    std::vector<ControlPoint> cps;
    cps.reserve(total_cp);
    for (std::uint32_t i = 0u; i < total_cp; ++i) {
        std::uint32_t vindex = i;
        if (layout.index_type == 1u) {
            if (!memory.contains(ge.index_address + i, 1u)) break;
            vindex = memory.load8(ge.index_address + i);
        } else if (layout.index_type == 2u) {
            if (!memory.contains(ge.index_address + i * 2u, 2u)) break;
            vindex = memory.load16(ge.index_address + i * 2u);
        }
        const std::uint32_t vaddr = ge.vertex_address + vindex * layout.stride;
        const std::uint8_t *vp = memory.raw_pointer(vaddr, layout.stride);
        if (vp == nullptr) break;

        ControlPoint cp{};
        const std::uint32_t col = (layout.color_type >= 4u && layout.color_type <= 7u)
            ? decode_vertex_color_ptr(vp + layout.color_off, layout.color_type)
            : ge.material_ambient;
        cp.r = static_cast<float>(col & 0xFFu);
        cp.g = static_cast<float>((col >> 8u) & 0xFFu);
        cp.b = static_cast<float>((col >> 16u) & 0xFFu);
        cp.a = static_cast<float>((col >> 24u) & 0xFFu);

        if (layout.uv_type != 0u) {
            const std::uint32_t s = kFieldSize[layout.uv_type];
            if (layout.through) {
                cp.u = read_unsigned_ptr(vp + layout.uv_off, layout.uv_type);
                cp.v = read_unsigned_ptr(vp + layout.uv_off + s, layout.uv_type);
            } else {
                cp.u = read_unsigned_ptr(vp + layout.uv_off, layout.uv_type) * uv_scale * ge.texture.scale_u +
                       ge.texture.offset_u;
                cp.v = read_unsigned_ptr(vp + layout.uv_off + s, layout.uv_type) * uv_scale * ge.texture.scale_v +
                       ge.texture.offset_v;
            }
        }
        if (layout.pos_type != 0u) {
            const std::uint32_t s = kFieldSize[layout.pos_type];
            cp.x = read_signed_ptr(vp + layout.pos_off, layout.pos_type) * pos_scale;
            cp.y = read_signed_ptr(vp + layout.pos_off + s, layout.pos_type) * pos_scale;
            cp.z = (layout.through ? read_unsigned_ptr(vp + layout.pos_off + s * 2u, layout.pos_type)
                                   : read_signed_ptr(vp + layout.pos_off + s * 2u, layout.pos_type)) * pos_scale;
        }
        cps.push_back(cp);
    }

    if (layout.index_type == 1u) ge.index_address += total_cp;
    else if (layout.index_type == 2u) ge.index_address += total_cp * 2u;
    else ge.vertex_address += total_cp * layout.stride;

    if (cps.size() < total_cp) return;

    // Exact mathematical no-op fast skip: e.g. FF4's first 40x40 swirl Bezier pass sets
    // MATERIALAMBIENT=0x000000 with ADD(src, FIXB=0xFFFFFF), MODULATE, no Z write, and no-op stencil,
    // which evaluates (0 + 1.0 * dst = dst) for every pixel without modifying color, alpha, or depth.
    const bool stencil_noop_keep = ge.stencil_test_enabled &&
                                   (ge.fb_format == 3u || ge.fb_format == 0u) &&
                                   ge.stencil_func == 1u &&
                                   ge.stencil_zpass == 0u &&
                                   (!ge.depth_test_enabled || ge.stencil_zfail == 0u);
    const bool stencil_writes = ge.stencil_test_enabled && !stencil_noop_keep;
    const bool has_vcolor = (layout.color_type >= 4u && layout.color_type <= 7u);
    if (!ge.clear_mode && !stencil_writes && !ge.logic_op_enabled &&
        (!ge.depth_test_enabled || !ge.depth_write_enabled) &&
        ge.blend_enabled && ge.blend_op == 0u &&
        ge.blend_dst == 10u && ge.blend_fixb == 0x00FFFFFFu &&
        !has_vcolor && (ge.material_ambient & 0x00FFFFFFu) == 0u &&
        (!ge.texture.enabled || ge.texture.function == 0u)) {
        ++ge.stats.primitives;
        return;
    }

    const std::uint32_t u_div = std::clamp<std::uint32_t>(ge.regs[0x36u] & 0xFFu, 1u, 64u);
    const std::uint32_t v_div = std::clamp<std::uint32_t>((ge.regs[0x36u] >> 8u) & 0xFFu, 1u, 64u);
    const std::uint32_t patch_prim = ge.regs[0x37u] & 3u;
    const bool reverse_facing = (ge.regs[0x38u] & 1u) != 0u;
    const std::uint32_t patches_u = is_spline ? (ucount - 3u) : ((ucount - 1u) / 3u);
    const std::uint32_t patches_v = is_spline ? (vcount - 3u) : ((vcount - 1u) / 3u);
    const std::uint32_t cp_step = is_spline ? 1u : 3u;

    float mvp[16]{};
    if (!layout.through) build_mvp_matrix(ge, mvp);

    const bool use_hw = (ge.hw_backend != nullptr && ge.hw_backend->ready());
    const FastSampler sampler = use_hw ? FastSampler{} : resolve_sampler(memory, ge);
    const RenderTargets rt = resolve_render_targets(memory, ge);
    ++ge.stats.primitives;
    const std::uint32_t fb_rows = static_cast<std::uint32_t>(std::max<std::int32_t>(ge.scissor_y2 + 1, 1));
    ge.mark_vram_written(ge.fb_address, fb_rows * rt.fb_stride * rt.fb_bpp);

    std::vector<ScreenVertex> grid(static_cast<std::size_t>(u_div + 1u) * (v_div + 1u));
    auto bernstein = [](float t, float b[4]) noexcept {
        const float it = 1.0f - t;
        b[0] = it * it * it;
        b[1] = 3.0f * t * it * it;
        b[2] = 3.0f * t * t * it;
        b[3] = t * t * t;
    };

    const std::uint32_t const_color = ge.material_ambient;

    // Precompute Bezier basis tables once (independent of patch index pu/pv).
    std::vector<std::array<float, 4>> bu_table(u_div + 1u);
    std::vector<std::array<float, 4>> bv_table(v_div + 1u);
    if (!is_spline) {
        for (std::uint32_t iu = 0u; iu <= u_div; ++iu) {
            bernstein(static_cast<float>(iu) / static_cast<float>(u_div), bu_table[iu].data());
        }
        for (std::uint32_t iv = 0u; iv <= v_div; ++iv) {
            bernstein(static_cast<float>(iv) / static_cast<float>(v_div), bv_table[iv].data());
        }
    }

    for (std::uint32_t pv = 0u; pv < patches_v; ++pv) {
        if (is_spline) {
            for (std::uint32_t iv = 0u; iv <= v_div; ++iv) {
                eval_bspline_basis(vcount, vtype, pv, static_cast<float>(iv) / static_cast<float>(v_div),
                                   bv_table[iv].data());
            }
        }
        for (std::uint32_t pu = 0u; pu < patches_u; ++pu) {
            if (is_spline) {
                for (std::uint32_t iu = 0u; iu <= u_div; ++iu) {
                    eval_bspline_basis(ucount, utype, pu, static_cast<float>(iu) / static_cast<float>(u_div),
                                       bu_table[iu].data());
                }
            }
            const ControlPoint *row_cp[4]{
                &cps[(pv * cp_step + 0u) * ucount + pu * cp_step],
                &cps[(pv * cp_step + 1u) * ucount + pu * cp_step],
                &cps[(pv * cp_step + 2u) * ucount + pu * cp_step],
                &cps[(pv * cp_step + 3u) * ucount + pu * cp_step],
            };
            for (std::uint32_t iv = 0u; iv <= v_div; ++iv) {
                const float tv = static_cast<float>(iv) / static_cast<float>(v_div);
                const float *bv = bv_table[iv].data();
                // Pre-blend the 4 rows along V for this scanline -> reduces 16 taps per vertex to 4 taps!
                ControlPoint col_cp[4]{};
                for (std::uint32_t i = 0u; i < 4u; ++i) {
                    float px = 0.0f, py = 0.0f, pz = 0.0f, uu = 0.0f, vv = 0.0f;
                    float cr = 0.0f, cg = 0.0f, cb = 0.0f, ca = 0.0f;
                    for (std::uint32_t j = 0u; j < 4u; ++j) {
                        const float w = bv[j];
                        const ControlPoint &cp = row_cp[j][i];
                        px += w * cp.x; py += w * cp.y; pz += w * cp.z;
                        uu += w * cp.u; vv += w * cp.v;
                        if (has_vcolor) {
                            cr += w * cp.r; cg += w * cp.g; cb += w * cp.b; ca += w * cp.a;
                        }
                    }
                    col_cp[i] = ControlPoint{px, py, pz, uu, vv, cr, cg, cb, ca};
                }

                for (std::uint32_t iu = 0u; iu <= u_div; ++iu) {
                    const float tu = static_cast<float>(iu) / static_cast<float>(u_div);
                    const float *bu = bu_table[iu].data();
                    float px = 0.0f, py = 0.0f, pz = 0.0f, uu = 0.0f, vv = 0.0f;
                    float cr = 0.0f, cg = 0.0f, cb = 0.0f, ca = 0.0f;
                    for (std::uint32_t i = 0u; i < 4u; ++i) {
                        const float w = bu[i];
                        const ControlPoint &cp = col_cp[i];
                        px += w * cp.x; py += w * cp.y; pz += w * cp.z;
                        uu += w * cp.u; vv += w * cp.v;
                        if (has_vcolor) {
                            cr += w * cp.r; cg += w * cp.g; cb += w * cp.b; ca += w * cp.a;
                        }
                    }

                    ScreenVertex sv{};
                    if (has_vcolor) {
                        const auto ir = static_cast<std::uint32_t>(std::clamp(cr + 0.5f, 0.0f, 255.0f));
                        const auto ig = static_cast<std::uint32_t>(std::clamp(cg + 0.5f, 0.0f, 255.0f));
                        const auto ib = static_cast<std::uint32_t>(std::clamp(cb + 0.5f, 0.0f, 255.0f));
                        const auto ia = static_cast<std::uint32_t>(std::clamp(ca + 0.5f, 0.0f, 255.0f));
                        sv.color = (ia << 24u) | (ib << 16u) | (ig << 8u) | ir;
                    } else {
                        sv.color = const_color;
                    }
                    if (layout.uv_type != 0u) {
                        sv.u = uu;
                        sv.v = vv;
                    } else {
                        const float nu = (static_cast<float>(pu) + tu) * ge.texture.scale_u + ge.texture.offset_u;
                        const float nv = (static_cast<float>(pv) + tv) * ge.texture.scale_v + ge.texture.offset_v;
                        sv.u = layout.through ? (nu * static_cast<float>(ge.texture.width)) : nu;
                        sv.v = layout.through ? (nv * static_cast<float>(ge.texture.height)) : nv;
                    }

                    if (layout.through) {
                        sv.x = px; sv.y = py; sv.z = pz; sv.inv_w = 1.0f;
                    } else {
                        const float cx = px * mvp[0] + py * mvp[4] + pz * mvp[8] + mvp[12];
                        const float cy = px * mvp[1] + py * mvp[5] + pz * mvp[9] + mvp[13];
                        const float cz = px * mvp[2] + py * mvp[6] + pz * mvp[10] + mvp[14];
                        const float cw = px * mvp[3] + py * mvp[7] + pz * mvp[11] + mvp[15];
                        const float inv_w = std::fabs(cw) > 1e-7f ? (1.0f / cw) : 1.0f;
                        sv.x = (cx * inv_w) * ge.vp_xscale + ge.vp_xoffset - ge.offset_x;
                        sv.y = (cy * inv_w) * ge.vp_yscale + ge.vp_yoffset - ge.offset_y;
                        sv.z = (cz * inv_w) * ge.vp_zscale + ge.vp_zoffset;
                        sv.inv_w = inv_w;
                    }
                    grid[static_cast<std::size_t>(iv) * (u_div + 1u) + iu] = sv;
                }
            }

            if (use_hw) {
                ge.hw_backend->submit_patch_grid(memory, ge, patch_prim, u_div, v_div, reverse_facing, grid,
                                                 layout.through);
                continue;
            }
            if (patch_prim == 2u) {
                for (const ScreenVertex &sv : grid) {
                    std::uint32_t rgba = sv.color;
                    if (sampler.pixels != nullptr) {
                        const std::uint32_t texel =
                            layout.through ? sampler.sample_texels(sv.u, sv.v) : sampler.sample(sv.u, sv.v);
                        rgba = apply_tex_fast(rgba, texel, ge.texture);
                    }
                    write_fragment_generic(memory, rt, ge, static_cast<std::int32_t>(std::floor(sv.x)),
                                           static_cast<std::int32_t>(std::floor(sv.y)),
                                           static_cast<std::uint16_t>(std::clamp(sv.z, 0.0f, 65535.0f)), rgba);
                    ++ge.stats.points;
                }
            } else if (patch_prim == 1u) {
                for (std::uint32_t iv = 0u; iv <= v_div; ++iv) {
                    for (std::uint32_t iu = 0u; iu < u_div; ++iu) {
                        const std::size_t idx = static_cast<std::size_t>(iv) * (u_div + 1u) + iu;
                        rasterize_line(memory, rt, ge, sampler, grid[idx], grid[idx + 1u], layout.through);
                    }
                }
                for (std::uint32_t iv = 0u; iv < v_div; ++iv) {
                    for (std::uint32_t iu = 0u; iu <= u_div; ++iu) {
                        const std::size_t idx = static_cast<std::size_t>(iv) * (u_div + 1u) + iu;
                        rasterize_line(memory, rt, ge, sampler, grid[idx], grid[idx + u_div + 1u], layout.through);
                    }
                }
            } else {
                for (std::uint32_t iv = 0u; iv < v_div; ++iv) {
                    for (std::uint32_t iu = 0u; iu < u_div; ++iu) {
                        const std::size_t r0 = static_cast<std::size_t>(iv) * (u_div + 1u) + iu;
                        const std::size_t r1 = r0 + u_div + 1u;
                        const ScreenVertex &v00 = grid[r0];
                        const ScreenVertex &v10 = grid[r0 + 1u];
                        const ScreenVertex &v01 = grid[r1];
                        const ScreenVertex &v11 = grid[r1 + 1u];
                        if (!reverse_facing) {
                            rasterize_triangle(memory, rt, ge, sampler, v00, v10, v01, layout.through);
                            rasterize_triangle(memory, rt, ge, sampler, v10, v11, v01, layout.through);
                        } else {
                            rasterize_triangle(memory, rt, ge, sampler, v00, v01, v10, layout.through);
                            rasterize_triangle(memory, rt, ge, sampler, v10, v01, v11, layout.through);
                        }
                    }
                }
            }
        }
    }
}

} // namespace

void rasterize_bezier(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t bezier_data) {
    rasterize_patch_surface(memory, ge, bezier_data & 0xFFu, (bezier_data >> 8u) & 0xFFu, false, 0u, 0u);
}

void rasterize_spline(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t spline_data) {
    rasterize_patch_surface(memory, ge, spline_data & 0xFFu, (spline_data >> 8u) & 0xFFu, true,
                            (spline_data >> 16u) & 3u, (spline_data >> 18u) & 3u);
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

    thread_local std::vector<std::uint8_t> scratch;
    for (std::uint32_t y = 0u; y < height; ++y) {
        const std::uint32_t src_addr = src_base + ((src_y + y) * src_stride + src_x) * bpp;
        const std::uint32_t dst_addr = dst_base + ((dst_y + y) * dst_stride + dst_x) * bpp;
        const std::uint8_t *sp = memory.raw_pointer(src_addr, row_bytes);
        std::uint8_t *dp = memory.raw_pointer(dst_addr, row_bytes);
        if (sp != nullptr && dp != nullptr) {
            std::memmove(dp, sp, row_bytes);
        } else {
            if (!memory.contains(src_addr, row_bytes) || !memory.contains(dst_addr, row_bytes)) break;
            scratch.resize(row_bytes);
            memory.copy_out(src_addr, scratch);
            memory.copy_in(dst_addr, scratch);
        }
    }
    ge.invalidate_texture_cache();
    if (ge.hw_backend != nullptr && ge.hw_backend->ready()) {
        ge.hw_backend->on_block_transfer(src_base, src_stride, src_x, src_y, dst_base, dst_stride, dst_x, dst_y,
                                         width, height, bpp);
    }
    ++ge.stats.transfers;
}

const GeContext::CachedTexture *resolve_cached_texture_for_hw(const psprecomp::GuestMemory &memory,
                                                              GeContext &ge,
                                                              GeContext::TexCacheKey &out_key) {
    if (!ge.texture.enabled || ge.clear_mode) return nullptr;
    const bool clut = is_clut_format(ge.texture.format);
    out_key = GeContext::TexCacheKey{};
    out_key.address = ge.texture.address;
    out_key.stride = ge.texture.buffer_width;
    out_key.width = ge.texture.width;
    out_key.height = ge.texture.height;
    out_key.format = static_cast<std::uint8_t>(ge.texture.format);
    out_key.swizzled = ge.texture.swizzled;
    out_key.clut_hash = clut
        ? (ge.clut_ram_bytes != 0u ? ge.clut_ram_hash : static_cast<std::uint64_t>(ge.texture.clut_address))
        : 0u;
    out_key.clut_format_word = clut ? ge.regs[0xC5u] : 0u;
    if (get_bound_texture(memory, ge) == nullptr) return nullptr;
    const auto it = ge.texture_cache.find(out_key);
    return it != ge.texture_cache.end() ? &it->second : nullptr;
}

void evaluate_bounding_box(const psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t count) {
    const VertexLayout layout = compute_vertex_layout(ge.vertex_type);
    if (layout.stride != 0u) {
        if (layout.index_type == 1u) ge.index_address += count;
        else if (layout.index_type == 2u) ge.index_address += count * 2u;
        else ge.vertex_address += count * layout.stride;
    }
    (void)memory;
    ge.bbox_visible = true;
}

} // namespace ff4_runner::gpu
