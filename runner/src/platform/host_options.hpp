// Live host-side options and INI persistence for FF4-Recomp (--window mode).
// All defaults match 100% authentic PSP behavior; headless runs never load/save INI.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace ff4_runner::platform {

enum class ScaleFilter : std::uint8_t {
    Nearest = 0,
    Linear = 1,
};

enum class EmulationSpeed : std::uint8_t {
    Normal = 0,   // 1x (59.94 Hz real-time pacing)
    Fast2x = 1,   // 2x
    Fast4x = 2,   // 4x
    Uncapped = 3, // No frame pacing wait
};

// Host-side options live-editable from the Win32 menu bar and hotkeys.
// Designed so Phase I can append a Gameplay section cleanly without breaking layout.
struct HostOptions {
    // [Display]
    std::uint32_t scale{2u}; // 1..4
    bool fullscreen{false};
    ScaleFilter filter{ScaleFilter::Nearest};
    bool show_fps{true};

    // [Audio]
    bool muted{false};
    std::int32_t volume{100}; // 0..100

    // [Emulation] (session-only; not persisted so every launch starts unpaused at 1x)
    bool paused{false};
    EmulationSpeed speed{EmulationSpeed::Normal};
    EmulationSpeed last_fast_speed{EmulationSpeed::Fast2x};

    void sanitize() noexcept;
};

[[nodiscard]] std::uint32_t clamp_window_scale(std::uint32_t scale) noexcept;
[[nodiscard]] std::int32_t clamp_volume(std::int32_t volume) noexcept;
[[nodiscard]] const char *scale_filter_name(ScaleFilter filter) noexcept;
[[nodiscard]] const char *emulation_speed_label(EmulationSpeed speed) noexcept;

// Parses INI text into `out`, preserving existing/default values for missing keys.
void parse_host_options_ini(const std::string &text, HostOptions &out);

// Formats persistent [Display] and [Audio] settings as deterministic INI text.
[[nodiscard]] std::string format_host_options_ini(const HostOptions &opts);

// Loads INI from `path` if present (returns false if file does not exist or cannot be opened).
bool load_host_options_file(const std::filesystem::path &path, HostOptions &out);

// Atomically writes persistent host options to `path` (creating parent dirs as needed).
bool save_host_options_file(const std::filesystem::path &path, const HostOptions &opts);

} // namespace ff4_runner::platform
