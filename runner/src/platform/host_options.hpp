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
    SharpBilinear = 2,
};

inline constexpr std::uint32_t kMinWindowScale = 1u;
inline constexpr std::uint32_t kMaxWindowScale = 6u;
inline constexpr std::uint32_t kWindowScale1440p = 5u;
inline constexpr std::uint32_t kWindowScale4K = 6u;

struct WindowDimensions {
    std::uint32_t width{960u};
    std::uint32_t height{544u};
};

enum class EmulationSpeed : std::uint8_t {
    Normal = 0,   // 1x (59.94 Hz real-time pacing)
    Fast2x = 1,   // 2x
    Fast4x = 2,   // 4x
    Uncapped = 3, // No frame pacing wait
};

enum class RewardMultiplier : std::uint8_t {
    Zero = 0,   // 0x
    Half = 1,   // 0.5x
    Normal = 2, // 1x (authentic PSP default)
    Double = 3, // 2x
    Quad = 4,   // 4x
};

// Host-side options live-editable from the Win32 menu bar, hotkeys, and R3 overlay menu.
struct HostOptions {
    // [Display]
    std::uint32_t scale{2u}; // 1..4 = 1x..4x, 5 = 1440p (2560x1440), 6 = 4K (3840x2160)
    std::uint32_t internal_scale{4u}; // 1, 2, 3, 4 (default), 5 (1440p), 8 (4K)
    bool fullscreen{false};
    ScaleFilter filter{ScaleFilter::SharpBilinear};
    bool show_fps{true};

    // [Audio]
    bool muted{false};
    std::int32_t volume{100}; // 0..100

    // [Boosts] (Pixel Remaster-style QoL; authentic PSP defaults: On / 1x / 1x / Normal)
    bool random_encounters{true};
    RewardMultiplier exp_multiplier{RewardMultiplier::Normal};
    RewardMultiplier gil_multiplier{RewardMultiplier::Normal};
    EmulationSpeed speed{EmulationSpeed::Normal};
    EmulationSpeed last_fast_speed{EmulationSpeed::Fast2x};

    // [Paths] (user-selected ISO path shared with FF4-Recomp-Launcher)
    std::string iso_path;

    // Session-only (never persisted so every launch starts unpaused)
    bool paused{false};

    void sanitize() noexcept;
    void reset_authentic_defaults() noexcept;
    [[nodiscard]] bool has_active_boosts() const noexcept {
        return !random_encounters || exp_multiplier != RewardMultiplier::Normal ||
               gil_multiplier != RewardMultiplier::Normal || speed != EmulationSpeed::Normal;
    }
};

[[nodiscard]] std::uint32_t clamp_window_scale(std::uint32_t scale) noexcept;
[[nodiscard]] WindowDimensions window_scale_dimensions(std::uint32_t scale) noexcept;
[[nodiscard]] const char *window_scale_label(std::uint32_t scale) noexcept;
[[nodiscard]] const char *window_scale_short_label(std::uint32_t scale) noexcept;
[[nodiscard]] const char *window_scale_ini_value(std::uint32_t scale) noexcept;
[[nodiscard]] bool parse_window_scale(const std::string &text, std::uint32_t &out) noexcept;
[[nodiscard]] std::uint32_t clamp_internal_scale(std::uint32_t scale) noexcept;
[[nodiscard]] std::uint32_t step_internal_scale(std::uint32_t current, int dir) noexcept;
[[nodiscard]] const char *internal_scale_label(std::uint32_t scale) noexcept;
[[nodiscard]] const char *internal_scale_short_label(std::uint32_t scale) noexcept;
[[nodiscard]] bool parse_internal_scale(const std::string &text, std::uint32_t &out) noexcept;
[[nodiscard]] std::int32_t clamp_volume(std::int32_t volume) noexcept;
[[nodiscard]] const char *scale_filter_name(ScaleFilter filter) noexcept;
[[nodiscard]] const char *scale_filter_label(ScaleFilter filter) noexcept;
[[nodiscard]] bool parse_scale_filter(const std::string &text, ScaleFilter &out) noexcept;
[[nodiscard]] ScaleFilter step_scale_filter(ScaleFilter current, int dir) noexcept;
[[nodiscard]] const char *emulation_speed_label(EmulationSpeed speed) noexcept;
[[nodiscard]] const char *emulation_speed_ini_value(EmulationSpeed speed) noexcept;
[[nodiscard]] EmulationSpeed cycle_emulation_speed(EmulationSpeed current) noexcept;
[[nodiscard]] bool parse_emulation_speed(const std::string &text, EmulationSpeed &out) noexcept;
[[nodiscard]] const char *reward_multiplier_label(RewardMultiplier mult) noexcept;
[[nodiscard]] const char *reward_multiplier_ini_value(RewardMultiplier mult) noexcept;
[[nodiscard]] bool parse_reward_multiplier(const std::string &text, RewardMultiplier &out) noexcept;
[[nodiscard]] std::uint32_t apply_reward_multiplier(std::uint32_t base_value, RewardMultiplier mult,
                                                    std::uint32_t max_value = 9'999'999u) noexcept;

// Parses INI text into `out`, preserving existing/default values for missing keys.
void parse_host_options_ini(const std::string &text, HostOptions &out);

// Formats persistent [Display] and [Audio] settings as deterministic INI text.
[[nodiscard]] std::string format_host_options_ini(const HostOptions &opts);

// Loads INI from `path` if present (returns false if file does not exist or cannot be opened).
bool load_host_options_file(const std::filesystem::path &path, HostOptions &out);

// Loads `path` if it exists; otherwise falls back to legacy `ff4_recomp.ini` in the same directory.
bool load_host_options_with_fallback(const std::filesystem::path &path, HostOptions &out);

// Atomically writes persistent host options to `path` (creating parent dirs as needed).
bool save_host_options_file(const std::filesystem::path &path, const HostOptions &opts);

} // namespace ff4_runner::platform
