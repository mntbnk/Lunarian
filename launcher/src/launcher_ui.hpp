// Pure-Win32 FF4 midnight-blue crystal launcher UI (mouse, keyboard, and XInput).
// Zero external GUI dependencies; renders onto a 32-bit DIBSection with native Segoe UI text.
#pragma once

#include "iso_inspect.hpp"
#include "platform/host_options.hpp"
#include "setup_pipeline.hpp"
#include "wic_png.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ff4_launcher {

inline constexpr std::uint32_t kLauncherWidth = 960u;
inline constexpr std::uint32_t kLauncherHeight = 544u;

enum class LauncherScreen : std::uint8_t {
    Home = 0,
    Settings = 1,
    Setup = 2,
};

enum class SettingsTab : std::uint8_t {
    Display = 0,
    Audio = 1,
    Enhancements = 2,
    Count = 3,
};

struct LauncherModel {
    LauncherPaths paths{};
    ff4_runner::platform::HostOptions opts{};
    IsoInspectResult iso_info{};
    RgbaImage backdrop_pic1{}; // 960x544 upscaled user PIC1.PNG when loaded

    LauncherScreen screen{LauncherScreen::Home};
    SettingsTab settings_tab{SettingsTab::Display};
    int home_cursor{0};     // 0=Play, 1=Settings, 2=Select ISO, 3=Open Saves, 4=Exit
    int settings_cursor{0}; // 0..row_count (last row = Back, penultimate = Reset on Enhancements)

    SetupProgress setup_progress{};
    std::string status_banner;
    bool status_is_error{false};
};

// Pure state helpers (unit-tested independently of Win32 windowing).
[[nodiscard]] int settings_row_count(SettingsTab tab) noexcept;
void load_iso_into_model(LauncherModel &model, const std::filesystem::path &iso_path,
                         bool persist_ini);
void adjust_setting_row(LauncherModel &model, int row, int dir, bool is_confirm);

// Renders the complete 960x544 launcher frame into `out_rgba` (0xAABBGGRR, top-down).
// Works both for live Win32 presentation and headless `--dump-preview` PNG capture.
[[nodiscard]] bool render_launcher_frame_rgba(const LauncherModel &model,
                                              std::vector<std::uint32_t> &out_rgba);

// Runs the interactive Win32 launcher window until exit. Returns process exit code.
int run_launcher_window(LauncherModel &model);

} // namespace ff4_launcher
