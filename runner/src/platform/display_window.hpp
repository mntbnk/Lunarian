// Optional native Win32 presentation window, live Options menu bar, and
// keyboard/XInput polling for FF4-Recomp.
// Adapted from VCS's MIT-licensed display window
// (external/framework-1/profiles/vcs/host/display_window.hpp, MIT License).
#pragma once

#include "platform/host_options.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ff4_runner::platform {

struct LiveInput {
    std::uint32_t buttons{};
    std::uint8_t lx{0x80u};
    std::uint8_t ly{0x80u};
};

class DisplayWindow {
public:
    DisplayWindow() = default;
    ~DisplayWindow();
    DisplayWindow(const DisplayWindow &) = delete;
    DisplayWindow &operator=(const DisplayWindow &) = delete;

    using ExternalRepaintCallback =
        std::function<bool(int client_w, int client_h, int dst_x, int dst_y, int dst_w, int dst_h, ScaleFilter filter)>;

    bool start(const HostOptions &initial_options, const std::string &title = "Lunarian",
               bool external_d3d11_presenter = false);
    bool start(std::uint32_t scale = 2u, const std::string &title = "Lunarian");
    void present_rgba(const std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height);
    void set_title(const std::string &title);

    [[nodiscard]] void *native_hwnd() const noexcept;
    bool get_viewport_rect(std::uint32_t src_w, std::uint32_t src_h, int &client_w, int &client_h,
                           int &dst_x, int &dst_y, int &dst_w, int &dst_h) const noexcept;
    void set_external_repaint_callback(ExternalRepaintCallback cb);

    [[nodiscard]] HostOptions options() const;
    [[nodiscard]] std::uint64_t options_version() const noexcept;
    void apply_options(const HostOptions &opts, bool persist_dirty, bool apply_fullscreen_change,
                       bool apply_scale_change);
    void set_overlay_open(bool open) noexcept;
    void set_input_suppressed(bool suppressed) noexcept;
    void set_ge_capture_enabled(bool enabled) noexcept;
    void request_close();

    [[nodiscard]] bool consume_persistent_dirty() noexcept;
    [[nodiscard]] bool consume_screenshot_request() noexcept;
    [[nodiscard]] bool consume_open_saves_request() noexcept;
    [[nodiscard]] bool consume_ge_capture_request() noexcept;
    [[nodiscard]] bool consume_overlay_toggle_request() noexcept;
    [[nodiscard]] bool consume_overlay_cancel_request() noexcept;

    [[nodiscard]] LiveInput poll_input() const noexcept;
    // Polls current held OverlayInput bitmask (from keyboard + XInput).
    [[nodiscard]] std::uint32_t poll_overlay_raw_buttons() const noexcept;
    // Polls XInput R3 (Right Stick Click, 0x0080) for toggling the overlay menu.
    [[nodiscard]] bool poll_r3_pressed() const noexcept;

    [[nodiscard]] bool close_requested() const noexcept;
    [[nodiscard]] bool active() const noexcept;
    void shutdown();

private:
    struct Impl;
    Impl *impl_{nullptr};
};

} // namespace ff4_runner::platform
