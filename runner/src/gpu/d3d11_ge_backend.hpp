// Zero-dependency D3D11 hardware GE rasterizer back-end with PPSSPP-style
// internal resolution scaling (1x..8x), hi-res RTT FBOs, CPU/PSMF VRAM
// coherency, Sharp AA presentation, overlay compositing, and hi-res readback.
#pragma once

#include "gpu/software_rasterizer.hpp"
#include "platform/host_options.hpp"
#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <vector>

namespace ff4_runner::gpu {

class D3D11GeBackend {
public:
    D3D11GeBackend();
    ~D3D11GeBackend();
    D3D11GeBackend(const D3D11GeBackend &) = delete;
    D3D11GeBackend &operator=(const D3D11GeBackend &) = delete;

    // Initializes D3D11 device (and optional swapchain when hwnd != nullptr).
    // Dynamically loads d3d11.dll + d3dcompiler_47.dll; returns false cleanly if unavailable.
    bool init(void *hwnd, int init_w, int init_h, std::uint32_t internal_scale);
    void shutdown() noexcept;

    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] bool has_swapchain() const noexcept;
    [[nodiscard]] std::uint32_t internal_scale() const noexcept;
    void set_internal_scale(std::uint32_t scale);

    // GE front-end submission hooks (called from software_rasterizer.cpp when active).
    void submit_primitive(const psprecomp::GuestMemory &mem, GeContext &ge, std::uint32_t prim_type,
                          const std::vector<ScreenVertex> &verts, bool through);
    void submit_patch_grid(const psprecomp::GuestMemory &mem, GeContext &ge, std::uint32_t patch_prim,
                           std::uint32_t u_div, std::uint32_t v_div, bool reverse_facing,
                           const std::vector<ScreenVertex> &grid, bool through);
    void on_block_transfer(std::uint32_t src_base, std::uint32_t src_stride, std::uint32_t src_x,
                           std::uint32_t src_y, std::uint32_t dst_base, std::uint32_t dst_stride,
                           std::uint32_t dst_x, std::uint32_t dst_y, std::uint32_t width,
                           std::uint32_t height, std::uint32_t bpp);
    void notify_cpu_vram_write(std::uint32_t addr) noexcept;
    void flush(psprecomp::GuestMemory *mem = nullptr);

    [[nodiscard]] bool has_ge_framebuffer(std::uint32_t fb_addr) const noexcept;

    // Presents active hi-res FBO (or CPU/PSMF VRAM fallback) to the swapchain,
    // optionally compositing a translucent overlay RGBA layer on top.
    bool present_to_swapchain(const psprecomp::GuestMemory &mem, std::uint32_t fb_addr,
                              std::uint32_t fb_stride, std::uint32_t fb_format,
                              std::uint32_t base_w, std::uint32_t base_h,
                              int client_w, int client_h, int dst_x, int dst_y, int dst_w, int dst_h,
                              platform::ScaleFilter filter,
                              const std::uint32_t *overlay_rgba = nullptr,
                              std::uint32_t ov_w = 0u, std::uint32_t ov_h = 0u);

    // Re-presents the most recently presented frame/overlay (e.g. on WM_PAINT / resize / pause).
    bool re_present_last(int client_w, int client_h, int dst_x, int dst_y, int dst_w, int dst_h,
                         platform::ScaleFilter filter);

    // On-demand hi-res readback (for F12 screenshots and headless hi-res --dump-frame).
    bool readback_framebuffer_rgba(const psprecomp::GuestMemory &mem, std::uint32_t fb_addr,
                                   std::uint32_t fb_stride, std::uint32_t fb_format,
                                   std::uint32_t base_w, std::uint32_t base_h,
                                   std::vector<std::uint32_t> &out_rgba,
                                   std::uint32_t &out_w, std::uint32_t &out_h);

private:
    struct Impl;
    Impl *impl_{nullptr};
};

} // namespace ff4_runner::gpu
