// Standalone Win32 launcher entry point for FF4-Recomp.
#include "launcher_ui.hpp"
#include "wic_png.hpp"

#include "platform/host_options.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

std::filesystem::path current_exe_dir(const char *argv0) {
#if defined(_WIN32)
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0u && len < MAX_PATH) {
        return std::filesystem::path(buf).parent_path();
    }
#endif
    if (argv0 && argv0[0] != '\0') {
        std::error_code ec;
        const auto abs = std::filesystem::absolute(argv0, ec);
        if (!ec) return abs.parent_path();
    }
    return std::filesystem::current_path();
}

} // namespace

int main(int argc, char **argv) {
    std::filesystem::path ms0_override;
    std::filesystem::path iso_override;
    std::filesystem::path preview_png;
    std::string preview_screen = "home";
    bool setup_only = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto need = [&](const char *flag) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << flag << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--ms0") {
            ms0_override = need("--ms0");
        } else if (arg == "--iso") {
            iso_override = need("--iso");
        } else if (arg == "--dump-preview") {
            preview_png = need("--dump-preview");
        } else if (arg == "--screen") {
            preview_screen = need("--screen");
        } else if (arg == "--setup-only") {
            setup_only = true;
        } else if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: Lunarian [options]\n"
                      << "  --ms0 <dir>              Override Memory Stick / config directory\n"
                      << "  --iso <path>             Preload a ULUS-10560 ISO path\n"
                      << "  --setup-only             Run one-time local setup headlessly and exit\n"
                      << "  --dump-preview <png>     Render a headless 960x544 UI preview PNG and exit\n"
                      << "  --screen <home|settings|setup>  Initial screen for --dump-preview\n";
            return 0;
        }
    }

    ff4_launcher::LauncherModel model{};
    model.paths = ff4_launcher::detect_launcher_paths(current_exe_dir(argc > 0 ? argv[0] : nullptr),
                                                      ms0_override);
    if (!model.paths.ini_path.empty()) {
        (void)ff4_runner::platform::load_host_options_with_fallback(model.paths.ini_path, model.opts);
    }

    const std::filesystem::path initial_iso =
        !iso_override.empty() ? iso_override : std::filesystem::path(model.opts.iso_path);
    if (!initial_iso.empty()) {
        ff4_launcher::load_iso_into_model(model, initial_iso, false);
    }

    if (setup_only) {
        if (!model.iso_info.valid) {
            std::cerr << "[launcher] Invalid or missing ISO: " << model.iso_info.error << "\n";
            return 1;
        }
        const auto t0 = std::chrono::steady_clock::now();
        ff4_launcher::SetupPipeline pipeline;
        pipeline.start(model.paths, initial_iso);
        pipeline.wait();
        const auto snap = pipeline.snapshot();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - t0)
                            .count();
        if (!snap.succeeded) {
            std::cerr << "[launcher] Setup failed after " << (ms / 1000.0) << "s: " << snap.error << "\n";
            return 1;
        }
        std::cout << "[launcher] Setup succeeded in " << (ms / 1000.0) << "s -> "
                  << model.paths.runner_exe.string() << "\n";
        return 0;
    }

    if (!preview_png.empty()) {
        if (preview_screen == "settings") {
            model.screen = ff4_launcher::LauncherScreen::Settings;
            model.settings_tab = ff4_launcher::SettingsTab::Enhancements;
        } else if (preview_screen == "setup") {
            model.screen = ff4_launcher::LauncherScreen::Setup;
            model.setup_progress.running = true;
            model.setup_progress.stage_index = 4;
            model.setup_progress.percent = 64;
            model.setup_progress.stage_title = "Step 5/5: Compiling recompiled units";
            model.setup_progress.detail = "Compiled 120 / 189 units...";
        } else {
            model.screen = ff4_launcher::LauncherScreen::Home;
        }
        std::vector<std::uint32_t> rgba;
        if (!ff4_launcher::render_launcher_frame_rgba(model, rgba)) {
            std::cerr << "Failed to render launcher preview\n";
            return 1;
        }
        if (!ff4_launcher::write_png_rgba_wic(preview_png, rgba, ff4_launcher::kLauncherWidth,
                                              ff4_launcher::kLauncherHeight)) {
            std::cerr << "Failed to write preview PNG: " << preview_png.string() << "\n";
            return 1;
        }
        std::cout << "[launcher] wrote preview: " << preview_png.string() << "\n";
        return 0;
    }

    return ff4_launcher::run_launcher_window(model);
}
