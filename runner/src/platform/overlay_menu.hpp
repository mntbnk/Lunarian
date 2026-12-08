// Modern PSP / FF4-inspired translucent in-window overlay menu.
// Rendered directly onto the host RGBA presentation buffer (zero external GUI
// libraries, zero guest VRAM/RAM impact, inactive in headless mode).
#pragma once

#include "platform/host_options.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace ff4_runner::platform {

enum class OverlayTab : std::uint8_t {
    Display = 0,
    Audio = 1,
    Boosts = 2,
    System = 3,
    Count = 4,
};

// Bitmask of logical navigation inputs for the overlay menu (edge-triggered or
// key-repeated by the caller).
namespace OverlayInput {
inline constexpr std::uint32_t kNone = 0u;
inline constexpr std::uint32_t kUp = 1u << 0u;
inline constexpr std::uint32_t kDown = 1u << 1u;
inline constexpr std::uint32_t kLeft = 1u << 2u;
inline constexpr std::uint32_t kRight = 1u << 3u;
inline constexpr std::uint32_t kConfirm = 1u << 4u;
inline constexpr std::uint32_t kCancel = 1u << 5u;
inline constexpr std::uint32_t kPrevTab = 1u << 6u;
inline constexpr std::uint32_t kNextTab = 1u << 7u;
} // namespace OverlayInput

struct OverlayStepResult {
    bool close_overlay{false};
    bool options_changed{false};
    bool persistent_changed{false};
    bool fullscreen_changed{false};
    bool scale_changed{false};
    bool internal_scale_changed{false};
    bool request_screenshot{false};
    bool request_open_saves{false};
    bool request_quit{false};
    std::string toast_message;
};

struct OverlayStatus {
    double fps{0.0};
    bool has_fps{false};
    std::string status_notice;
};

class OverlayMenu {
public:
    OverlayMenu() = default;

    void open(OverlayTab initial_tab = OverlayTab::Display) noexcept;
    void close() noexcept;
    [[nodiscard]] bool is_open() const noexcept { return open_; }

    void set_tab(OverlayTab tab) noexcept;
    [[nodiscard]] OverlayTab active_tab() const noexcept { return tab_; }
    [[nodiscard]] std::uint32_t cursor() const noexcept { return cursor_; }
    [[nodiscard]] std::uint32_t item_count(OverlayTab tab) const noexcept;
    [[nodiscard]] std::uint32_t current_item_count() const noexcept { return item_count(tab_); }

    // Processes edge-triggered navigation inputs and updates `opts` in place.
    [[nodiscard]] OverlayStepResult handle_input(std::uint32_t input_mask, HostOptions &opts);

private:
    bool open_{false};
    OverlayTab tab_{OverlayTab::Display};
    std::uint32_t cursor_{0u};
};

// Renders the frosted midnight-blue PSP/FF4 overlay directly onto `rgba`
// (0xAABBGGRR format, width * height pixels). No-op if `rgba` is too small.
void render_overlay_rgba(std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height,
                         const OverlayMenu &menu, const HostOptions &opts,
                         const OverlayStatus &status = {});

// Renders the overlay onto a transparent RGBA buffer (straight alpha) for GPU compositing
// over a hi-res game framebuffer without downscaling the game behind the menu.
void render_overlay_layer_rgba(std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height,
                               const OverlayMenu &menu, const HostOptions &opts,
                               const OverlayStatus &status = {});

} // namespace ff4_runner::platform
