// Zero-dependency D3D11 hardware GE rasterizer back-end implementation.
#include "gpu/d3d11_ge_backend.hpp"

#include "gpu/framebuffer_capture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

namespace ff4_runner::gpu {
namespace {

constexpr std::uint32_t kBaseFboW = 512u;
constexpr std::uint32_t kBaseFboH = 272u;
constexpr std::uint32_t kMaxBatchVerts = 65536u;

template <typename T>
void safe_release(T *&ptr) noexcept {
    if (ptr != nullptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

constexpr GUID kIidID3D11Texture2D = {
    0x6f15aaf2u, 0xd208u, 0x4e89u, {0x9au, 0xb4u, 0x48u, 0x95u, 0x35u, 0xd3u, 0x4fu, 0x9cu}};
constexpr GUID kIidIDXGIDevice = {
    0x54ec77fau, 0x1377u, 0x44e6u, {0x8cu, 0x32u, 0x88u, 0xfdu, 0x5fu, 0x44u, 0xc8u, 0x4cu}};
constexpr GUID kIidIDXGIAdapter = {
    0x2411e7e1u, 0x12acu, 0x4ccfu, {0xbdu, 0x14u, 0x97u, 0x98u, 0xe8u, 0x53u, 0x4du, 0xc0u}};
constexpr GUID kIidIDXGIFactory = {
    0x7b7166ecu, 0x21c7u, 0x44aeu, {0xb2u, 0x1au, 0xc9u, 0xaeu, 0x32u, 0x1au, 0xe3u, 0x69u}};

struct GpuVertex {
    float cx, cy, cz, cw;
    float u, v;
    float r, g, b, a;
    float sr, sg, sb;
};

struct alignas(16) GePsParams {
    std::uint32_t flags{0u};
    std::uint32_t tex_func{0u};
    std::uint32_t alpha_func{1u};
    std::uint32_t alpha_ref{0u};

    std::uint32_t alpha_mask{0xFFu};
    std::uint32_t ctest_func{1u};
    std::uint32_t ctest_ref{0u};
    std::uint32_t ctest_mask{0x00FFFFFFu};

    float tec_r{0.0f}, tec_g{0.0f}, tec_b{0.0f}, stencil_alpha{1.0f};
    float fixa_r{1.0f}, fixa_g{1.0f}, fixa_b{1.0f}, _pad0{0.0f};

    bool operator==(const GePsParams &o) const noexcept {
        return std::memcmp(this, &o, sizeof(GePsParams)) == 0;
    }
};

struct alignas(16) PresentParams {
    float src_w{480.0f};
    float src_h{272.0f};
    float dst_w{960.0f};
    float dst_h{544.0f};
    float uv_max_x{1.0f};
    float uv_max_y{1.0f};
    std::uint32_t filter_mode{2u}; // 0=Nearest, 1=Linear, 2=SharpBilinear
    std::uint32_t mode_flags{0u};  // bit0: overlay alpha composite
};

constexpr std::uint32_t kPsFlagTexEnable = 1u << 0u;
constexpr std::uint32_t kPsFlagTcc = 1u << 1u;
constexpr std::uint32_t kPsFlagColorDouble = 1u << 2u;
constexpr std::uint32_t kPsFlagAlphaTest = 1u << 3u;
constexpr std::uint32_t kPsFlagColorTest = 1u << 4u;
constexpr std::uint32_t kPsFlagStencilOverrideAlpha = 1u << 5u;
constexpr std::uint32_t kPsFlagClearMode = 1u << 6u;
constexpr std::uint32_t kPsFlagDoubleSrcAlpha = 1u << 7u;
constexpr std::uint32_t kPsFlagPremul2xSrcAlpha = 1u << 8u;
constexpr std::uint32_t kPsFlagMulFixA = 1u << 9u;

D3D11_COMPARISON_FUNC to_d3d_cmp(std::uint32_t psp_func) noexcept {
    switch (psp_func & 7u) {
    case 0u: return D3D11_COMPARISON_NEVER;
    case 1u: return D3D11_COMPARISON_ALWAYS;
    case 2u: return D3D11_COMPARISON_EQUAL;
    case 3u: return D3D11_COMPARISON_NOT_EQUAL;
    case 4u: return D3D11_COMPARISON_LESS;
    case 5u: return D3D11_COMPARISON_LESS_EQUAL;
    case 6u: return D3D11_COMPARISON_GREATER;
    case 7u: return D3D11_COMPARISON_GREATER_EQUAL;
    default: return D3D11_COMPARISON_ALWAYS;
    }
}

D3D11_STENCIL_OP to_d3d_stencil_op(std::uint32_t psp_op) noexcept {
    switch (psp_op & 7u) {
    case 0u: return D3D11_STENCIL_OP_KEEP;
    case 1u: return D3D11_STENCIL_OP_ZERO;
    case 2u: return D3D11_STENCIL_OP_REPLACE;
    case 3u: return D3D11_STENCIL_OP_INVERT;
    case 4u: return D3D11_STENCIL_OP_INCR_SAT;
    case 5u: return D3D11_STENCIL_OP_DECR_SAT;
    default: return D3D11_STENCIL_OP_KEEP;
    }
}

D3D11_BLEND_OP to_d3d_blend_op(std::uint32_t psp_op) noexcept {
    switch (psp_op & 7u) {
    case 0u: return D3D11_BLEND_OP_ADD;
    case 1u: return D3D11_BLEND_OP_SUBTRACT;
    case 2u: return D3D11_BLEND_OP_REV_SUBTRACT;
    case 3u: return D3D11_BLEND_OP_MIN;
    case 4u: return D3D11_BLEND_OP_MAX;
    default: return D3D11_BLEND_OP_ADD;
    }
}

D3D11_BLEND to_d3d_blend_factor(std::uint32_t mode, bool is_src, std::uint32_t fix_rgb) noexcept {
    switch (mode & 0xFu) {
    case 0u: return is_src ? D3D11_BLEND_DEST_COLOR : D3D11_BLEND_SRC1_COLOR;
    case 1u: return is_src ? D3D11_BLEND_INV_DEST_COLOR : D3D11_BLEND_INV_SRC1_COLOR;
    case 2u: return D3D11_BLEND_SRC1_ALPHA;
    case 3u: return D3D11_BLEND_INV_SRC1_ALPHA;
    case 4u: return D3D11_BLEND_DEST_ALPHA;
    case 5u: return D3D11_BLEND_INV_DEST_ALPHA;
    case 6u: return D3D11_BLEND_SRC1_ALPHA;
    case 7u: return D3D11_BLEND_INV_SRC1_ALPHA;
    case 8u: return D3D11_BLEND_DEST_ALPHA;
    case 9u: return D3D11_BLEND_INV_DEST_ALPHA;
    case 10u: {
        const std::uint32_t rgb = fix_rgb & 0x00FFFFFFu;
        if (rgb == 0x000000u) return D3D11_BLEND_ZERO;
        if (rgb == 0xFFFFFFu) return D3D11_BLEND_ONE;
        return D3D11_BLEND_BLEND_FACTOR;
    }
    default:
        return is_src ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
    }
}

std::uint32_t sanitize_scale(std::uint32_t scale) noexcept {
    switch (scale) {
    case 1u:
    case 2u:
    case 3u:
    case 4u:
    case 5u:
    case 8u:
        return scale;
    default:
        return 4u;
    }
}

struct FboEntry {
    ID3D11Texture2D *tex{nullptr};
    ID3D11RenderTargetView *rtv{nullptr};
    ID3D11ShaderResourceView *srv{nullptr};
    std::uint32_t width{0u};
    std::uint32_t height{0u};
    bool ge_active{false};
    std::uint32_t last_fb_addr{0u};
    std::uint32_t last_fb_stride{512u};
    std::uint32_t last_fb_format{3u};
    bool dirty_for_cpu_sync{false};
};

struct DepthEntry {
    ID3D11Texture2D *tex{nullptr};
    ID3D11DepthStencilView *dsv{nullptr};
    std::uint32_t width{0u};
    std::uint32_t height{0u};
};

struct GpuTexEntry {
    ID3D11Texture2D *tex{nullptr};
    ID3D11ShaderResourceView *srv{nullptr};
    std::uint32_t width{0u};
    std::uint32_t height{0u};
    std::uint64_t raw_hash{0u};
};

struct BatchKey {
    std::uint32_t fb_canon{0u};
    std::uint32_t fb_addr{0u};
    std::uint32_t fb_stride{512u};
    std::uint32_t fb_format{3u};
    std::uint32_t zb_canon{0u};
    bool is_lines{false};
    ID3D11ShaderResourceView *srv{nullptr};
    std::uint32_t sampler_idx{0u};
    std::uint64_t ds_key{0u};
    std::uint32_t stencil_ref{0u};
    std::uint64_t blend_key{0u};
    std::uint32_t blend_factor_rgb{0x00FFFFFFu};
    std::uint32_t raster_key{0u};
    std::int32_t sc_x1{0}, sc_y1{0}, sc_x2{479}, sc_y2{271};
    GePsParams ps_params{};

    bool operator==(const BatchKey &o) const noexcept {
        return fb_canon == o.fb_canon && zb_canon == o.zb_canon && is_lines == o.is_lines &&
               srv == o.srv && sampler_idx == o.sampler_idx && ds_key == o.ds_key &&
               stencil_ref == o.stencil_ref && blend_key == o.blend_key &&
               blend_factor_rgb == o.blend_factor_rgb && raster_key == o.raster_key &&
               sc_x1 == o.sc_x1 && sc_y1 == o.sc_y1 && sc_x2 == o.sc_x2 && sc_y2 == o.sc_y2 &&
               ps_params == o.ps_params;
    }
};

constexpr const char kGeVsSrc[] = R"(
struct VSIn {
    float4 pos  : POSITION;
    float2 uv   : TEXCOORD0;
    float4 col  : COLOR0;
    float3 spec : COLOR1;
};
struct VSOut {
    float4 pos  : SV_Position;
    float2 uv   : TEXCOORD0;
    float4 col  : COLOR0;
    float3 spec : COLOR1;
};
VSOut main(VSIn i) {
    VSOut o;
    o.pos = i.pos;
    o.uv = i.uv;
    o.col = i.col;
    o.spec = i.spec;
    return o;
}
)";

constexpr const char kGePsSrc[] = R"(
Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

cbuffer GePsParams : register(b0) {
    uint flags;
    uint tex_func;
    uint alpha_func;
    uint alpha_ref;
    uint alpha_mask;
    uint ctest_func;
    uint ctest_ref;
    uint ctest_mask;
    float3 tec_rgb;
    float stencil_alpha;
    float3 fixa_rgb;
    float _pad0;
};

struct PSIn {
    float4 pos  : SV_Position;
    float2 uv   : TEXCOORD0;
    float4 col  : COLOR0;
    float3 spec : COLOR1;
};

struct PSOut {
    float4 col0 : SV_Target0;
    float4 col1 : SV_Target1;
};

bool cmp_u(uint fn, uint a, uint b) {
    if (fn == 0u) return false;
    if (fn == 1u) return true;
    if (fn == 2u) return a == b;
    if (fn == 3u) return a != b;
    if (fn == 4u) return a < b;
    if (fn == 5u) return a <= b;
    if (fn == 6u) return a > b;
    return a >= b;
}

PSOut main(PSIn i) {
    PSOut o;
    if ((flags & 64u) != 0u) {
        o.col0 = i.col;
        o.col1 = i.col;
        return o;
    }

    float4 c = i.col;
    if ((flags & 1u) != 0u) {
        float4 t = tex0.Sample(samp0, i.uv);
        bool tcc = (flags & 2u) != 0u;
        float ta = tcc ? t.a : 1.0;
        if (tex_func == 0u) {
            c.rgb = c.rgb * t.rgb;
            c.a = tcc ? (c.a * t.a) : c.a;
        } else if (tex_func == 1u) {
            c.rgb = tcc ? lerp(c.rgb, t.rgb, ta) : t.rgb;
        } else if (tex_func == 2u) {
            c.rgb = lerp(c.rgb, tec_rgb, t.rgb);
            c.a = tcc ? (c.a * t.a) : c.a;
        } else if (tex_func == 3u) {
            c.rgb = t.rgb;
            c.a = tcc ? t.a : c.a;
        } else if (tex_func == 4u) {
            c.rgb = saturate(c.rgb + t.rgb);
            c.a = tcc ? (c.a * t.a) : c.a;
        }
        if ((flags & 4u) != 0u) {
            c.rgb = saturate(c.rgb * 2.0);
        }
    }

    c.rgb = saturate(c.rgb + i.spec);

    if ((flags & 8u) != 0u) {
        uint a8 = (uint)(saturate(c.a) * 255.0 + 0.5);
        if (!cmp_u(alpha_func, a8 & alpha_mask, alpha_ref & alpha_mask)) {
            discard;
        }
    }

    if ((flags & 16u) != 0u) {
        uint r8 = (uint)(saturate(c.r) * 255.0 + 0.5);
        uint g8 = (uint)(saturate(c.g) * 255.0 + 0.5);
        uint b8 = (uint)(saturate(c.b) * 255.0 + 0.5);
        uint rgb = ((b8 << 16u) | (g8 << 8u) | r8) & ctest_mask;
        uint ref = ctest_ref & ctest_mask;
        if (ctest_func == 0u) discard;
        if (ctest_func == 2u && rgb != ref) discard;
        if (ctest_func == 3u && rgb == ref) discard;
    }

    float src_a = saturate(c.a);
    float blend_a = ((flags & 128u) != 0u) ? saturate(src_a * 2.0) : src_a;
    float3 out_rgb = c.rgb;
    if ((flags & 256u) != 0u) {
        out_rgb = saturate(out_rgb * (src_a * 2.0));
    }
    if ((flags & 512u) != 0u) {
        out_rgb = out_rgb * fixa_rgb;
    }
    float out_a = ((flags & 32u) != 0u) ? stencil_alpha : src_a;
    o.col0 = float4(out_rgb, out_a);
    o.col1 = float4(c.rgb, blend_a);
    return o;
}
)";

constexpr const char kPresentVsSrc[] = R"(
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VSOut main(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.uv = uv;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    return o;
}
)";

constexpr const char kPresentPsSrc[] = R"(
Texture2D srcTex : register(t0);
SamplerState linearSamp : register(s0);
SamplerState pointSamp : register(s1);
cbuffer PresentParams : register(b0) {
    float2 src_size;
    float2 dst_size;
    float2 uv_max;
    uint filter_mode;
    uint mode_flags;
};
float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    if ((mode_flags & 2u) != 0u) {
        return srcTex.Sample(linearSamp, uv * uv_max);
    }
    if ((mode_flags & 1u) != 0u) {
        float2 texel = uv * src_size - 0.5;
        float2 i0 = floor(texel);
        float2 frac_t = texel - i0;
        float2 scale = max(dst_size / src_size, float2(1.0, 1.0));
        float2 sharp = saturate((frac_t - 0.5) * scale + 0.5);
        float2 sample_uv = ((i0 + 0.5 + sharp) / src_size) * uv_max;
        return srcTex.Sample(linearSamp, sample_uv);
    }
    if (filter_mode == 0u) {
        return float4(srcTex.Sample(pointSamp, uv * uv_max).rgb, 1.0);
    }
    if (filter_mode == 1u) {
        return float4(srcTex.Sample(linearSamp, uv * uv_max).rgb, 1.0);
    }
    float2 texel = uv * src_size - 0.5;
    float2 i0 = floor(texel);
    float2 frac_t = texel - i0;
    float2 scale = max(dst_size / src_size, float2(1.0, 1.0));
    float2 sharp = saturate((frac_t - 0.5) * scale + 0.5);
    float2 sample_uv = ((i0 + 0.5 + sharp) / src_size) * uv_max;
    return float4(srcTex.Sample(linearSamp, sample_uv).rgb, 1.0);
}
)";

} // namespace

struct D3D11GeBackend::Impl {
    std::mutex mtx;

    ID3D11Device *device{nullptr};
    ID3D11DeviceContext *ctx{nullptr};
    IDXGISwapChain *swapchain{nullptr};
    ID3D11RenderTargetView *swap_rtv{nullptr};
    int swap_w{0};
    int swap_h{0};

    ID3D11VertexShader *ge_vs{nullptr};
    ID3D11PixelShader *ge_ps{nullptr};
    ID3D11InputLayout *ge_layout{nullptr};
    ID3D11Buffer *ge_vb{nullptr};
    ID3D11Buffer *ge_cb{nullptr};

    ID3D11VertexShader *pres_vs{nullptr};
    ID3D11PixelShader *pres_ps{nullptr};
    ID3D11Buffer *pres_cb{nullptr};
    ID3D11BlendState *pres_opaque_blend{nullptr};
    ID3D11BlendState *pres_overlay_blend{nullptr};
    ID3D11RasterizerState *pres_raster{nullptr};
    ID3D11DepthStencilState *pres_ds{nullptr};

    // 8 sampler combinations: bit0=linear, bit1=clamp_s, bit2=clamp_t
    std::array<ID3D11SamplerState *, 8> samplers{};

    // Caches
    std::unordered_map<std::uint32_t, FboEntry> fbos;
    std::unordered_map<std::uint32_t, DepthEntry> depths;
    std::unordered_map<GeContext::TexCacheKey, GpuTexEntry, GeContext::TexCacheHash> gpu_tex_cache;
    std::unordered_map<std::uint64_t, ID3D11DepthStencilState *> ds_cache;
    std::unordered_map<std::uint64_t, ID3D11BlendState *> blend_cache;
    std::unordered_map<std::uint32_t, ID3D11RasterizerState *> raster_cache;

    // Self-RTT scratch texture (used when ge.texture.address == ge.fb_address)
    ID3D11Texture2D *self_copy_tex{nullptr};
    ID3D11ShaderResourceView *self_copy_srv{nullptr};
    std::uint32_t self_copy_w{0u}, self_copy_h{0u};

    // CPU/PSMF framebuffer upload texture & overlay texture
    ID3D11Texture2D *cpu_fb_tex{nullptr};
    ID3D11ShaderResourceView *cpu_fb_srv{nullptr};
    std::uint32_t cpu_fb_w{0u}, cpu_fb_h{0u};
    std::vector<std::uint32_t> cpu_fb_scratch;

    ID3D11Texture2D *overlay_tex{nullptr};
    ID3D11ShaderResourceView *overlay_srv{nullptr};
    std::uint32_t overlay_w{0u}, overlay_h{0u};

    // On-demand staging texture for F12 / headless readback
    ID3D11Texture2D *staging_tex{nullptr};
    std::uint32_t staging_w{0u}, staging_h{0u};

    // Cached 1x GPU-downsample + staging texture for syncing offscreen RTTs (e.g. FeedBackTex) to Guest VRAM
    ID3D11Texture2D *rtt_sync_tex{nullptr};
    ID3D11RenderTargetView *rtt_sync_rtv{nullptr};
    ID3D11Texture2D *rtt_sync_stage{nullptr};
    std::uint32_t rtt_sync_w{0u}, rtt_sync_h{0u};

    // Dynamic batching state
    std::vector<GpuVertex> batch_verts;
    BatchKey batch_key{};
    bool batch_active{false};

    // Last presented state for WM_PAINT / resize re-presentation
    bool last_valid{false};
    bool last_was_ge{false};
    std::uint32_t last_fb_canon{0u};
    std::uint32_t last_base_w{480u};
    std::uint32_t last_base_h{272u};
    bool last_has_overlay{false};
    std::uint32_t last_ov_w{0u};
    std::uint32_t last_ov_h{0u};

    std::uint32_t scale{4u};
    bool is_ready{false};

    bool recreate_swap_rtv(int w, int h) {
        ID3D11Texture2D *bb = nullptr;
        if (FAILED(swapchain->GetBuffer(0u, kIidID3D11Texture2D, reinterpret_cast<void **>(&bb))) || !bb) {
            return false;
        }
        const HRESULT hr = device->CreateRenderTargetView(bb, nullptr, &swap_rtv);
        bb->Release();
        if (FAILED(hr) || !swap_rtv) return false;
        swap_w = w;
        swap_h = h;
        return true;
    }

    void release_fbos_and_depths() noexcept {
        for (auto &[addr, f] : fbos) {
            safe_release(f.srv);
            safe_release(f.rtv);
            safe_release(f.tex);
        }
        fbos.clear();
        for (auto &[addr, d] : depths) {
            safe_release(d.dsv);
            safe_release(d.tex);
        }
        depths.clear();
        safe_release(self_copy_srv);
        safe_release(self_copy_tex);
        self_copy_w = 0u;
        self_copy_h = 0u;
        safe_release(staging_tex);
        staging_w = 0u;
        staging_h = 0u;
        safe_release(rtt_sync_stage);
        safe_release(rtt_sync_rtv);
        safe_release(rtt_sync_tex);
        rtt_sync_w = 0u;
        rtt_sync_h = 0u;
    }

    void release_all() noexcept {
        batch_verts.clear();
        batch_active = false;
        is_ready = false;
        release_fbos_and_depths();
        for (auto &[k, t] : gpu_tex_cache) {
            safe_release(t.srv);
            safe_release(t.tex);
        }
        gpu_tex_cache.clear();
        for (auto &[k, s] : ds_cache) safe_release(s);
        ds_cache.clear();
        for (auto &[k, s] : blend_cache) safe_release(s);
        blend_cache.clear();
        for (auto &[k, s] : raster_cache) safe_release(s);
        raster_cache.clear();
        for (auto *&s : samplers) safe_release(s);
        safe_release(cpu_fb_srv);
        safe_release(cpu_fb_tex);
        cpu_fb_w = cpu_fb_h = 0u;
        safe_release(overlay_srv);
        safe_release(overlay_tex);
        overlay_w = overlay_h = 0u;
        safe_release(pres_ds);
        safe_release(pres_raster);
        safe_release(pres_overlay_blend);
        safe_release(pres_opaque_blend);
        safe_release(pres_cb);
        safe_release(pres_ps);
        safe_release(pres_vs);
        safe_release(ge_cb);
        safe_release(ge_vb);
        safe_release(ge_layout);
        safe_release(ge_ps);
        safe_release(ge_vs);
        safe_release(swap_rtv);
        safe_release(swapchain);
        safe_release(ctx);
        safe_release(device);
        swap_w = swap_h = 0;
        last_valid = false;
    }

    FboEntry *get_or_create_fbo(std::uint32_t fb_canon) {
        const std::uint32_t w = kBaseFboW * scale;
        const std::uint32_t h = kBaseFboH * scale;
        auto it = fbos.find(fb_canon);
        if (it != fbos.end() && it->second.tex && it->second.width == w && it->second.height == h) {
            return &it->second;
        }
        if (it != fbos.end()) {
            safe_release(it->second.srv);
            safe_release(it->second.rtv);
            safe_release(it->second.tex);
        }
        FboEntry f{};
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &f.tex)) || !f.tex) return nullptr;
        if (FAILED(device->CreateRenderTargetView(f.tex, nullptr, &f.rtv)) || !f.rtv) {
            safe_release(f.tex);
            return nullptr;
        }
        if (FAILED(device->CreateShaderResourceView(f.tex, nullptr, &f.srv)) || !f.srv) {
            safe_release(f.rtv);
            safe_release(f.tex);
            return nullptr;
        }
        f.width = w;
        f.height = h;
        f.ge_active = false;
        static constexpr float kZero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        ctx->ClearRenderTargetView(f.rtv, kZero);
        auto &slot = fbos[fb_canon];
        slot = f;
        return &slot;
    }

    DepthEntry *get_or_create_depth(std::uint32_t zb_canon) {
        const std::uint32_t w = kBaseFboW * scale;
        const std::uint32_t h = kBaseFboH * scale;
        auto it = depths.find(zb_canon);
        if (it != depths.end() && it->second.tex && it->second.width == w && it->second.height == h) {
            return &it->second;
        }
        if (it != depths.end()) {
            safe_release(it->second.dsv);
            safe_release(it->second.tex);
        }
        DepthEntry d{};
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &d.tex)) || !d.tex) return nullptr;
        if (FAILED(device->CreateDepthStencilView(d.tex, nullptr, &d.dsv)) || !d.dsv) {
            safe_release(d.tex);
            return nullptr;
        }
        d.width = w;
        d.height = h;
        ctx->ClearDepthStencilView(d.dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 0.0f, 0u);
        auto &slot = depths[zb_canon];
        slot = d;
        return &slot;
    }

    ID3D11ShaderResourceView *ensure_self_copy(FboEntry &src_fbo) {
        if (!self_copy_tex || self_copy_w != src_fbo.width || self_copy_h != src_fbo.height) {
            safe_release(self_copy_srv);
            safe_release(self_copy_tex);
            D3D11_TEXTURE2D_DESC td{};
            td.Width = src_fbo.width;
            td.Height = src_fbo.height;
            td.MipLevels = 1u;
            td.ArraySize = 1u;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.SampleDesc.Count = 1u;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(device->CreateTexture2D(&td, nullptr, &self_copy_tex)) || !self_copy_tex) return nullptr;
            if (FAILED(device->CreateShaderResourceView(self_copy_tex, nullptr, &self_copy_srv)) || !self_copy_srv) {
                safe_release(self_copy_tex);
                return nullptr;
            }
            self_copy_w = src_fbo.width;
            self_copy_h = src_fbo.height;
        }
        ctx->CopyResource(self_copy_tex, src_fbo.tex);
        return self_copy_srv;
    }

    ID3D11DepthStencilState *get_ds_state(std::uint64_t key) {
        auto it = ds_cache.find(key);
        if (it != ds_cache.end()) return it->second;
        D3D11_DEPTH_STENCIL_DESC desc{};
        desc.DepthEnable = ((key & 1ull) != 0ull) ? TRUE : FALSE;
        desc.DepthWriteMask = ((key & 2ull) != 0ull) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = to_d3d_cmp(static_cast<std::uint32_t>((key >> 2u) & 7u));
        desc.StencilEnable = ((key & 32ull) != 0ull) ? TRUE : FALSE;
        desc.StencilReadMask = static_cast<UINT8>((key >> 8u) & 0xFFu);
        desc.StencilWriteMask = static_cast<UINT8>((key >> 16u) & 0xFFu);
        const D3D11_COMPARISON_FUNC sfn = to_d3d_cmp(static_cast<std::uint32_t>((key >> 24u) & 7u));
        const D3D11_STENCIL_OP sf = to_d3d_stencil_op(static_cast<std::uint32_t>((key >> 28u) & 7u));
        const D3D11_STENCIL_OP zf = to_d3d_stencil_op(static_cast<std::uint32_t>((key >> 32u) & 7u));
        const D3D11_STENCIL_OP zp = to_d3d_stencil_op(static_cast<std::uint32_t>((key >> 36u) & 7u));
        desc.FrontFace = {sf, zf, zp, sfn};
        desc.BackFace = desc.FrontFace;
        ID3D11DepthStencilState *st = nullptr;
        if (FAILED(device->CreateDepthStencilState(&desc, &st))) return nullptr;
        ds_cache[key] = st;
        return st;
    }

    ID3D11BlendState *get_blend_state(std::uint64_t key) {
        auto it = blend_cache.find(key);
        if (it != blend_cache.end()) return it->second;
        D3D11_BLEND_DESC desc{};
        auto &rt0 = desc.RenderTarget[0];
        rt0.BlendEnable = ((key & 1ull) != 0ull) ? TRUE : FALSE;
        if (rt0.BlendEnable) {
            rt0.SrcBlend = static_cast<D3D11_BLEND>((key >> 4u) & 0x1Fu);
            rt0.DestBlend = static_cast<D3D11_BLEND>((key >> 12u) & 0x1Fu);
            rt0.BlendOp = static_cast<D3D11_BLEND_OP>((key >> 20u) & 0x7u);
        } else {
            rt0.SrcBlend = D3D11_BLEND_ONE;
            rt0.DestBlend = D3D11_BLEND_ZERO;
            rt0.BlendOp = D3D11_BLEND_OP_ADD;
        }
        rt0.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt0.DestBlendAlpha = D3D11_BLEND_ZERO;
        rt0.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        rt0.RenderTargetWriteMask = static_cast<UINT8>((key >> 24u) & 0xFu);
        ID3D11BlendState *st = nullptr;
        if (FAILED(device->CreateBlendState(&desc, &st))) return nullptr;
        blend_cache[key] = st;
        return st;
    }

    ID3D11RasterizerState *get_raster_state(std::uint32_t key) {
        auto it = raster_cache.find(key);
        if (it != raster_cache.end()) return it->second;
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = D3D11_FILL_SOLID;
        if (key == 1u) desc.CullMode = D3D11_CULL_FRONT;      // cull CW
        else if (key == 2u) desc.CullMode = D3D11_CULL_BACK;  // cull CCW
        else desc.CullMode = D3D11_CULL_NONE;
        desc.FrontCounterClockwise = FALSE;
        desc.DepthClipEnable = FALSE;
        desc.ScissorEnable = TRUE;
        ID3D11RasterizerState *st = nullptr;
        if (FAILED(device->CreateRasterizerState(&desc, &st))) return nullptr;
        raster_cache[key] = st;
        return st;
    }

    void flush_locked() {
        if (!batch_active || batch_verts.empty() || !is_ready) {
            batch_verts.clear();
            batch_active = false;
            return;
        }
        FboEntry *fbo = get_or_create_fbo(batch_key.fb_canon);
        DepthEntry *dep = get_or_create_depth(batch_key.zb_canon);
        if (!fbo || !dep) {
            batch_verts.clear();
            batch_active = false;
            return;
        }

        // Unbind SRVs before binding RTV to avoid D3D11 RTV/SRV hazard warnings.
        ID3D11ShaderResourceView *null_srv = nullptr;
        ctx->PSSetShaderResources(0u, 1u, &null_srv);

        ctx->OMSetRenderTargets(1u, &fbo->rtv, dep->dsv);
        fbo->ge_active = true;
        fbo->last_fb_addr = batch_key.fb_addr;
        fbo->last_fb_stride = batch_key.fb_stride;
        fbo->last_fb_format = batch_key.fb_format;
        if (batch_key.fb_stride <= 256u || batch_key.fb_canon >= 0x04110000u) {
            fbo->dirty_for_cpu_sync = true;
        }

        D3D11_VIEWPORT vp{};
        vp.TopLeftX = 0.0f;
        vp.TopLeftY = 0.0f;
        vp.Width = static_cast<float>(fbo->width);
        vp.Height = static_cast<float>(fbo->height);
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        ctx->RSSetViewports(1u, &vp);

        D3D11_RECT sc{};
        sc.left = std::clamp<LONG>(batch_key.sc_x1 * static_cast<std::int32_t>(scale), 0,
                                   static_cast<LONG>(fbo->width));
        sc.top = std::clamp<LONG>(batch_key.sc_y1 * static_cast<std::int32_t>(scale), 0,
                                  static_cast<LONG>(fbo->height));
        sc.right = std::clamp<LONG>((batch_key.sc_x2 + 1) * static_cast<std::int32_t>(scale), sc.left,
                                    static_cast<LONG>(fbo->width));
        sc.bottom = std::clamp<LONG>((batch_key.sc_y2 + 1) * static_cast<std::int32_t>(scale), sc.top,
                                     static_cast<LONG>(fbo->height));
        ctx->RSSetScissorRects(1u, &sc);

        if (auto *rs = get_raster_state(batch_key.raster_key)) ctx->RSSetState(rs);
        if (auto *ds = get_ds_state(batch_key.ds_key)) ctx->OMSetDepthStencilState(ds, batch_key.stencil_ref);
        if (auto *bs = get_blend_state(batch_key.blend_key)) {
            const float bf[4] = {
                static_cast<float>(batch_key.blend_factor_rgb & 0xFFu) / 255.0f,
                static_cast<float>((batch_key.blend_factor_rgb >> 8u) & 0xFFu) / 255.0f,
                static_cast<float>((batch_key.blend_factor_rgb >> 16u) & 0xFFu) / 255.0f,
                1.0f,
            };
            ctx->OMSetBlendState(bs, bf, 0xFFFFFFFFu);
        }

        D3D11_MAPPED_SUBRESOURCE cb_map{};
        if (SUCCEEDED(ctx->Map(ge_cb, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &cb_map))) {
            std::memcpy(cb_map.pData, &batch_key.ps_params, sizeof(GePsParams));
            ctx->Unmap(ge_cb, 0u);
        }

        ctx->IASetInputLayout(ge_layout);
        ctx->IASetPrimitiveTopology(batch_key.is_lines ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST
                                                       : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(ge_vs, nullptr, 0u);
        ctx->PSSetShader(ge_ps, nullptr, 0u);
        ctx->PSSetConstantBuffers(0u, 1u, &ge_cb);
        if (batch_key.srv != nullptr) {
            ctx->PSSetShaderResources(0u, 1u, &batch_key.srv);
            ID3D11SamplerState *samp = samplers[batch_key.sampler_idx & 7u];
            ctx->PSSetSamplers(0u, 1u, &samp);
        }

        const UINT stride = sizeof(GpuVertex);
        const UINT offset = 0u;
        ctx->IASetVertexBuffers(0u, 1u, &ge_vb, &stride, &offset);

        std::size_t cursor = 0u;
        while (cursor < batch_verts.size()) {
            std::size_t chunk = std::min<std::size_t>(batch_verts.size() - cursor, kMaxBatchVerts);
            const std::size_t align = batch_key.is_lines ? 2u : 3u;
            chunk = (chunk / align) * align;
            if (chunk == 0u) break;
            D3D11_MAPPED_SUBRESOURCE vb_map{};
            if (SUCCEEDED(ctx->Map(ge_vb, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &vb_map))) {
                std::memcpy(vb_map.pData, batch_verts.data() + cursor, chunk * sizeof(GpuVertex));
                ctx->Unmap(ge_vb, 0u);
                ctx->Draw(static_cast<UINT>(chunk), 0u);
            }
            cursor += chunk;
        }

        ctx->PSSetShaderResources(0u, 1u, &null_srv);
        batch_verts.clear();
        batch_active = false;
    }

    ID3D11ShaderResourceView *resolve_gpu_texture(const psprecomp::GuestMemory &mem, GeContext &ge,
                                                  std::uint32_t fb_canon, bool through,
                                                  float &uv_scale_u, float &uv_scale_v,
                                                  bool &force_clamp_uv, bool &is_self_fb) {
        uv_scale_u = 1.0f;
        uv_scale_v = 1.0f;
        force_clamp_uv = false;
        is_self_fb = false;
        if (!ge.texture.enabled || ge.clear_mode) return nullptr;

        const std::uint32_t tex_canon = ge.texture.address & 0x0FFFFFFFu;
        const bool direct_color_fmt =
            ge.texture.format == TextureFormat::Rgba8888 || ge.texture.format == TextureFormat::Rgba5650 ||
            ge.texture.format == TextureFormat::Rgba5551 || ge.texture.format == TextureFormat::Rgba4444;

        // 1) Hi-res Render-to-Texture (RTT) match: sample active hi-res FBO SRV directly!
        if (!ge.texture.swizzled && direct_color_fmt && tex_canon != 0u) {
            // Flush pending draws into this FBO (or current FBO) BEFORE lookup so newly rendered FBOs are visible!
            if (batch_active && (batch_key.fb_canon == tex_canon || tex_canon == fb_canon)) {
                flush_locked();
            }
            auto it = fbos.find(tex_canon);
            if (it != fbos.end() && it->second.ge_active && it->second.srv != nullptr) {
                const float tw = static_cast<float>(std::clamp<std::uint32_t>(ge.texture.width, 1u, 512u));
                const float th = static_cast<float>(std::clamp<std::uint32_t>(ge.texture.height, 1u, 512u));
                if (through) {
                    uv_scale_u = 1.0f / static_cast<float>(kBaseFboW);
                    uv_scale_v = 1.0f / static_cast<float>(kBaseFboH);
                } else {
                    uv_scale_u = tw / static_cast<float>(kBaseFboW);
                    uv_scale_v = th / static_cast<float>(kBaseFboH);
                }
                force_clamp_uv = (th > static_cast<float>(kBaseFboH));
                ++ge.stats.tex_cache_hits;
                if (tex_canon == fb_canon) {
                    is_self_fb = true;
                    return ensure_self_copy(it->second);
                }
                return it->second.srv;
            }
        }

        // 2) Standard CPU-decoded texture cached by TexCacheKey + raw_hash.
        GeContext::TexCacheKey key{};
        const GeContext::CachedTexture *cached = resolve_cached_texture_for_hw(mem, ge, key);
        if (!cached || cached->decoded.rgba.empty() || cached->decoded.width == 0u ||
            cached->decoded.height == 0u) {
            return nullptr;
        }
        const auto &dec = cached->decoded;
        if (through) {
            uv_scale_u = 1.0f / static_cast<float>(dec.width);
            uv_scale_v = 1.0f / static_cast<float>(dec.height);
        }

        auto git = gpu_tex_cache.find(key);
        if (git != gpu_tex_cache.end() && git->second.srv != nullptr &&
            git->second.width == dec.width && git->second.height == dec.height &&
            git->second.raw_hash == cached->raw_hash) {
            return git->second.srv;
        }

        if (gpu_tex_cache.size() >= 512u && git == gpu_tex_cache.end()) {
            flush_locked();
            for (auto &[k, e] : gpu_tex_cache) {
                safe_release(e.srv);
                safe_release(e.tex);
            }
            gpu_tex_cache.clear();
        }

        if (git != gpu_tex_cache.end() && git->second.tex != nullptr &&
            git->second.width == dec.width && git->second.height == dec.height) {
            // In-place update when texture content changed at the same key/dimensions.
            if (batch_active && batch_key.srv == git->second.srv) flush_locked();
            ctx->UpdateSubresource(git->second.tex, 0u, nullptr, dec.rgba.data(),
                                   dec.width * sizeof(std::uint32_t), 0u);
            git->second.raw_hash = cached->raw_hash;
            return git->second.srv;
        }

        if (git != gpu_tex_cache.end()) {
            if (batch_active && batch_key.srv == git->second.srv) flush_locked();
            safe_release(git->second.srv);
            safe_release(git->second.tex);
        }

        GpuTexEntry entry{};
        D3D11_TEXTURE2D_DESC td{};
        td.Width = dec.width;
        td.Height = dec.height;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init_data{};
        init_data.pSysMem = dec.rgba.data();
        init_data.SysMemPitch = dec.width * sizeof(std::uint32_t);
        if (FAILED(device->CreateTexture2D(&td, &init_data, &entry.tex)) || !entry.tex) return nullptr;
        if (FAILED(device->CreateShaderResourceView(entry.tex, nullptr, &entry.srv)) || !entry.srv) {
            safe_release(entry.tex);
            return nullptr;
        }
        entry.width = dec.width;
        entry.height = dec.height;
        entry.raw_hash = cached->raw_hash;
        gpu_tex_cache[key] = entry;
        return entry.srv;
    }

    BatchKey build_batch_key(const GeContext &ge, bool is_lines, bool is_sprite, bool through,
                             ID3D11ShaderResourceView *srv, bool force_clamp_uv) const noexcept {
        BatchKey k{};
        k.fb_canon = ge.fb_address & 0x0FFFFFFFu;
        k.fb_addr = ge.fb_address;
        k.fb_stride = ge.fb_stride;
        k.fb_format = ge.fb_format;
        k.zb_canon = ge.zb_address & 0x0FFFFFFFu;
        k.is_lines = is_lines;
        k.srv = srv;
        k.sc_x1 = ge.scissor_x1;
        k.sc_y1 = ge.scissor_y1;
        k.sc_x2 = ge.scissor_x2;
        k.sc_y2 = ge.scissor_y2;

        // STRICT ZERO-BLEED RULE: honor TFLT authentically!
        // NEAREST (0/0) -> D3D11_FILTER_MIN_MAG_MIP_POINT; LINEAR (1/1) -> D3D11_FILTER_MIN_MAG_MIP_LINEAR.
        const bool linear = ((ge.texture.mag_filter & 1u) != 0u) || ((ge.texture.min_filter & 1u) != 0u);
        const bool clamp_s = force_clamp_uv || (ge.texture.wrap_s != 0u);
        const bool clamp_t = force_clamp_uv || (ge.texture.wrap_t != 0u);
        k.sampler_idx = (linear ? 1u : 0u) | (clamp_s ? 2u : 0u) | (clamp_t ? 4u : 0u);

        if (ge.clear_mode) {
            k.ps_params.flags = kPsFlagClearMode;
            k.raster_key = 0u; // cull none
            // Depth: ALWAYS if clear_depth else disabled
            std::uint64_t ds = 0ull;
            if (ge.clear_depth) {
                ds |= 1ull;          // DepthEnable
                ds |= 2ull;          // DepthWrite
                ds |= (1ull << 2u);  // ALWAYS
            }
            if (ge.clear_alpha) {
                ds |= 32ull;                  // StencilEnable
                ds |= (0xFFull << 8u);        // ReadMask
                ds |= (0xFFull << 16u);       // WriteMask
                ds |= (1ull << 24u);          // ALWAYS
                ds |= (2ull << 36u);          // ZPASS = REPLACE
                k.stencil_ref = 0u;           // set per-sprite if needed
            }
            k.ds_key = ds;
            std::uint32_t wmask = 0u;
            if (ge.clear_color) wmask |= (D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN |
                                          D3D11_COLOR_WRITE_ENABLE_BLUE);
            if (ge.clear_alpha) wmask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
            k.blend_key = (static_cast<std::uint64_t>(wmask) << 24u);
            return k;
        }

        // Rasterizer culling
        if (through || is_sprite || is_lines || !ge.cull_enabled) {
            k.raster_key = 0u;
        } else {
            k.raster_key = ge.cull_cw ? 1u : 2u;
        }

        // Depth & stencil state
        std::uint64_t ds = 0ull;
        if (ge.depth_test_enabled) {
            ds |= 1ull;
            if (ge.depth_write_enabled) ds |= 2ull;
            ds |= (static_cast<std::uint64_t>(ge.depth_func & 7u) << 2u);
        }
        const bool stencil_writes_alpha =
            ge.stencil_test_enabled && (ge.stencil_zpass == 1u || ge.stencil_zpass == 2u);
        const bool stencil_keeps_alpha = ge.stencil_test_enabled && ge.stencil_zpass == 0u;
        if (ge.stencil_test_enabled) {
            ds |= 32ull;
            ds |= (static_cast<std::uint64_t>(ge.stencil_mask & 0xFFu) << 8u);
            ds |= (static_cast<std::uint64_t>(~(ge.color_write_mask >> 24u) & 0xFFu) << 16u);
            ds |= (static_cast<std::uint64_t>(ge.stencil_func & 7u) << 24u);
            ds |= (static_cast<std::uint64_t>(ge.stencil_sfail & 7u) << 28u);
            ds |= (static_cast<std::uint64_t>(ge.stencil_zfail & 7u) << 32u);
            ds |= (static_cast<std::uint64_t>(ge.stencil_zpass & 7u) << 36u);
            k.stencil_ref = ge.stencil_ref & 0xFFu;
        }
        k.ds_key = ds;

        // Blending + PSP color write mask + PSP alpha-channel stencil semantics
        const bool blend_is_replace = ge.blend_enabled && ge.blend_op == 0u &&
                                      ge.blend_src == 10u && (ge.blend_fixa & 0x00FFFFFFu) == 0x00FFFFFFu &&
                                      ge.blend_dst == 10u && (ge.blend_fixb & 0x00FFFFFFu) == 0x000000u;
        const bool do_blend = ge.blend_enabled && !blend_is_replace;

        std::uint32_t wmask = 0u;
        if ((ge.color_write_mask & 0x000000FFu) != 0x000000FFu) wmask |= D3D11_COLOR_WRITE_ENABLE_RED;
        if ((ge.color_write_mask & 0x0000FF00u) != 0x0000FF00u) wmask |= D3D11_COLOR_WRITE_ENABLE_GREEN;
        if ((ge.color_write_mask & 0x00FF0000u) != 0x00FF0000u) wmask |= D3D11_COLOR_WRITE_ENABLE_BLUE;
        const bool alpha_masked = (ge.color_write_mask & 0xFF000000u) == 0xFF000000u;
        if (!alpha_masked) {
            if (stencil_writes_alpha) {
                wmask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
            } else if (!stencil_keeps_alpha && !do_blend && !blend_is_replace) {
                wmask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
            }
        }

        std::uint32_t flags = 0u;
        std::uint64_t bk = static_cast<std::uint64_t>(wmask) << 24u;
        if (do_blend) {
            const D3D11_BLEND_OP bop = to_d3d_blend_op(ge.blend_op);
            D3D11_BLEND sb = D3D11_BLEND_ONE;
            D3D11_BLEND db = D3D11_BLEND_ZERO;
            if (bop == D3D11_BLEND_OP_MIN || bop == D3D11_BLEND_OP_MAX) {
                sb = D3D11_BLEND_ONE;
                db = D3D11_BLEND_ONE;
            } else {
                if (ge.blend_src == 7u || ge.blend_dst == 6u || ge.blend_dst == 7u) {
                    flags |= kPsFlagDoubleSrcAlpha;
                }
                const bool src_fix_var = ge.blend_src == 10u && (ge.blend_fixa & 0x00FFFFFFu) != 0u &&
                                         (ge.blend_fixa & 0x00FFFFFFu) != 0x00FFFFFFu;
                const bool dst_fix_var = ge.blend_dst == 10u && (ge.blend_fixb & 0x00FFFFFFu) != 0u &&
                                         (ge.blend_fixb & 0x00FFFFFFu) != 0x00FFFFFFu;
                if (src_fix_var && dst_fix_var && (ge.blend_fixa & 0x00FFFFFFu) != (ge.blend_fixb & 0x00FFFFFFu)) {
                    flags |= kPsFlagMulFixA;
                    k.ps_params.fixa_r = static_cast<float>(ge.blend_fixa & 0xFFu) / 255.0f;
                    k.ps_params.fixa_g = static_cast<float>((ge.blend_fixa >> 8u) & 0xFFu) / 255.0f;
                    k.ps_params.fixa_b = static_cast<float>((ge.blend_fixa >> 16u) & 0xFFu) / 255.0f;
                    sb = D3D11_BLEND_ONE;
                    db = D3D11_BLEND_BLEND_FACTOR;
                    k.blend_factor_rgb = ge.blend_fixb & 0x00FFFFFFu;
                } else {
                    if (ge.blend_src == 6u) {
                        flags |= kPsFlagPremul2xSrcAlpha;
                        sb = D3D11_BLEND_ONE;
                    } else {
                        sb = to_d3d_blend_factor(ge.blend_src, true, ge.blend_fixa);
                    }
                    db = to_d3d_blend_factor(ge.blend_dst, false, ge.blend_fixb);
                    if (src_fix_var) k.blend_factor_rgb = ge.blend_fixa & 0x00FFFFFFu;
                    else if (dst_fix_var) k.blend_factor_rgb = ge.blend_fixb & 0x00FFFFFFu;
                }
            }
            bk |= 1ull;
            bk |= (static_cast<std::uint64_t>(sb) << 4u);
            bk |= (static_cast<std::uint64_t>(db) << 12u);
            bk |= (static_cast<std::uint64_t>(bop) << 20u);
        }
        k.blend_key = bk;

        // Pixel shader constants
        if (srv != nullptr) {
            flags |= kPsFlagTexEnable;
            // PSP RGB565 (Rgba5650) has no alpha channel: sampled texture alpha is always 1.0.
            if (ge.texture.alpha_from_texture && ge.texture.format != TextureFormat::Rgba5650) {
                flags |= kPsFlagTcc;
            }
            if (ge.texture.color_double) flags |= kPsFlagColorDouble;
        }
        if (ge.alpha_test_enabled) flags |= kPsFlagAlphaTest;
        if (ge.color_test_enabled) flags |= kPsFlagColorTest;
        if (stencil_writes_alpha) {
            flags |= kPsFlagStencilOverrideAlpha;
            k.ps_params.stencil_alpha =
                (ge.stencil_zpass == 2u) ? (static_cast<float>(ge.stencil_ref & 0xFFu) / 255.0f) : 0.0f;
        }
        k.ps_params.flags = flags;
        k.ps_params.tex_func = ge.texture.function & 7u;
        k.ps_params.alpha_func = ge.alpha_func & 7u;
        k.ps_params.alpha_ref = ge.alpha_ref & 0xFFu;
        k.ps_params.alpha_mask = ge.alpha_mask & 0xFFu;
        k.ps_params.ctest_func = ge.color_test_func & 3u;
        k.ps_params.ctest_ref = ge.color_test_ref & 0x00FFFFFFu;
        k.ps_params.ctest_mask = ge.color_test_mask & 0x00FFFFFFu;
        k.ps_params.tec_r = static_cast<float>(ge.texture.tex_env_color & 0xFFu) / 255.0f;
        k.ps_params.tec_g = static_cast<float>((ge.texture.tex_env_color >> 8u) & 0xFFu) / 255.0f;
        k.ps_params.tec_b = static_cast<float>((ge.texture.tex_env_color >> 16u) & 0xFFu) / 255.0f;
        return k;
    }

    static inline GpuVertex make_gpu_vertex(const ScreenVertex &sv, bool through, float uv_su, float uv_sv,
                                            std::uint32_t override_color, std::uint32_t override_spec,
                                            bool use_override_color, float override_z, bool use_override_z) noexcept {
        constexpr float kInvFboW = 2.0f / static_cast<float>(kBaseFboW);
        constexpr float kInvFboH = 2.0f / static_cast<float>(kBaseFboH);
        constexpr float kInv65535 = 1.0f / 65535.0f;
        constexpr float kInv255 = 1.0f / 255.0f;

        const float ndc_x = sv.x * kInvFboW - 1.0f;
        const float ndc_y = 1.0f - sv.y * kInvFboH;
        const float z_val = use_override_z ? override_z : sv.z;
        const float ndc_z = std::clamp(z_val * kInv65535, 0.0f, 1.0f);

        float w = 1.0f;
        if (!through && sv.inv_w > 1e-6f) {
            w = 1.0f / sv.inv_w;
        }
        const std::uint32_t col = use_override_color ? override_color : sv.color;
        const std::uint32_t sp = use_override_color ? override_spec : sv.spec;
        return GpuVertex{
            ndc_x * w,
            ndc_y * w,
            ndc_z * w,
            w,
            sv.u * uv_su,
            sv.v * uv_sv,
            static_cast<float>(col & 0xFFu) * kInv255,
            static_cast<float>((col >> 8u) & 0xFFu) * kInv255,
            static_cast<float>((col >> 16u) & 0xFFu) * kInv255,
            static_cast<float>((col >> 24u) & 0xFFu) * kInv255,
            static_cast<float>(sp & 0xFFu) * kInv255,
            static_cast<float>((sp >> 8u) & 0xFFu) * kInv255,
            static_cast<float>((sp >> 16u) & 0xFFu) * kInv255,
        };
    }

    void begin_batch(const BatchKey &key) {
        if (batch_active && !(batch_key == key)) {
            flush_locked();
        }
        if (!batch_active) {
            batch_key = key;
            batch_active = true;
        }
    }

    bool ensure_dynamic_tex(ID3D11Texture2D *&tex, ID3D11ShaderResourceView *&srv,
                            std::uint32_t &cur_w, std::uint32_t &cur_h,
                            std::uint32_t w, std::uint32_t h) {
        if (tex && srv && cur_w == w && cur_h == h) return true;
        safe_release(srv);
        safe_release(tex);
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_DYNAMIC;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &tex)) || !tex) return false;
        if (FAILED(device->CreateShaderResourceView(tex, nullptr, &srv)) || !srv) {
            safe_release(tex);
            return false;
        }
        cur_w = w;
        cur_h = h;
        return true;
    }

    bool upload_dynamic_rgba(ID3D11Texture2D *&tex, ID3D11ShaderResourceView *&srv,
                             std::uint32_t &cur_w, std::uint32_t &cur_h,
                             const std::uint32_t *rgba, std::uint32_t w, std::uint32_t h) {
        if (!rgba || w == 0u || h == 0u) return false;
        if (!ensure_dynamic_tex(tex, srv, cur_w, cur_h, w, h)) return false;
        D3D11_MAPPED_SUBRESOURCE m{};
        if (FAILED(ctx->Map(tex, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &m))) return false;
        const std::size_t row_bytes = static_cast<std::size_t>(w) * sizeof(std::uint32_t);
        auto *dst = static_cast<std::uint8_t *>(m.pData);
        const auto *src = reinterpret_cast<const std::uint8_t *>(rgba);
        for (std::uint32_t y = 0u; y < h; ++y) {
            std::memcpy(dst + static_cast<std::size_t>(y) * m.RowPitch, src + static_cast<std::size_t>(y) * row_bytes,
                        row_bytes);
        }
        ctx->Unmap(tex, 0u);
        return true;
    }

    bool ensure_rtt_sync_targets(std::uint32_t w, std::uint32_t h) {
        if (rtt_sync_tex && rtt_sync_rtv && rtt_sync_stage && rtt_sync_w == w && rtt_sync_h == h) return true;
        safe_release(rtt_sync_stage);
        safe_release(rtt_sync_rtv);
        safe_release(rtt_sync_tex);
        rtt_sync_w = rtt_sync_h = 0u;

        D3D11_TEXTURE2D_DESC td{};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &rtt_sync_tex)) || !rtt_sync_tex) return false;
        if (FAILED(device->CreateRenderTargetView(rtt_sync_tex, nullptr, &rtt_sync_rtv)) || !rtt_sync_rtv) {
            safe_release(rtt_sync_tex);
            return false;
        }
        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0u;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &rtt_sync_stage)) || !rtt_sync_stage) {
            safe_release(rtt_sync_rtv);
            safe_release(rtt_sync_tex);
            return false;
        }
        rtt_sync_w = w;
        rtt_sync_h = h;
        return true;
    }

    void sync_offscreen_rtts_to_vram(psprecomp::GuestMemory &mem) {
        for (auto &[canon, fbo] : fbos) {
            if (!fbo.dirty_for_cpu_sync || !fbo.srv) continue;
            fbo.dirty_for_cpu_sync = false;
            const std::uint32_t stride = fbo.last_fb_stride;
            if (stride == 0u || fbo.last_fb_addr == 0u) continue;
            const std::uint32_t w = std::min<std::uint32_t>(stride, kBaseFboW);
            const std::uint32_t h = std::min<std::uint32_t>(stride <= 256u ? 256u : kBaseFboH, kBaseFboH);
            if (!ensure_rtt_sync_targets(w, h)) continue;

            ID3D11ShaderResourceView *null_srv = nullptr;
            ctx->PSSetShaderResources(0u, 1u, &null_srv);
            ctx->OMSetRenderTargets(1u, &rtt_sync_rtv, nullptr);
            D3D11_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
            ctx->RSSetViewports(1u, &vp);
            ctx->RSSetState(pres_raster);
            ctx->OMSetDepthStencilState(pres_ds, 0u);
            const float bf[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            ctx->OMSetBlendState(pres_opaque_blend, bf, 0xFFFFFFFFu);

            PresentParams pp{};
            pp.src_w = static_cast<float>(w * scale);
            pp.src_h = static_cast<float>(h * scale);
            pp.dst_w = static_cast<float>(w);
            pp.dst_h = static_cast<float>(h);
            pp.uv_max_x = static_cast<float>(w) / static_cast<float>(kBaseFboW);
            pp.uv_max_y = static_cast<float>(h) / static_cast<float>(kBaseFboH);
            pp.filter_mode = 1u;
            pp.mode_flags = 2u; // preserve RGBA alpha
            D3D11_MAPPED_SUBRESOURCE cb_map{};
            if (SUCCEEDED(ctx->Map(pres_cb, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &cb_map))) {
                std::memcpy(cb_map.pData, &pp, sizeof(PresentParams));
                ctx->Unmap(pres_cb, 0u);
            }
            ctx->IASetInputLayout(nullptr);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(pres_vs, nullptr, 0u);
            ctx->PSSetShader(pres_ps, nullptr, 0u);
            ctx->PSSetConstantBuffers(0u, 1u, &pres_cb);
            ctx->PSSetShaderResources(0u, 1u, &fbo.srv);
            ID3D11SamplerState *pres_samps[2] = {samplers[6], samplers[7]};
            ctx->PSSetSamplers(0u, 2u, pres_samps);
            ctx->Draw(3u, 0u);
            ctx->PSSetShaderResources(0u, 1u, &null_srv);

            ctx->CopyResource(rtt_sync_stage, rtt_sync_tex);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx->Map(rtt_sync_stage, 0u, D3D11_MAP_READ, 0u, &mapped)) || !mapped.pData) continue;

            const std::uint32_t fmt = fbo.last_fb_format & 3u;
            const std::uint32_t bpp = (fmt == 3u) ? 4u : 2u;
            const std::uint32_t row_bytes = w * bpp;
            for (std::uint32_t y = 0u; y < h; ++y) {
                const std::uint32_t dst_addr = fbo.last_fb_addr + y * stride * bpp;
                std::uint8_t *dst_ptr = mem.raw_pointer(dst_addr, row_bytes);
                if (!dst_ptr) continue;
                const auto *src_row = reinterpret_cast<const std::uint32_t *>(
                    static_cast<const std::uint8_t *>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch);
                if (fmt == 3u) {
                    std::memcpy(dst_ptr, src_row, row_bytes);
                } else if (fmt == 0u) {
                    auto *d16 = reinterpret_cast<std::uint16_t *>(dst_ptr);
                    for (std::uint32_t x = 0u; x < w; ++x) {
                        const std::uint32_t c = src_row[x];
                        const std::uint32_t r = (c >> 3u) & 0x1Fu;
                        const std::uint32_t g = (c >> 10u) & 0x3Fu;
                        const std::uint32_t b = (c >> 19u) & 0x1Fu;
                        d16[x] = static_cast<std::uint16_t>(r | (g << 5u) | (b << 11u));
                    }
                } else if (fmt == 1u) {
                    auto *d16 = reinterpret_cast<std::uint16_t *>(dst_ptr);
                    for (std::uint32_t x = 0u; x < w; ++x) {
                        const std::uint32_t c = src_row[x];
                        const std::uint32_t r = (c >> 3u) & 0x1Fu;
                        const std::uint32_t g = (c >> 11u) & 0x1Fu;
                        const std::uint32_t b = (c >> 19u) & 0x1Fu;
                        const std::uint32_t a = ((c >> 31u) & 1u);
                        d16[x] = static_cast<std::uint16_t>(r | (g << 5u) | (b << 10u) | (a << 15u));
                    }
                } else {
                    auto *d16 = reinterpret_cast<std::uint16_t *>(dst_ptr);
                    for (std::uint32_t x = 0u; x < w; ++x) {
                        const std::uint32_t c = src_row[x];
                        const std::uint32_t r = (c >> 4u) & 0xFu;
                        const std::uint32_t g = (c >> 12u) & 0xFu;
                        const std::uint32_t b = (c >> 20u) & 0xFu;
                        const std::uint32_t a = (c >> 28u) & 0xFu;
                        d16[x] = static_cast<std::uint16_t>(r | (g << 4u) | (b << 8u) | (a << 12u));
                    }
                }
            }
            ctx->Unmap(rtt_sync_stage, 0u);
        }
    }

    bool draw_present_pass_locked(ID3D11ShaderResourceView *game_srv, float src_w, float src_h,
                                  float uv_max_x, float uv_max_y,
                                  int client_w, int client_h, int dst_x, int dst_y, int dst_w, int dst_h,
                                  platform::ScaleFilter filter, bool draw_overlay,
                                  std::uint32_t ov_w, std::uint32_t ov_h) {
        if (!swapchain || !is_ready || client_w <= 0 || client_h <= 0) return false;
        if (client_w != swap_w || client_h != swap_h) {
            ctx->OMSetRenderTargets(0u, nullptr, nullptr);
            safe_release(swap_rtv);
            if (FAILED(swapchain->ResizeBuffers(0u, static_cast<UINT>(client_w), static_cast<UINT>(client_h),
                                                DXGI_FORMAT_UNKNOWN, 0u)) ||
                !recreate_swap_rtv(client_w, client_h)) {
                return false;
            }
        }

        ID3D11ShaderResourceView *null_srv = nullptr;
        ctx->PSSetShaderResources(0u, 1u, &null_srv);
        ctx->OMSetRenderTargets(1u, &swap_rtv, nullptr);
        static constexpr float kBlack[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        ctx->ClearRenderTargetView(swap_rtv, kBlack);

        if (game_srv && dst_w > 0 && dst_h > 0) {
            D3D11_VIEWPORT vp{};
            vp.TopLeftX = static_cast<float>(dst_x);
            vp.TopLeftY = static_cast<float>(dst_y);
            vp.Width = static_cast<float>(dst_w);
            vp.Height = static_cast<float>(dst_h);
            vp.MinDepth = 0.0f;
            vp.MaxDepth = 1.0f;
            ctx->RSSetViewports(1u, &vp);
            ctx->RSSetState(pres_raster);
            ctx->OMSetDepthStencilState(pres_ds, 0u);
            ctx->OMSetBlendState(pres_opaque_blend, nullptr, 0xFFFFFFFFu);

            D3D11_MAPPED_SUBRESOURCE cb_map{};
            if (SUCCEEDED(ctx->Map(pres_cb, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &cb_map))) {
                PresentParams pp{};
                pp.src_w = src_w;
                pp.src_h = src_h;
                pp.dst_w = static_cast<float>(dst_w);
                pp.dst_h = static_cast<float>(dst_h);
                pp.uv_max_x = uv_max_x;
                pp.uv_max_y = uv_max_y;
                pp.filter_mode = (filter == platform::ScaleFilter::Nearest)
                                     ? 0u
                                     : (filter == platform::ScaleFilter::Linear ? 1u : 2u);
                pp.mode_flags = 0u;
                std::memcpy(cb_map.pData, &pp, sizeof(pp));
                ctx->Unmap(pres_cb, 0u);
            }

            ctx->IASetInputLayout(nullptr);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(pres_vs, nullptr, 0u);
            ctx->PSSetShader(pres_ps, nullptr, 0u);
            ctx->PSSetConstantBuffers(0u, 1u, &pres_cb);
            ctx->PSSetShaderResources(0u, 1u, &game_srv);
            // samplers[7] = linear+clamp, samplers[6] = point+clamp
            ID3D11SamplerState *samps[2] = {samplers[7], samplers[6]};
            ctx->PSSetSamplers(0u, 2u, samps);
            ctx->Draw(3u, 0u);

            if (draw_overlay && overlay_srv != nullptr && ov_w > 0u && ov_h > 0u) {
                ctx->OMSetBlendState(pres_overlay_blend, nullptr, 0xFFFFFFFFu);
                if (SUCCEEDED(ctx->Map(pres_cb, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &cb_map))) {
                    PresentParams pp{};
                    pp.src_w = static_cast<float>(ov_w);
                    pp.src_h = static_cast<float>(ov_h);
                    pp.dst_w = static_cast<float>(dst_w);
                    pp.dst_h = static_cast<float>(dst_h);
                    pp.uv_max_x = 1.0f;
                    pp.uv_max_y = 1.0f;
                    pp.filter_mode = 2u;
                    pp.mode_flags = 1u;
                    std::memcpy(cb_map.pData, &pp, sizeof(pp));
                    ctx->Unmap(pres_cb, 0u);
                }
                ctx->PSSetShaderResources(0u, 1u, &overlay_srv);
                ctx->Draw(3u, 0u);
            }
            ctx->PSSetShaderResources(0u, 1u, &null_srv);
        }

        const HRESULT phr = swapchain->Present(0u, 0u);
        return phr != DXGI_ERROR_DEVICE_REMOVED && phr != DXGI_ERROR_DEVICE_RESET;
    }
};

D3D11GeBackend::D3D11GeBackend() : impl_(new Impl()) {}
D3D11GeBackend::~D3D11GeBackend() {
    shutdown();
    delete impl_;
}

bool D3D11GeBackend::init(void *hwnd, int init_w, int init_h, std::uint32_t internal_scale) {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->release_all();
    impl_->scale = sanitize_scale(internal_scale);

    HMODULE d3d11_mod = LoadLibraryA("d3d11.dll");
    HMODULE compiler_mod = LoadLibraryA("d3dcompiler_47.dll");
    if (!d3d11_mod || !compiler_mod) return false;

    using PfnCreateDevice = HRESULT(WINAPI *)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT,
                                              const D3D_FEATURE_LEVEL *, UINT, UINT,
                                              ID3D11Device **, D3D_FEATURE_LEVEL *,
                                              ID3D11DeviceContext **);
    using PfnCompile = HRESULT(WINAPI *)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *,
                                         ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT,
                                         ID3DBlob **, ID3DBlob **);
    void *raw_create = reinterpret_cast<void *>(GetProcAddress(d3d11_mod, "D3D11CreateDevice"));
    void *raw_compile = reinterpret_cast<void *>(GetProcAddress(compiler_mod, "D3DCompile"));
    if (!raw_create || !raw_compile) return false;
    auto create_fn = reinterpret_cast<PfnCreateDevice>(raw_create);
    auto compile_fn = reinterpret_cast<PfnCompile>(raw_compile);

    static constexpr D3D_FEATURE_LEVEL kLevels[] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };
    D3D_FEATURE_LEVEL chosen{};
    HRESULT hr = create_fn(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0u, kLevels, 3u, D3D11_SDK_VERSION,
                           &impl_->device, &chosen, &impl_->ctx);
    if (FAILED(hr) || !impl_->device || !impl_->ctx) {
        // Software WARP fallback for headless CI / GPU-less environments.
        hr = create_fn(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0u, kLevels, 3u, D3D11_SDK_VERSION,
                       &impl_->device, &chosen, &impl_->ctx);
        if (FAILED(hr) || !impl_->device || !impl_->ctx) {
            impl_->release_all();
            return false;
        }
    }

    if (hwnd != nullptr) {
        IDXGIDevice *dxgi_dev = nullptr;
        IDXGIAdapter *adapter = nullptr;
        IDXGIFactory *factory = nullptr;
        if (SUCCEEDED(impl_->device->QueryInterface(kIidIDXGIDevice, reinterpret_cast<void **>(&dxgi_dev))) &&
            dxgi_dev) {
            if (SUCCEEDED(dxgi_dev->GetParent(kIidIDXGIAdapter, reinterpret_cast<void **>(&adapter))) && adapter) {
                (void)adapter->GetParent(kIidIDXGIFactory, reinterpret_cast<void **>(&factory));
                adapter->Release();
            }
            dxgi_dev->Release();
        }
        if (!factory) {
            impl_->release_all();
            return false;
        }
        DXGI_SWAP_CHAIN_DESC scd{};
        scd.BufferCount = 1u;
        scd.BufferDesc.Width = static_cast<UINT>(std::max(1, init_w));
        scd.BufferDesc.Height = static_cast<UINT>(std::max(1, init_h));
        scd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.OutputWindow = static_cast<HWND>(hwnd);
        scd.SampleDesc.Count = 1u;
        scd.Windowed = TRUE;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        hr = factory->CreateSwapChain(impl_->device, &scd, &impl_->swapchain);
        (void)factory->MakeWindowAssociation(static_cast<HWND>(hwnd), DXGI_MWA_NO_ALT_ENTER);
        factory->Release();
        if (FAILED(hr) || !impl_->swapchain ||
            !impl_->recreate_swap_rtv(std::max(1, init_w), std::max(1, init_h))) {
            impl_->release_all();
            return false;
        }
    }

    auto compile_shader = [&](const char *src, const char *target, ID3DBlob *&out_blob) -> bool {
        ID3DBlob *err = nullptr;
        const HRESULT chr = compile_fn(src, std::strlen(src), nullptr, nullptr, nullptr, "main", target,
                                       0u, 0u, &out_blob, &err);
        safe_release(err);
        return SUCCEEDED(chr) && out_blob != nullptr;
    };

    ID3DBlob *ge_vs_blob = nullptr;
    ID3DBlob *ge_ps_blob = nullptr;
    ID3DBlob *pres_vs_blob = nullptr;
    ID3DBlob *pres_ps_blob = nullptr;
    if (!compile_shader(kGeVsSrc, "vs_4_0", ge_vs_blob) ||
        !compile_shader(kGePsSrc, "ps_4_0", ge_ps_blob) ||
        !compile_shader(kPresentVsSrc, "vs_4_0", pres_vs_blob) ||
        !compile_shader(kPresentPsSrc, "ps_4_0", pres_ps_blob)) {
        safe_release(ge_vs_blob);
        safe_release(ge_ps_blob);
        safe_release(pres_vs_blob);
        safe_release(pres_ps_blob);
        impl_->release_all();
        return false;
    }

    static constexpr D3D11_INPUT_ELEMENT_DESC kLayoutDesc[] = {
        {"POSITION", 0u, DXGI_FORMAT_R32G32B32A32_FLOAT, 0u, 0u, D3D11_INPUT_PER_VERTEX_DATA, 0u},
        {"TEXCOORD", 0u, DXGI_FORMAT_R32G32_FLOAT, 0u, 16u, D3D11_INPUT_PER_VERTEX_DATA, 0u},
        {"COLOR", 0u, DXGI_FORMAT_R32G32B32A32_FLOAT, 0u, 24u, D3D11_INPUT_PER_VERTEX_DATA, 0u},
        {"COLOR", 1u, DXGI_FORMAT_R32G32B32_FLOAT, 0u, 40u, D3D11_INPUT_PER_VERTEX_DATA, 0u},
    };
    const bool ok_shaders =
        SUCCEEDED(impl_->device->CreateVertexShader(ge_vs_blob->GetBufferPointer(), ge_vs_blob->GetBufferSize(),
                                                    nullptr, &impl_->ge_vs)) &&
        SUCCEEDED(impl_->device->CreateInputLayout(kLayoutDesc, 4u, ge_vs_blob->GetBufferPointer(),
                                                   ge_vs_blob->GetBufferSize(), &impl_->ge_layout)) &&
        SUCCEEDED(impl_->device->CreatePixelShader(ge_ps_blob->GetBufferPointer(), ge_ps_blob->GetBufferSize(),
                                                   nullptr, &impl_->ge_ps)) &&
        SUCCEEDED(impl_->device->CreateVertexShader(pres_vs_blob->GetBufferPointer(), pres_vs_blob->GetBufferSize(),
                                                    nullptr, &impl_->pres_vs)) &&
        SUCCEEDED(impl_->device->CreatePixelShader(pres_ps_blob->GetBufferPointer(), pres_ps_blob->GetBufferSize(),
                                                   nullptr, &impl_->pres_ps));
    safe_release(ge_vs_blob);
    safe_release(ge_ps_blob);
    safe_release(pres_vs_blob);
    safe_release(pres_ps_blob);
    if (!ok_shaders) {
        impl_->release_all();
        return false;
    }

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = kMaxBatchVerts * sizeof(GpuVertex);
    vbd.Usage = D3D11_USAGE_DYNAMIC;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(impl_->device->CreateBuffer(&vbd, nullptr, &impl_->ge_vb))) {
        impl_->release_all();
        return false;
    }

    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(GePsParams);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(impl_->device->CreateBuffer(&cbd, nullptr, &impl_->ge_cb))) {
        impl_->release_all();
        return false;
    }
    cbd.ByteWidth = sizeof(PresentParams);
    if (FAILED(impl_->device->CreateBuffer(&cbd, nullptr, &impl_->pres_cb))) {
        impl_->release_all();
        return false;
    }

    for (std::uint32_t i = 0u; i < 8u; ++i) {
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = ((i & 1u) != 0u) ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU = ((i & 2u) != 0u) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        sd.AddressV = ((i & 4u) != 0u) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(impl_->device->CreateSamplerState(&sd, &impl_->samplers[i]))) {
            impl_->release_all();
            return false;
        }
    }

    D3D11_BLEND_DESC pbd{};
    pbd.RenderTarget[0].BlendEnable = FALSE;
    pbd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(impl_->device->CreateBlendState(&pbd, &impl_->pres_opaque_blend))) {
        impl_->release_all();
        return false;
    }
    pbd.RenderTarget[0].BlendEnable = TRUE;
    pbd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    pbd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    pbd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    pbd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    pbd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    pbd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    if (FAILED(impl_->device->CreateBlendState(&pbd, &impl_->pres_overlay_blend))) {
        impl_->release_all();
        return false;
    }

    D3D11_RASTERIZER_DESC prd{};
    prd.FillMode = D3D11_FILL_SOLID;
    prd.CullMode = D3D11_CULL_NONE;
    prd.DepthClipEnable = FALSE;
    prd.ScissorEnable = FALSE;
    if (FAILED(impl_->device->CreateRasterizerState(&prd, &impl_->pres_raster))) {
        impl_->release_all();
        return false;
    }

    D3D11_DEPTH_STENCIL_DESC pds{};
    pds.DepthEnable = FALSE;
    pds.StencilEnable = FALSE;
    if (FAILED(impl_->device->CreateDepthStencilState(&pds, &impl_->pres_ds))) {
        impl_->release_all();
        return false;
    }

    impl_->batch_verts.reserve(4096u);
    impl_->is_ready = true;
    return true;
}

void D3D11GeBackend::shutdown() noexcept {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->release_all();
}

bool D3D11GeBackend::ready() const noexcept { return impl_ && impl_->is_ready; }
bool D3D11GeBackend::has_swapchain() const noexcept { return impl_ && impl_->is_ready && impl_->swapchain != nullptr; }
std::uint32_t D3D11GeBackend::internal_scale() const noexcept { return impl_ ? impl_->scale : 1u; }

void D3D11GeBackend::set_internal_scale(std::uint32_t scale) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    const std::uint32_t next = sanitize_scale(scale);
    if (next == impl_->scale) return;
    impl_->flush_locked();
    impl_->scale = next;
    impl_->release_fbos_and_depths();
    impl_->last_valid = false;
}

void D3D11GeBackend::submit_primitive(const psprecomp::GuestMemory &mem, GeContext &ge, std::uint32_t prim_type,
                                      const std::vector<ScreenVertex> &verts, bool through) {
    if (!impl_ || !impl_->is_ready || verts.empty()) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);

    const std::uint32_t fb_canon = ge.fb_address & 0x0FFFFFFFu;
    float uv_su = 1.0f, uv_sv = 1.0f;
    bool force_clamp = false;
    bool is_self_fb = false;
    ID3D11ShaderResourceView *srv =
        impl_->resolve_gpu_texture(mem, ge, fb_canon, through, uv_su, uv_sv, force_clamp, is_self_fb);

    const bool is_lines = (prim_type == 1u || prim_type == 2u);
    const bool is_sprite = (prim_type == 6u || prim_type == 0u);
    BatchKey key = impl_->build_batch_key(ge, is_lines, is_sprite, through, srv, force_clamp);

    // Special handling for CLEARMODE sprites with clear_alpha: propagate v1's alpha into stencil_ref.
    if (ge.clear_mode && ge.clear_alpha && prim_type == 6u && verts.size() >= 2u) {
        key.stencil_ref = (verts[1].color >> 24u) & 0xFFu;
    }

    // If self-sampling on AA lines with texture == FB, screen-space UVs match the current FB safely.
    const bool aa_fb_lines = is_lines && ge.antialias_enabled && !ge.clear_mode && is_self_fb;
    impl_->begin_batch(key);
    auto &out = impl_->batch_verts;
    const bool flat = !ge.shade_gouraud;

    auto emit_tri = [&](const ScreenVertex &a, const ScreenVertex &b, const ScreenVertex &c) {
        if (out.size() + 3u > kMaxBatchVerts) {
            impl_->flush_locked();
            impl_->begin_batch(key);
        }
        out.push_back(Impl::make_gpu_vertex(a, through, uv_su, uv_sv, c.color, c.spec, flat, 0.0f, false));
        out.push_back(Impl::make_gpu_vertex(b, through, uv_su, uv_sv, c.color, c.spec, flat, 0.0f, false));
        out.push_back(Impl::make_gpu_vertex(c, through, uv_su, uv_sv, c.color, c.spec, flat, 0.0f, false));
        ++ge.stats.triangles;
    };

    switch (prim_type) {
    case 0u: // POINTS -> 1x1 PSP-pixel quad so points remain visible at hi-res
        for (const ScreenVertex &v : verts) {
            ScreenVertex v1 = v;
            v1.x += 1.0f;
            v1.y += 1.0f;
            ScreenVertex tr = v;
            tr.x = v1.x;
            ScreenVertex bl = v;
            bl.y = v1.y;
            emit_tri(v, tr, bl);
            emit_tri(tr, v1, bl);
            ++ge.stats.points;
        }
        break;
    case 1u: // LINES
    case 2u: { // LINE_STRIP
        const std::size_t step = (prim_type == 1u) ? 2u : 1u;
        for (std::size_t i = 0u; i + 1u < verts.size(); i += step) {
            if (out.size() + 2u > kMaxBatchVerts) {
                impl_->flush_locked();
                impl_->begin_batch(key);
            }
            ScreenVertex a = verts[i];
            ScreenVertex b = verts[i + 1u];
            if (aa_fb_lines) {
                a.u = a.x / static_cast<float>(kBaseFboW);
                a.v = a.y / static_cast<float>(kBaseFboH);
                b.u = b.x / static_cast<float>(kBaseFboW);
                b.v = b.y / static_cast<float>(kBaseFboH);
                out.push_back(Impl::make_gpu_vertex(a, through, 1.0f, 1.0f, b.color, b.spec, flat, 0.0f, false));
                out.push_back(Impl::make_gpu_vertex(b, through, 1.0f, 1.0f, b.color, b.spec, flat, 0.0f, false));
            } else {
                out.push_back(Impl::make_gpu_vertex(a, through, uv_su, uv_sv, b.color, b.spec, flat, 0.0f, false));
                out.push_back(Impl::make_gpu_vertex(b, through, uv_su, uv_sv, b.color, b.spec, flat, 0.0f, false));
            }
            ++ge.stats.lines;
        }
        break;
    }
    case 3u: // TRIANGLES
        for (std::size_t i = 0u; i + 2u < verts.size(); i += 3u) {
            emit_tri(verts[i], verts[i + 1u], verts[i + 2u]);
        }
        break;
    case 4u: // TRIANGLE_STRIP
        for (std::size_t i = 0u; i + 2u < verts.size(); ++i) {
            if ((i & 1u) == 0u) emit_tri(verts[i], verts[i + 1u], verts[i + 2u]);
            else emit_tri(verts[i + 1u], verts[i], verts[i + 2u]);
        }
        break;
    case 5u: // TRIANGLE_FAN
        for (std::size_t i = 1u; i + 1u < verts.size(); ++i) {
            emit_tri(verts[0], verts[i], verts[i + 1u]);
        }
        break;
    case 6u: // SPRITES
        for (std::size_t i = 0u; i + 1u < verts.size(); i += 2u) {
            const ScreenVertex &v0 = verts[i];
            const ScreenVertex &v1 = verts[i + 1u];
            if (ge.clear_mode && ge.clear_alpha) {
                const std::uint32_t sref = (v1.color >> 24u) & 0xFFu;
                if (sref != key.stencil_ref) {
                    key.stencil_ref = sref;
                    impl_->begin_batch(key);
                }
            }
            if (out.size() + 6u > kMaxBatchVerts) {
                impl_->flush_locked();
                impl_->begin_batch(key);
            }
            ScreenVertex tl = v0;
            ScreenVertex tr = v0;
            tr.x = v1.x;
            tr.u = v1.u;
            ScreenVertex bl = v0;
            bl.y = v1.y;
            bl.v = v1.v;
            ScreenVertex br = v1;
            // PSP GU_SPRITES always uses v1's flat color, specular, and Z.
            const GpuVertex gtl = Impl::make_gpu_vertex(tl, true, uv_su, uv_sv, v1.color, v1.spec, true, v1.z, true);
            const GpuVertex gtr = Impl::make_gpu_vertex(tr, true, uv_su, uv_sv, v1.color, v1.spec, true, v1.z, true);
            const GpuVertex gbl = Impl::make_gpu_vertex(bl, true, uv_su, uv_sv, v1.color, v1.spec, true, v1.z, true);
            const GpuVertex gbr = Impl::make_gpu_vertex(br, true, uv_su, uv_sv, v1.color, v1.spec, true, v1.z, true);
            out.push_back(gtl);
            out.push_back(gtr);
            out.push_back(gbl);
            out.push_back(gtr);
            out.push_back(gbr);
            out.push_back(gbl);
            ++ge.stats.sprites;
        }
        break;
    default:
        break;
    }
}

void D3D11GeBackend::submit_patch_grid(const psprecomp::GuestMemory &mem, GeContext &ge, std::uint32_t patch_prim,
                                       std::uint32_t u_div, std::uint32_t v_div, bool reverse_facing,
                                       const std::vector<ScreenVertex> &grid, bool through) {
    if (!impl_ || !impl_->is_ready || grid.empty()) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);

    const std::uint32_t fb_canon = ge.fb_address & 0x0FFFFFFFu;
    float uv_su = 1.0f, uv_sv = 1.0f;
    bool force_clamp = false;
    bool is_self_fb = false;
    ID3D11ShaderResourceView *srv =
        impl_->resolve_gpu_texture(mem, ge, fb_canon, through, uv_su, uv_sv, force_clamp, is_self_fb);
    const bool is_lines = (patch_prim == 1u);
    const bool is_points = (patch_prim == 2u);
    const BatchKey key = impl_->build_batch_key(ge, is_lines, is_points, through, srv, force_clamp);
    impl_->begin_batch(key);
    auto &out = impl_->batch_verts;
    const bool flat = !ge.shade_gouraud;

    auto emit_tri = [&](const ScreenVertex &a, const ScreenVertex &b, const ScreenVertex &c) {
        if (out.size() + 3u > kMaxBatchVerts) {
            impl_->flush_locked();
            impl_->begin_batch(key);
        }
        out.push_back(Impl::make_gpu_vertex(a, through, uv_su, uv_sv, c.color, c.spec, flat, 0.0f, false));
        out.push_back(Impl::make_gpu_vertex(b, through, uv_su, uv_sv, c.color, c.spec, flat, 0.0f, false));
        out.push_back(Impl::make_gpu_vertex(c, through, uv_su, uv_sv, c.color, c.spec, flat, 0.0f, false));
        ++ge.stats.triangles;
    };

    if (is_points) {
        for (const ScreenVertex &v : grid) {
            ScreenVertex v1 = v;
            v1.x += 1.0f;
            v1.y += 1.0f;
            ScreenVertex tr = v;
            tr.x = v1.x;
            ScreenVertex bl = v;
            bl.y = v1.y;
            emit_tri(v, tr, bl);
            emit_tri(tr, v1, bl);
            ++ge.stats.points;
        }
    } else if (is_lines) {
        auto emit_line = [&](const ScreenVertex &a, const ScreenVertex &b) {
            if (out.size() + 2u > kMaxBatchVerts) {
                impl_->flush_locked();
                impl_->begin_batch(key);
            }
            out.push_back(Impl::make_gpu_vertex(a, through, uv_su, uv_sv, b.color, b.spec, flat, 0.0f, false));
            out.push_back(Impl::make_gpu_vertex(b, through, uv_su, uv_sv, b.color, b.spec, flat, 0.0f, false));
            ++ge.stats.lines;
        };
        for (std::uint32_t iv = 0u; iv <= v_div; ++iv) {
            for (std::uint32_t iu = 0u; iu < u_div; ++iu) {
                const std::size_t idx = static_cast<std::size_t>(iv) * (u_div + 1u) + iu;
                emit_line(grid[idx], grid[idx + 1u]);
            }
        }
        for (std::uint32_t iv = 0u; iv < v_div; ++iv) {
            for (std::uint32_t iu = 0u; iu <= u_div; ++iu) {
                const std::size_t idx = static_cast<std::size_t>(iv) * (u_div + 1u) + iu;
                emit_line(grid[idx], grid[idx + u_div + 1u]);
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
                    emit_tri(v00, v10, v01);
                    emit_tri(v10, v11, v01);
                } else {
                    emit_tri(v00, v01, v10);
                    emit_tri(v10, v01, v11);
                }
            }
        }
    }
}

void D3D11GeBackend::on_block_transfer(std::uint32_t src_base, std::uint32_t, std::uint32_t src_x,
                                       std::uint32_t src_y, std::uint32_t dst_base, std::uint32_t,
                                       std::uint32_t dst_x, std::uint32_t dst_y, std::uint32_t width,
                                       std::uint32_t height, std::uint32_t) {
    if (!impl_ || !impl_->is_ready) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->flush_locked();
    const std::uint32_t src_canon = src_base & 0x0FFFFFFFu;
    const std::uint32_t dst_canon = dst_base & 0x0FFFFFFFu;
    auto sit = impl_->fbos.find(src_canon);
    if (sit != impl_->fbos.end() && sit->second.ge_active && sit->second.tex != nullptr) {
        if (FboEntry *dst_fbo = impl_->get_or_create_fbo(dst_canon)) {
            const std::uint32_t s = impl_->scale;
            const std::uint32_t sx0 = std::min(src_x * s, sit->second.width);
            const std::uint32_t sy0 = std::min(src_y * s, sit->second.height);
            const std::uint32_t sx1 = std::min((src_x + width) * s, sit->second.width);
            const std::uint32_t sy1 = std::min((src_y + height) * s, sit->second.height);
            const std::uint32_t dx0 = std::min(dst_x * s, dst_fbo->width);
            const std::uint32_t dy0 = std::min(dst_y * s, dst_fbo->height);
            if (sx1 > sx0 && sy1 > sy0 && dx0 < dst_fbo->width && dy0 < dst_fbo->height) {
                D3D11_BOX box{};
                box.left = sx0;
                box.top = sy0;
                box.front = 0u;
                box.right = std::min(sx1, sx0 + (dst_fbo->width - dx0));
                box.bottom = std::min(sy1, sy0 + (dst_fbo->height - dy0));
                box.back = 1u;
                impl_->ctx->CopySubresourceRegion(dst_fbo->tex, 0u, dx0, dy0, 0u, sit->second.tex, 0u, &box);
                dst_fbo->ge_active = true;
            }
        }
        return;
    }
    auto dit = impl_->fbos.find(dst_canon);
    if (dit != impl_->fbos.end()) {
        dit->second.ge_active = false;
    }
}

void D3D11GeBackend::notify_cpu_vram_write(std::uint32_t addr) noexcept {
    if (!impl_ || !impl_->is_ready) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    const std::uint32_t canon = addr & 0x0FFFFFFFu;
    auto it = impl_->fbos.find(canon);
    if (it != impl_->fbos.end()) {
        it->second.ge_active = false;
    }
}

void D3D11GeBackend::flush(psprecomp::GuestMemory *mem) {
    if (!impl_ || !impl_->is_ready) return;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->flush_locked();
    if (mem != nullptr) {
        impl_->sync_offscreen_rtts_to_vram(*mem);
    }
}

bool D3D11GeBackend::has_ge_framebuffer(std::uint32_t fb_addr) const noexcept {
    if (!impl_ || !impl_->is_ready) return false;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    const auto it = impl_->fbos.find(fb_addr & 0x0FFFFFFFu);
    return it != impl_->fbos.end() && it->second.ge_active && it->second.srv != nullptr;
}

bool D3D11GeBackend::present_to_swapchain(const psprecomp::GuestMemory &mem, std::uint32_t fb_addr,
                                          std::uint32_t fb_stride, std::uint32_t fb_format,
                                          std::uint32_t base_w, std::uint32_t base_h,
                                          int client_w, int client_h, int dst_x, int dst_y,
                                          int dst_w, int dst_h, platform::ScaleFilter filter,
                                          const std::uint32_t *overlay_rgba,
                                          std::uint32_t ov_w, std::uint32_t ov_h) {
    if (!impl_ || !impl_->is_ready || !impl_->swapchain) return false;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->flush_locked();

    const std::uint32_t fb_canon = fb_addr & 0x0FFFFFFFu;
    ID3D11ShaderResourceView *game_srv = nullptr;
    float src_w = static_cast<float>(base_w);
    float src_h = static_cast<float>(base_h);
    float uv_max_x = 1.0f;
    float uv_max_y = 1.0f;
    bool used_ge = false;

    auto it = impl_->fbos.find(fb_canon);
    if (it != impl_->fbos.end() && it->second.ge_active && it->second.srv != nullptr) {
        game_srv = it->second.srv;
        src_w = static_cast<float>(base_w * impl_->scale);
        src_h = static_cast<float>(base_h * impl_->scale);
        uv_max_x = static_cast<float>(base_w) / static_cast<float>(kBaseFboW);
        uv_max_y = static_cast<float>(base_h) / static_cast<float>(kBaseFboH);
        used_ge = true;
    } else {
        const FramebufferDesc desc{fb_addr, fb_stride, fb_format, base_w, base_h};
        decode_framebuffer_rgba_into(mem, desc, impl_->cpu_fb_scratch);
        if (impl_->upload_dynamic_rgba(impl_->cpu_fb_tex, impl_->cpu_fb_srv, impl_->cpu_fb_w, impl_->cpu_fb_h,
                                       impl_->cpu_fb_scratch.data(), base_w, base_h)) {
            game_srv = impl_->cpu_fb_srv;
        }
    }

    bool has_ov = false;
    if (overlay_rgba != nullptr && ov_w > 0u && ov_h > 0u) {
        has_ov = impl_->upload_dynamic_rgba(impl_->overlay_tex, impl_->overlay_srv, impl_->overlay_w, impl_->overlay_h,
                                            overlay_rgba, ov_w, ov_h);
    }

    impl_->last_valid = (game_srv != nullptr);
    impl_->last_was_ge = used_ge;
    impl_->last_fb_canon = fb_canon;
    impl_->last_base_w = base_w;
    impl_->last_base_h = base_h;
    impl_->last_has_overlay = has_ov;
    impl_->last_ov_w = has_ov ? ov_w : 0u;
    impl_->last_ov_h = has_ov ? ov_h : 0u;

    return impl_->draw_present_pass_locked(game_srv, src_w, src_h, uv_max_x, uv_max_y,
                                           client_w, client_h, dst_x, dst_y, dst_w, dst_h,
                                           filter, has_ov, impl_->last_ov_w, impl_->last_ov_h);
}

bool D3D11GeBackend::re_present_last(int client_w, int client_h, int dst_x, int dst_y, int dst_w, int dst_h,
                                     platform::ScaleFilter filter) {
    if (!impl_ || !impl_->is_ready || !impl_->swapchain || !impl_->last_valid) return false;
    std::lock_guard<std::mutex> lock(impl_->mtx);
    ID3D11ShaderResourceView *game_srv = nullptr;
    float src_w = static_cast<float>(impl_->last_base_w);
    float src_h = static_cast<float>(impl_->last_base_h);
    float uv_max_x = 1.0f;
    float uv_max_y = 1.0f;
    if (impl_->last_was_ge) {
        auto it = impl_->fbos.find(impl_->last_fb_canon);
        if (it == impl_->fbos.end() || !it->second.srv) return false;
        game_srv = it->second.srv;
        src_w = static_cast<float>(impl_->last_base_w * impl_->scale);
        src_h = static_cast<float>(impl_->last_base_h * impl_->scale);
        uv_max_x = static_cast<float>(impl_->last_base_w) / static_cast<float>(kBaseFboW);
        uv_max_y = static_cast<float>(impl_->last_base_h) / static_cast<float>(kBaseFboH);
    } else {
        game_srv = impl_->cpu_fb_srv;
    }
    return impl_->draw_present_pass_locked(game_srv, src_w, src_h, uv_max_x, uv_max_y,
                                           client_w, client_h, dst_x, dst_y, dst_w, dst_h,
                                           filter, impl_->last_has_overlay, impl_->last_ov_w, impl_->last_ov_h);
}

bool D3D11GeBackend::readback_framebuffer_rgba(const psprecomp::GuestMemory &mem, std::uint32_t fb_addr,
                                               std::uint32_t fb_stride, std::uint32_t fb_format,
                                               std::uint32_t base_w, std::uint32_t base_h,
                                               std::vector<std::uint32_t> &out_rgba,
                                               std::uint32_t &out_w, std::uint32_t &out_h) {
    if (!impl_ || !impl_->is_ready) {
        const FramebufferDesc desc{fb_addr, fb_stride, fb_format, base_w, base_h};
        decode_framebuffer_rgba_into(mem, desc, out_rgba);
        out_w = base_w;
        out_h = base_h;
        return !out_rgba.empty();
    }
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->flush_locked();
    const std::uint32_t fb_canon = fb_addr & 0x0FFFFFFFu;
    auto it = impl_->fbos.find(fb_canon);
    if (it == impl_->fbos.end() || !it->second.ge_active || !it->second.tex) {
        const FramebufferDesc desc{fb_addr, fb_stride, fb_format, base_w, base_h};
        decode_framebuffer_rgba_into(mem, desc, out_rgba);
        out_w = base_w;
        out_h = base_h;
        return !out_rgba.empty();
    }

    const std::uint32_t rw = std::min(base_w * impl_->scale, it->second.width);
    const std::uint32_t rh = std::min(base_h * impl_->scale, it->second.height);
    if (!impl_->staging_tex || impl_->staging_w != rw || impl_->staging_h != rh) {
        safe_release(impl_->staging_tex);
        D3D11_TEXTURE2D_DESC td{};
        td.Width = rw;
        td.Height = rh;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(impl_->device->CreateTexture2D(&td, nullptr, &impl_->staging_tex)) || !impl_->staging_tex) {
            return false;
        }
        impl_->staging_w = rw;
        impl_->staging_h = rh;
    }

    D3D11_BOX box{};
    box.left = 0u;
    box.top = 0u;
    box.front = 0u;
    box.right = rw;
    box.bottom = rh;
    box.back = 1u;
    impl_->ctx->CopySubresourceRegion(impl_->staging_tex, 0u, 0u, 0u, 0u, it->second.tex, 0u, &box);

    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(impl_->ctx->Map(impl_->staging_tex, 0u, D3D11_MAP_READ, 0u, &m))) return false;
    out_w = rw;
    out_h = rh;
    out_rgba.resize(static_cast<std::size_t>(rw) * rh);
    const auto *src = static_cast<const std::uint8_t *>(m.pData);
    for (std::uint32_t y = 0u; y < rh; ++y) {
        const auto *srow = reinterpret_cast<const std::uint32_t *>(src + static_cast<std::size_t>(y) * m.RowPitch);
        std::uint32_t *drow = out_rgba.data() + static_cast<std::size_t>(y) * rw;
        for (std::uint32_t x = 0u; x < rw; ++x) {
            drow[x] = srow[x] | 0xFF000000u;
        }
    }
    impl_->ctx->Unmap(impl_->staging_tex, 0u);
    return true;
}

} // namespace ff4_runner::gpu

#else

namespace ff4_runner::gpu {
struct D3D11GeBackend::Impl {};
D3D11GeBackend::D3D11GeBackend() : impl_(nullptr) {}
D3D11GeBackend::~D3D11GeBackend() = default;
bool D3D11GeBackend::init(void *, int, int, std::uint32_t) { return false; }
void D3D11GeBackend::shutdown() noexcept {}
bool D3D11GeBackend::ready() const noexcept { return false; }
bool D3D11GeBackend::has_swapchain() const noexcept { return false; }
std::uint32_t D3D11GeBackend::internal_scale() const noexcept { return 1u; }
void D3D11GeBackend::set_internal_scale(std::uint32_t) {}
void D3D11GeBackend::submit_primitive(const psprecomp::GuestMemory &, GeContext &, std::uint32_t,
                                      const std::vector<ScreenVertex> &, bool) {}
void D3D11GeBackend::submit_patch_grid(const psprecomp::GuestMemory &, GeContext &, std::uint32_t,
                                       std::uint32_t, std::uint32_t, bool,
                                       const std::vector<ScreenVertex> &, bool) {}
void D3D11GeBackend::on_block_transfer(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                       std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                       std::uint32_t, std::uint32_t, std::uint32_t) {}
void D3D11GeBackend::notify_cpu_vram_write(std::uint32_t) noexcept {}
void D3D11GeBackend::flush() {}
bool D3D11GeBackend::has_ge_framebuffer(std::uint32_t) const noexcept { return false; }
bool D3D11GeBackend::present_to_swapchain(const psprecomp::GuestMemory &, std::uint32_t, std::uint32_t,
                                          std::uint32_t, std::uint32_t, std::uint32_t, int, int, int, int,
                                          int, int, platform::ScaleFilter, const std::uint32_t *,
                                          std::uint32_t, std::uint32_t) { return false; }
bool D3D11GeBackend::re_present_last(int, int, int, int, int, int, platform::ScaleFilter) { return false; }
bool D3D11GeBackend::readback_framebuffer_rgba(const psprecomp::GuestMemory &mem, std::uint32_t fb_addr,
                                               std::uint32_t fb_stride, std::uint32_t fb_format,
                                               std::uint32_t base_w, std::uint32_t base_h,
                                               std::vector<std::uint32_t> &out_rgba,
                                               std::uint32_t &out_w, std::uint32_t &out_h) {
    const FramebufferDesc desc{fb_addr, fb_stride, fb_format, base_w, base_h};
    decode_framebuffer_rgba_into(mem, desc, out_rgba);
    out_w = base_w;
    out_h = base_h;
    return !out_rgba.empty();
}
} // namespace ff4_runner::gpu

#endif
