// PSP GE software VRAM rasterizer.
// Writes directly into guest VRAM (0x04000000) so CPU/GE TRXKICK transfers
// and render-to-texture effects stay coherent in both headless and windowed runs.
#pragma once

#include "texture_decode.hpp"
#include "psprecomp/guest_memory.hpp"

#include <array>
#include <cstdio>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ff4_runner::gpu {

class D3D11GeBackend;

struct ScreenVertex {
    float x{}, y{}, z{}, inv_w{1.0f};
    float u{}, v{};
    std::uint32_t color{0xFFFFFFFFu}; // 0xAABBGGRR (primary color)
    std::uint32_t spec{0x00000000u};  // 0x00BBGGRR (separate specular color)
};

struct GeStats {
    std::uint64_t lists_processed{};
    std::uint64_t primitives{};
    std::uint64_t sprites{};
    std::uint64_t triangles{};
    std::uint64_t lines{};
    std::uint64_t points{};
    std::uint64_t transfers{};
    std::uint64_t pixels_written{};
    std::uint64_t tex_cache_hits{};
    std::uint64_t tex_cache_misses{};
    std::uint64_t tex_flushes{};
    std::uint64_t clut_loads{};
    std::uint64_t tex_decode_us{};
};

struct GeContext {
    std::array<std::uint32_t, 256> regs{};

    // Matrix state (3x4 stored as 12 floats; projection is 4x4 = 16 floats)
    std::array<float, 96> bones{};
    std::array<float, 12> world{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    std::array<float, 12> view{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    std::array<float, 16> projection{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    std::array<float, 12> tex_matrix{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    std::uint32_t bone_cursor{};
    std::uint32_t world_cursor{};
    std::uint32_t view_cursor{};
    std::uint32_t proj_cursor{};
    std::uint32_t tex_cursor{};

    // Addressing state
    std::uint32_t base_extended{0x08000000u};
    std::uint32_t offset_address{};
    std::uint32_t vertex_address{};
    std::uint32_t index_address{};
    std::uint32_t vertex_type{};

    // Render target
    std::uint32_t fb_address{0x04000000u};
    std::uint32_t fb_stride{512u};
    std::uint32_t fb_format{3u}; // 0:5650 1:5551 2:4444 3:8888
    std::uint32_t zb_address{0x04110000u};
    std::uint32_t zb_stride{512u};

    // Viewport & scissor
    float vp_xscale{240.0f}, vp_yscale{-136.0f}, vp_zscale{32767.5f};
    float vp_xoffset{2048.0f}, vp_yoffset{2048.0f}, vp_zoffset{32767.5f};
    float offset_x{1808.0f}, offset_y{1912.0f};
    std::int32_t scissor_x1{0}, scissor_y1{0}, scissor_x2{479}, scissor_y2{271};

    // Fragment tests, blending, clear mode, masks
    bool clear_mode{false};
    bool clear_color{false};
    bool clear_alpha{false};
    bool clear_depth{false};
    bool cull_enabled{false};
    bool cull_cw{false};
    bool depth_test_enabled{false};
    bool depth_write_enabled{true};
    std::uint32_t depth_func{2u}; // GE_GREATER / GE_LESS etc.
    std::uint16_t min_z{0u};
    std::uint16_t max_z{0xFFFFu};
    bool alpha_test_enabled{false};
    std::uint32_t alpha_func{1u};
    std::uint32_t alpha_ref{0u};
    std::uint32_t alpha_mask{0xFFu};
    bool stencil_test_enabled{false};
    std::uint32_t stencil_func{1u};
    std::uint32_t stencil_ref{0u};
    std::uint32_t stencil_mask{0xFFu};
    std::uint32_t stencil_sfail{0u};
    std::uint32_t stencil_zfail{0u};
    std::uint32_t stencil_zpass{0u};
    bool color_test_enabled{false};
    std::uint32_t color_test_func{1u};
    std::uint32_t color_test_ref{0u};
    std::uint32_t color_test_mask{0x00FFFFFFu};
    bool logic_op_enabled{false};
    std::uint32_t logic_op{3u};
    bool fog_enabled{false};
    float fog_end{0.0f};
    float fog_scale{0.0f};
    std::uint32_t fog_color{0u};
    bool dither_enabled{false};
    std::int8_t dither_matrix[4][4]{};
    std::uint32_t tex_map_mode{0u};
    std::uint32_t tex_proj_mode{0u};
    bool blend_enabled{false};
    std::uint32_t blend_src{2u};
    std::uint32_t blend_dst{3u};
    std::uint32_t blend_op{0u};
    std::uint32_t blend_fixa{0u};
    std::uint32_t blend_fixb{0u};
    std::uint32_t material_ambient{0xFFFFFFFFu};
    std::uint32_t color_write_mask{0u}; // PMSKC | (PMSKA << 24); 1 = masked (protected)
    bool shade_gouraud{true};
    bool antialias_enabled{false};
    bool bbox_visible{true};
    bool trace_commands{false};
    std::FILE *trace_stream{nullptr};

    // Hardware lighting state (0x17, 0x18..0x1B, 0x51, 0x53..0x9A)
    bool lighting_enabled{false};
    bool reverse_normal{false};
    bool light_separate_specular{false};
    std::uint32_t material_update{0u}; // bit0=amb, bit1=diff, bit2=spec
    std::uint32_t material_emissive{0x00000000u};
    std::uint32_t material_diffuse{0x00FFFFFFu};
    std::uint32_t material_specular{0x00000000u};
    float material_specular_coef{1.0f};
    std::uint32_t ambient_color{0x00000000u};
    std::uint32_t ambient_alpha{0x000000FFu};
    std::array<bool, 4> light_enabled{};
    std::array<std::uint32_t, 4> light_type{}; // low2=comp(0:diff,1:diff+spec,2:powdiff), bits8..9=kind(0:dir,1:pt,2:spot)
    std::array<std::array<float, 3>, 4> light_pos{};
    std::array<std::array<float, 3>, 4> light_dir{};
    std::array<std::array<float, 3>, 4> light_att{{{1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}}};
    std::array<float, 4> light_spot_exp{};
    std::array<float, 4> light_spot_cutoff{};
    std::array<std::uint32_t, 4> light_ambient{};
    std::array<std::uint32_t, 4> light_diffuse{};
    std::array<std::uint32_t, 4> light_specular{};

    // Texture & CLUT RAM
    TextureState texture{};
    std::array<std::uint8_t, 2048> clut_ram{};
    std::uint32_t clut_ram_bytes{};
    std::uint64_t clut_ram_hash{0u};
    std::uint64_t validation_epoch{1u};
    std::uint64_t vram_validation_epoch{1u};
    bool vram_written_since_flush{false};
    std::uint32_t dirty_vram_lo{0xFFFFFFFFu};
    std::uint32_t dirty_vram_hi{0u};
    std::uint32_t flushed_vram_lo{0xFFFFFFFFu};
    std::uint32_t flushed_vram_hi{0u};

    struct TexCacheKey {
        std::uint32_t address{};
        std::uint32_t stride{};
        std::uint16_t width{};
        std::uint16_t height{};
        std::uint8_t format{};
        bool swizzled{};
        std::uint64_t clut_hash{};
        std::uint32_t clut_format_word{};
        bool operator==(const TexCacheKey &) const = default;
    };
    struct TexCacheHash {
        std::size_t operator()(const TexCacheKey &k) const noexcept {
            std::size_t h = k.address;
            h = h * 1315423911u ^ k.stride ^ (static_cast<std::size_t>(k.width) << 16u) ^ k.height;
            h = h * 1315423911u ^ k.format ^ (k.swizzled ? 1u : 0u) ^ k.clut_format_word;
            h ^= static_cast<std::size_t>(k.clut_hash * 2654435761u);
            return h;
        }
    };
    struct CachedTexture {
        DecodedTexture decoded;
        std::uint64_t raw_hash{};
        std::uint64_t validated_epoch{};
        std::uint64_t validated_vram_epoch{};
    };
    std::unordered_map<TexCacheKey, CachedTexture, TexCacheHash> texture_cache;

    // Optional hardware D3D11 rasterizer back-end (null in 1x software/unit-test mode).
    D3D11GeBackend *hw_backend{nullptr};

    GeStats stats{};

    GeContext() { regs[0x10] = 0x10080000u; }

    [[nodiscard]] std::uint32_t relative_address(std::uint32_t data) const noexcept {
        return ((base_extended | (data & 0x00FFFFFFu)) + offset_address) & 0x0FFFFFFFu;
    }

    void begin_list_validation() noexcept {
        ++validation_epoch;
        ++vram_validation_epoch;
        vram_written_since_flush = false;
        dirty_vram_lo = 0xFFFFFFFFu;
        dirty_vram_hi = 0u;
        flushed_vram_lo = 0xFFFFFFFFu;
        flushed_vram_hi = 0u;
    }

    void mark_vram_written(std::uint32_t addr, std::uint32_t bytes) noexcept {
        const std::uint32_t lo = addr & 0x0FFFFFFFu;
        const std::uint32_t hi = lo + bytes;
        if (lo < dirty_vram_lo) dirty_vram_lo = lo;
        if (hi > dirty_vram_hi) dirty_vram_hi = hi;
        vram_written_since_flush = true;
    }

    void on_texflush() noexcept {
        if (vram_written_since_flush) {
            ++vram_validation_epoch;
            if (dirty_vram_lo < flushed_vram_lo) flushed_vram_lo = dirty_vram_lo;
            if (dirty_vram_hi > flushed_vram_hi) flushed_vram_hi = dirty_vram_hi;
            dirty_vram_lo = 0xFFFFFFFFu;
            dirty_vram_hi = 0u;
            vram_written_since_flush = false;
        }
    }

    void invalidate_texture_cache() noexcept {
        ++validation_epoch;
        ++vram_validation_epoch;
        vram_written_since_flush = false;
        dirty_vram_lo = 0xFFFFFFFFu;
        dirty_vram_hi = 0u;
        flushed_vram_lo = 0u;
        flushed_vram_hi = 0xFFFFFFFFu;
        if (texture_cache.size() > 512u) texture_cache.clear();
    }
};

// Executes one GE PRIM command (0x04), advancing VADDR or IADDR as hardware does.
void rasterize_primitive(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t prim_data);

// Executes one GE BEZIER command (0x05), tessellating bicubic 4x4 patches via
// PATCHDIVISION (0x36), PATCHPRIMITIVE (0x37), and PATCHFACING (0x38).
void rasterize_bezier(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t bezier_data);

// Executes one GE SPLINE command (0x06), tessellating cubic B-spline surfaces via
// PATCHDIVISION (0x36), PATCHPRIMITIVE (0x37), and PATCHFACING (0x38).
void rasterize_spline(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t spline_data);

// Executes a GE TRXKICK (0xEA) block transfer in guest RAM/VRAM.
void execute_block_transfer(psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t kick_data);

// Evaluates a GE BBOX (0x07) visibility test, advancing VADDR/IADDR and updating ge.bbox_visible.
void evaluate_bounding_box(const psprecomp::GuestMemory &memory, GeContext &ge, std::uint32_t count);

// Resolves and validates the currently bound CPU-decoded texture in `ge.texture_cache`,
// returning its cache key and raw content hash for GPU texture upload caching.
const GeContext::CachedTexture *resolve_cached_texture_for_hw(const psprecomp::GuestMemory &memory,
                                                              GeContext &ge,
                                                              GeContext::TexCacheKey &out_key);

} // namespace ff4_runner::gpu
