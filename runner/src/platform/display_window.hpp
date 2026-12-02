// Optional native Win32 presentation window, live Options menu bar, and
// keyboard/XInput polling for FF4-Recomp.
// Adapted from VCS's MIT-licensed display window
// (external/framework-1/profiles/vcs/host/display_window.hpp, MIT License).
#pragma once

#include "platform/host_options.hpp"

#include <cstdint>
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

    bool start(const HostOptions &initial_options, const std::string &title = "FF4-Recomp (ULUS10560)");
    bool start(std::uint32_t scale = 2u, const std::string &title = "FF4-Recomp (ULUS10560)");
    void present_rgba(const std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height);
    void set_title(const std::string &title);

    [[nodiscard]] HostOptions options() const;
    [[nodiscard]] std::uint64_t options_version() const noexcept;
    [[nodiscard]] bool consume_persistent_dirty() noexcept;
    [[nodiscard]] bool consume_screenshot_request() noexcept;
    [[nodiscard]] bool consume_ge_capture_request() noexcept;

    [[nodiscard]] LiveInput poll_input() const noexcept;
    [[nodiscard]] bool close_requested() const noexcept;
    [[nodiscard]] bool active() const noexcept;
    void shutdown();

private:
    struct Impl;
    Impl *impl_{nullptr};
};

} // namespace ff4_runner::platform
