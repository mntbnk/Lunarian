// Unit tests for FF4-Recomp-Launcher: PARAM.SFO validation, layout detection,
// shared INI persistence, WIC PNG bilinear scaling, and settings UI state.
#include "iso_inspect.hpp"
#include "launcher_ui.hpp"
#include "setup_pipeline.hpp"
#include "wic_png.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

std::vector<std::uint8_t> make_synthetic_sfo(const std::string &disc_id, const std::string &title) {
    std::string keys;
    const std::uint16_t k0 = 0u;
    keys += "DISC_ID";
    keys.push_back('\0');
    const std::uint16_t k1 = static_cast<std::uint16_t>(keys.size());
    keys += "TITLE";
    keys.push_back('\0');
    while ((keys.size() & 3u) != 0u) keys.push_back('\0');

    std::string vals;
    const std::uint32_t v0 = 0u;
    vals += disc_id;
    vals.push_back('\0');
    while ((vals.size() & 3u) != 0u) vals.push_back('\0');
    const std::uint32_t v1 = static_cast<std::uint32_t>(vals.size());
    vals += title;
    vals.push_back('\0');
    while ((vals.size() & 3u) != 0u) vals.push_back('\0');

    const std::uint32_t key_off = 20u + 2u * 16u;
    const std::uint32_t val_off = key_off + static_cast<std::uint32_t>(keys.size());
    std::vector<std::uint8_t> buf(val_off + vals.size(), 0u);

    auto wr16 = [&](std::size_t off, std::uint16_t v) {
        buf[off] = static_cast<std::uint8_t>(v & 0xFFu);
        buf[off + 1u] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
    };
    auto wr32 = [&](std::size_t off, std::uint32_t v) {
        buf[off] = static_cast<std::uint8_t>(v & 0xFFu);
        buf[off + 1u] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
        buf[off + 2u] = static_cast<std::uint8_t>((v >> 16u) & 0xFFu);
        buf[off + 3u] = static_cast<std::uint8_t>((v >> 24u) & 0xFFu);
    };

    buf[0] = 0x00u;
    buf[1] = 0x50u;
    buf[2] = 0x53u;
    buf[3] = 0x46u;
    wr32(4u, 0x00000101u);
    wr32(8u, key_off);
    wr32(12u, val_off);
    wr32(16u, 2u);

    // Entry 0: DISC_ID
    wr16(20u, k0);
    wr16(22u, 0x0204u);
    wr32(24u, static_cast<std::uint32_t>(disc_id.size() + 1u));
    wr32(28u, static_cast<std::uint32_t>(disc_id.size() + 1u));
    wr32(32u, v0);

    // Entry 1: TITLE
    wr16(36u, k1);
    wr16(38u, 0x0204u);
    wr32(40u, static_cast<std::uint32_t>(title.size() + 1u));
    wr32(44u, static_cast<std::uint32_t>(title.size() + 1u));
    wr32(48u, v1);

    std::memcpy(buf.data() + key_off, keys.data(), keys.size());
    std::memcpy(buf.data() + val_off, vals.data(), vals.size());
    return buf;
}

void test_param_sfo_parsing() {
    const auto sfo = make_synthetic_sfo("ULUS10560", "FINAL FANTASY IV Complete Collection");
    const auto meta = ff4_launcher::parse_param_sfo(sfo);
    require(meta.valid, "valid synthetic SFO failed to parse");
    require(meta.disc_id == "ULUS10560", "DISC_ID mismatch");
    require(meta.title == "FINAL FANTASY IV Complete Collection", "TITLE mismatch");

    std::vector<std::uint8_t> bad = {1, 2, 3, 4};
    require(!ff4_launcher::parse_param_sfo(bad).valid, "corrupt SFO should fail cleanly");
}

void test_layout_detection() {
    const auto tmp = std::filesystem::temp_directory_path() / "ff4_launcher_layout_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);

    // Simulate PackagedRelease layout (including automatic toolchain bootstrap script)
    std::filesystem::create_directories(tmp / "runtime", ec);
    std::filesystem::create_directories(tmp / "tools", ec);
    std::filesystem::create_directories(tmp / "toolchain", ec);
    {
        std::ofstream(tmp / "tools/psp_recomp.exe") << "stub";
        std::ofstream(tmp / "tools/decrypt-prx.exe") << "stub";
        std::ofstream(tmp / "runtime/libff4_recomp_host.a") << "stub";
        std::ofstream(tmp / "runtime/libpsprecomp_core.a") << "stub";
        std::ofstream(tmp / "toolchain/Setup-Toolchain.ps1") << "# stub";
    }
    const auto pkg = ff4_launcher::detect_launcher_paths(tmp);
    require(pkg.mode == ff4_launcher::LayoutMode::PackagedRelease, "expected PackagedRelease layout");
    require(pkg.ini_path == (tmp / "data/ms0/lunarian.ini"), "packaged ini_path mismatch");
    require(pkg.runner_exe == (tmp / "lunarian_runtime.exe"), "packaged runner_exe mismatch");
    require(pkg.toolchain_script == (tmp / "toolchain/Setup-Toolchain.ps1"), "toolchain_script mismatch");
    require(pkg.tools_ready(), "tools_ready should succeed when Setup-Toolchain.ps1 is present");
    require(!pkg.runner_ready(), "runner should not be ready before build");

    std::filesystem::remove_all(tmp, ec);
}

void test_settings_and_render() {
    ff4_launcher::LauncherModel model{};
    model.paths.ini_path.clear(); // in-memory test
    model.screen = ff4_launcher::LauncherScreen::Settings;
    model.settings_tab = ff4_launcher::SettingsTab::Display;
    // Row 1: Internal Resolution cycles 4 -> 5 -> 8 -> 1
    require(model.opts.internal_scale == 4u, "default internal_scale should be 4x");
    ff4_launcher::adjust_setting_row(model, 1, 1, true);
    require(model.opts.internal_scale == 5u, "launcher internal_scale -> 5x failed");
    ff4_launcher::adjust_setting_row(model, 1, 1, true);
    require(model.opts.internal_scale == 8u, "launcher internal_scale -> 8x failed");
    ff4_launcher::adjust_setting_row(model, 1, 1, true);
    require(model.opts.internal_scale == 1u, "launcher internal_scale wrap 8x -> 1x failed");
    // Row 2: Scale cycles 2 -> 3 -> 4 -> 1440p -> 4K; Row 3: Filter cycles SharpBilinear -> Linear -> Nearest -> SharpBilinear
    ff4_launcher::adjust_setting_row(model, 2, 1, true);
    ff4_launcher::adjust_setting_row(model, 2, 1, true);
    ff4_launcher::adjust_setting_row(model, 2, 1, true);
    require(model.opts.scale == ff4_runner::platform::kWindowScale1440p, "launcher scale -> 1440p failed");
    ff4_launcher::adjust_setting_row(model, 2, 1, true);
    require(model.opts.scale == ff4_runner::platform::kWindowScale4K, "launcher scale -> 4K failed");
    ff4_launcher::adjust_setting_row(model, 3, 1, true);
    require(model.opts.filter == ff4_runner::platform::ScaleFilter::Linear, "launcher filter -> Linear failed");
    ff4_launcher::adjust_setting_row(model, 3, 1, true);
    require(model.opts.filter == ff4_runner::platform::ScaleFilter::Nearest, "launcher filter -> Nearest failed");
    ff4_launcher::adjust_setting_row(model, 3, 1, true);
    require(model.opts.filter == ff4_runner::platform::ScaleFilter::SharpBilinear, "launcher filter -> SharpBilinear failed");

    model.settings_tab = ff4_launcher::SettingsTab::Enhancements;

    ff4_launcher::adjust_setting_row(model, 0, 1, true); // Fast-Forward -> 2x
    ff4_launcher::adjust_setting_row(model, 1, 1, true); // Random Encounters -> Off
    ff4_launcher::adjust_setting_row(model, 2, 1, true); // EXP -> 2x
    ff4_launcher::adjust_setting_row(model, 3, 1, true); // Gil -> 2x
    require(model.opts.speed == ff4_runner::platform::EmulationSpeed::Fast2x, "speed toggle failed");
    require(!model.opts.random_encounters, "encounters toggle failed");
    require(model.opts.exp_multiplier == ff4_runner::platform::RewardMultiplier::Double, "EXP step failed");
    require(model.opts.gil_multiplier == ff4_runner::platform::RewardMultiplier::Double, "Gil step failed");

    // Bilinear resize sanity
    ff4_launcher::RgbaImage src{2u, 2u, {0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u, 0xFFFFFFFFu}};
    const auto scaled = ff4_launcher::resize_rgba_bilinear(src, 8u, 8u);
    require(scaled.width == 8u && scaled.height == 8u && scaled.pixels.size() == 64u, "resize failed");

    // Headless launcher frame render sanity (960x544)
    std::vector<std::uint32_t> rgba;
    require(ff4_launcher::render_launcher_frame_rgba(model, rgba), "render_launcher_frame_rgba failed");
    require(rgba.size() == static_cast<std::size_t>(ff4_launcher::kLauncherWidth) *
                               ff4_launcher::kLauncherHeight,
            "rendered framebuffer size mismatch");
}

void test_compile_workers_and_safe_resume() {
    constexpr std::uint64_t kGiB = 1024ull * 1024ull * 1024ull;
    // High-RAM 24-thread machine uses all 24 threads (no 6-thread cap)
    require(ff4_launcher::compute_compile_workers(24u, 32ull * kGiB, 20ull * kGiB) == 24u,
            "32GB/24t host should use 24 workers");
    // 16-thread 16GB machine uses all 16 threads
    require(ff4_launcher::compute_compile_workers(16u, 16ull * kGiB, 10ull * kGiB) == 16u,
            "16GB/16t host should use 16 workers");
    // 4GB low-RAM laptop caps workers conservatively to avoid OOM
    const unsigned low_ram = ff4_launcher::compute_compile_workers(16u, 4ull * kGiB, 2ull * kGiB);
    require(low_ram >= 1u && low_ram <= 5u, "4GB host should cap workers conservatively");
    // Unknown RAM falls back safely to min(hw, 8)
    require(ff4_launcher::compute_compile_workers(24u, 0u, 0u) == 8u, "unknown RAM fallback mismatch");

    // Stamp invalidation + .o.tmp cleanup + up-to-date check
    const auto tmp = std::filesystem::temp_directory_path() / "lunarian_resume_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    std::filesystem::create_directories(tmp, ec);

    const auto src = tmp / "unit_0000.cpp";
    const auto obj = tmp / "unit_0000.o";
    const auto orphan_tmp = tmp / "unit_0001.o.tmp";
    {
        std::ofstream(src) << "int x = 1;\n";
        std::ofstream(orphan_tmp) << "partial";
    }

    // First run writes stamp & cleans orphan .tmp
    require(!ff4_launcher::check_and_update_compile_stamp(tmp, "sig-v1"), "initial stamp should be new");
    require(!std::filesystem::exists(orphan_tmp), "orphan .o.tmp should be deleted");
    require(!ff4_launcher::is_unit_object_up_to_date(src, obj), "missing .o must not be up-to-date");

    // Empty .o must not count as up-to-date
    { std::ofstream(obj, std::ios::binary); }
    require(!ff4_launcher::is_unit_object_up_to_date(src, obj), "empty .o must not be up-to-date");

    // Non-empty .o newer than src counts as up-to-date and survives matching stamp check
    { std::ofstream(obj, std::ios::binary) << "ELF_OBJ_DATA"; }
    require(ff4_launcher::is_unit_object_up_to_date(src, obj), "valid .o should be up-to-date");
    require(ff4_launcher::check_and_update_compile_stamp(tmp, "sig-v1"), "matching stamp should return true");
    require(std::filesystem::exists(obj), "matching stamp must preserve valid .o");

    // Changing compiler flags invalidates stamp and removes stale .o
    require(!ff4_launcher::check_and_update_compile_stamp(tmp, "sig-v2"), "changed stamp should return false");
    require(!std::filesystem::exists(obj), "changed stamp must clear stale .o");

    // Unity batch planner: deterministic size-balanced LPT partitioning & member mtime check
    std::vector<std::filesystem::path> fake_units;
    for (int i = 0; i < 40; ++i) {
        const auto p = tmp / ("generated_unit_" + std::to_string(i) + ".cpp");
        std::ofstream(p, std::ios::binary) << std::string(static_cast<std::size_t>((i + 1) * 100), 'a');
        fake_units.push_back(p);
    }
    const auto batches = ff4_launcher::plan_unity_batches(fake_units, 16u);
    require(batches.size() == 16u, "expected 16 unity batches for 40 units / 16 workers");
    std::size_t total_members = 0u;
    for (const auto &b : batches) {
        require(!b.empty(), "every unity batch must be non-empty");
        total_members += b.size();
    }
    require(total_members == fake_units.size(), "unity batch planner must include every unit exactly once");
    const auto u0 = tmp / "unity_00.cpp";
    const auto u0_obj = tmp / "unity_00.o";
    { std::ofstream(u0, std::ios::binary) << "#include \"x.cpp\"\n"; }
    { std::ofstream(u0_obj, std::ios::binary) << "OBJ"; }
    require(ff4_launcher::is_unity_batch_up_to_date(u0, batches[0], u0_obj),
            "unity batch should be up-to-date when .o is newer than wrapper and all members");

    std::filesystem::remove_all(tmp, ec);
}

void test_packaged_toolchain_isolation() {
    const auto tmp = std::filesystem::temp_directory_path() / "lunarian_packaged_toolchain_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);

    std::filesystem::create_directories(tmp / "runtime", ec);
    std::filesystem::create_directories(tmp / "tools", ec);
    std::filesystem::create_directories(tmp / "toolchain", ec);
    {
        std::ofstream(tmp / "tools/psp_recomp.exe") << "stub";
        std::ofstream(tmp / "tools/decrypt-prx.exe") << "stub";
        std::ofstream(tmp / "runtime/libff4_recomp_host.a") << "stub";
        std::ofstream(tmp / "runtime/libpsprecomp_core.a") << "stub";
        std::ofstream(tmp / "toolchain/Setup-Toolchain.ps1") << "# stub";
    }

    auto pkg = ff4_launcher::detect_launcher_paths(tmp);
    require(pkg.mode == ff4_launcher::LayoutMode::PackagedRelease, "expected PackagedRelease layout");
    require(pkg.devkit_bin.empty(), "devkit_bin must be empty before toolchain install");
    require(ff4_launcher::resolve_gpp_exe(pkg).empty(),
            "PackagedRelease must never fall back to a system PATH g++.exe");
    require(pkg.tools_ready(), "tools_ready should succeed when Setup-Toolchain.ps1 exists");

    std::filesystem::remove(tmp / "toolchain/Setup-Toolchain.ps1", ec);
    require(!pkg.tools_ready(),
            "tools_ready must fail in PackagedRelease without managed g++ or Setup-Toolchain.ps1");

    std::filesystem::create_directories(tmp / "toolchain/w64devkit/bin", ec);
    {
        std::ofstream(tmp / "toolchain/Setup-Toolchain.ps1") << "# stub";
        std::ofstream(tmp / "toolchain/w64devkit/bin/g++.exe") << "stub";
    }
    pkg = ff4_launcher::detect_launcher_paths(tmp);
    require(pkg.devkit_bin == (tmp / "toolchain/w64devkit/bin"),
            "detect_launcher_paths should find managed toolchain/w64devkit/bin");
    require(ff4_launcher::resolve_gpp_exe(pkg) == (tmp / "toolchain/w64devkit/bin/g++.exe"),
            "resolve_gpp_exe must return managed toolchain g++.exe");

    std::filesystem::remove_all(tmp, ec);
}

} // namespace

int main() {
    try {
        test_param_sfo_parsing();
        test_layout_detection();
        test_packaged_toolchain_isolation();
        test_settings_and_render();
        test_compile_workers_and_safe_resume();
        std::cout << "All launcher unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "LAUNCHER TEST FAILURE: " << ex.what() << "\n";
        return 1;
    }
}
