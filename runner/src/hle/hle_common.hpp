// Shared HLE utilities and NID-aware registrar for the standalone FF4 runner.
// Adapted in part from Yakumo's MIT-licensed MHP3rd HLE common header
// (external/yakumo/profiles/mhp3rd/host/hle/hle_common.hpp, MIT License).
#pragma once

#include "kernel/kernel.hpp"
#include "platform/host_options.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ff4_runner {

using HleFunction = std::function<void(Runtime &, AllegrexContext &)>;

// PSP EABI argument registers: a0-a3 ($4-$7) then t0-t3 ($8-$11).
[[nodiscard]] inline std::uint32_t arg(const AllegrexContext &ctx, unsigned index) noexcept {
    return index < 4u ? ctx.gpr[4u + index] : ctx.gpr[8u + (index - 4u)];
}

[[nodiscard]] inline std::uint64_t arg64(const AllegrexContext &ctx, unsigned low_index) noexcept {
    return static_cast<std::uint64_t>(arg(ctx, low_index)) |
           (static_cast<std::uint64_t>(arg(ctx, low_index + 1u)) << 32u);
}

[[nodiscard]] std::string read_cstring(const psprecomp::GuestMemory &memory, std::uint32_t address,
                                       std::size_t max_length = 512u);
void write_cstring(psprecomp::GuestMemory &memory, std::uint32_t address, std::string_view text,
                   std::size_t capacity);
void store64(psprecomp::GuestMemory &memory, std::uint32_t address, std::uint64_t value);
[[nodiscard]] std::uint64_t load64(const psprecomp::GuestMemory &memory, std::uint32_t address);

// Registers HLE handlers explicitly by (library, nid, name) without adding
// silent stubs for unbound imports: any unbound import fails closed in Runtime.
class HleRegistrar {
public:
    explicit HleRegistrar(Runtime &runtime, bool trace_hle = false);

    void add(std::string_view library, std::uint32_t nid, std::string_view name, HleFunction function);
    // Records a human-readable NID name in runtime.nids() without binding a handler,
    // so fail-closed stop diagnostics display the exact PSP function name.
    void declare_name(std::string_view library, std::uint32_t nid, std::string_view name);

    [[nodiscard]] bool bound(const std::string &library, std::uint32_t nid) const;
    [[nodiscard]] std::size_t count() const noexcept { return bound_.size(); }

private:
    Runtime &runtime_;
    bool trace_hle_{false};
    std::set<std::pair<std::string, std::uint32_t>> bound_;
};

struct SystemState {
    std::uint32_t sdk_version{};
    std::uint32_t compiler_version{};
    std::uint32_t language{1u}; // English
    std::uint32_t button_assign{1u}; // Cross = confirm
    std::optional<SceUID> exit_callback;
    std::array<SceUID, 16> power_callbacks{};
    std::set<std::uint32_t> loaded_utility_modules;
    std::optional<SceUID> atrac_module_block;
    std::uint32_t atrac_module_address{};
};

[[nodiscard]] SystemState &system_state();

struct InputInjection {
    std::uint64_t start_vblank{};
    std::uint32_t buttons{};
    std::uint32_t duration_vblanks{1u};
};

struct MediaOptions {
    std::filesystem::path dump_frame_dir;
    std::uint32_t dump_every{1u};
    std::uint64_t dump_start_frame{0u};
    std::uint64_t dump_end_frame{0u};
    bool windowed{false};
    std::uint32_t window_scale{2u};
    bool window_scale_set{false};
    std::uint32_t internal_scale{4u};
    bool internal_scale_set{false};
    platform::ScaleFilter filter{platform::ScaleFilter::SharpBilinear};
    bool filter_set{false};
    std::int32_t volume{100};
    bool volume_set{false};
    bool no_encounters{false};
    bool exp_mult_set{false};
    platform::RewardMultiplier exp_mult{platform::RewardMultiplier::Normal};
    bool gil_mult_set{false};
    platform::RewardMultiplier gil_mult{platform::RewardMultiplier::Normal};
    std::filesystem::path options_ini_path; // loaded/saved ONLY when windowed == true
    std::filesystem::path ms0_dir;          // Memory Stick root (for Open Saves Folder)
    std::filesystem::path screenshot_dir{"local/screenshots"};
    std::filesystem::path dump_overlay_preview_path; // optional headless PNG preview of R3 overlay
    bool enable_ge_capture{false}; // dev-only F9 GE trace capture (disabled in normal player UI)
    bool pace_realtime{false};
    std::uint64_t max_frames{0u}; // 0 = unlimited
    std::vector<InputInjection> injected_inputs;
    std::uint64_t profile_start_frame{0u};
    std::uint64_t profile_end_frame{0u};
};

struct MediaSummary {
    std::uint64_t frames_presented{};
    std::uint64_t frames_dumped{};
    std::uint64_t first_non_black_frame{};
    std::uint32_t first_non_black_pixels{};
    std::uint64_t ge_lists{};
    std::uint64_t ge_primitives{};
    std::uint64_t ge_sprites{};
    std::uint64_t ge_triangles{};
    std::uint64_t ge_transfers{};
    std::uint64_t ge_pixels_written{};
};

struct AudioSummary {
    std::uint64_t output2_buffers{};
    std::uint64_t audio_buffers{};
    std::uint64_t audio_frames{};
    std::uint64_t sas_renders{};
    std::uint64_t sas_key_ons{};
    std::uint64_t atrac_tracks_opened{};
    std::uint64_t atrac_decodes{};
};

struct PsmfSummary {
    std::uint64_t movies_opened{};
    std::uint64_t video_frames{};
    std::uint64_t audio_frames{};
};

struct GuestFileSlice {
    bool valid{false};
    bool is_disc{false};
    std::uint64_t disc_offset{};
    std::uint64_t size{};
    std::filesystem::path host_path;
};

[[nodiscard]] GuestFileSlice resolve_guest_file_slice(const std::string &psp_path);
[[nodiscard]] std::size_t read_disc_slice(std::uint64_t offset, std::span<std::uint8_t> output);

void register_threadman(HleRegistrar &hle);
void register_sysmem(HleRegistrar &hle);
void register_io(HleRegistrar &hle, const std::filesystem::path &disc_image,
                 const std::filesystem::path &memory_stick, bool trace_io);
void register_system(HleRegistrar &hle);
void register_media(HleRegistrar &hle, const MediaOptions &options);
void notify_ge_cpu_vram_write(std::uint32_t addr) noexcept;
void shutdown_media();
[[nodiscard]] MediaSummary media_summary() noexcept;
void register_audio(HleRegistrar &hle, bool enable_host_output);
void shutdown_audio();
[[nodiscard]] AudioSummary audio_summary() noexcept;
void register_utility(HleRegistrar &hle, const std::filesystem::path &memory_stick, bool windowed);
void register_psmf(HleRegistrar &hle);
void shutdown_psmf();
[[nodiscard]] PsmfSummary psmf_summary() noexcept;
void declare_known_unimplemented_nids(HleRegistrar &hle);

} // namespace ff4_runner
