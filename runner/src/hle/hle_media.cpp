// sceCtrl, sceDisplay, and software-VRAM sceGe_user HLE bindings.
#include "hle_common.hpp"
#include "gpu/d3d11_ge_backend.hpp"
#include "gpu/framebuffer_capture.hpp"
#include "gpu/ge_processor.hpp"
#include "platform/audio_output.hpp"
#include "platform/display_window.hpp"
#include "platform/host_options.hpp"
#include "platform/overlay_menu.hpp"
#include "qol/gameplay_boosts.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#endif

namespace ff4_runner {
namespace {

// ---------------------------------------------------------------------------
// sceCtrl (neutral samples headless, live keyboard/XInput when --window)

struct CtrlSample {
    std::uint32_t timestamp{};
    std::uint32_t buttons{};
    std::uint8_t lx{0x80u};
    std::uint8_t ly{0x80u};
};

struct CtrlState {
    std::uint32_t mode{0u};
    std::uint32_t cycle{0u};
    std::int32_t idle_reset{-1};
    std::int32_t idle_back{-1};
    std::deque<CtrlSample> ring;
    std::size_t unread{0u};
    bool clock_armed{false};
};

struct DisplayFramebuffer {
    std::uint32_t address{};
    std::uint32_t stride{};
    std::uint32_t format{};
};

struct DisplayState {
    std::uint32_t mode{0u};
    std::uint32_t width{480u};
    std::uint32_t height{272u};
    std::optional<DisplayFramebuffer> current_fb;
    std::optional<DisplayFramebuffer> pending_fb;
    MediaOptions options{};
    platform::DisplayWindow window;
    std::vector<std::uint32_t> rgba_scratch;
    std::vector<std::uint32_t> overlay_rgba_scratch;
    std::uint64_t frames_presented{};
    std::uint64_t frames_dumped{};
    std::uint64_t first_non_black_frame{};
    std::uint32_t first_non_black_pixels{};
    bool overlay_preview_written{false};
    bool pacing_started{false};
    bool timer_period_active{false};
    std::chrono::steady_clock::time_point pace_real_base{};
    std::uint64_t pace_virtual_base{};

    // Live FPS / frame-time readout for --window title bar
    bool fps_started{false};
    std::chrono::steady_clock::time_point fps_window_t0{};
    std::chrono::steady_clock::time_point last_frame_end{};
    std::uint64_t fps_frame_count{};
    std::uint64_t fps_work_us_sum{};
    double last_fps{0.0};
    double last_avg_ms{0.0};

    // Live host options & R3/F10 overlay state (windowed mode only)
    platform::HostOptions live_opts{};
    std::uint64_t live_opts_version{0u};
    std::uint32_t screenshot_counter{0u};
    platform::OverlayMenu overlay_menu{};
    platform::OverlayTab last_overlay_tab{platform::OverlayTab::Display};
    bool prev_r3_down{false};
    bool input_release_guard{false};

    // Live F9 60-frame GE debug capture (windowed mode only)
    bool ge_capture_active{false};
    std::uint32_t ge_capture_remaining{0u};
    std::uint32_t ge_capture_index{0u};
    std::FILE *ge_capture_file{nullptr};
    std::filesystem::path ge_capture_dir{"local/ge-capture"};
    std::chrono::steady_clock::time_point ge_capture_frame_t0{};
    std::uint64_t ge_capture_frame_ge_us{0u};
    gpu::GeStats ge_capture_ge_prev{};

    // Frame profiling window (optional --profile <start>:<end>)
    bool profile_active{false};
    std::chrono::steady_clock::time_point profile_t0{};
    std::uint64_t profile_frames{};
    std::uint64_t profile_ge_us{};
    std::uint64_t profile_present_us{};
    gpu::GeStats profile_ge_start{};
};

struct GeCallbackDescriptor {
    std::uint32_t signal{};
    std::uint32_t signal_arg{};
    std::uint32_t finish{};
    std::uint32_t finish_arg{};
    std::uint32_t gp{};
};

struct GeListRecord {
    std::uint32_t start{};
    std::uint32_t stall{};
    std::int32_t callback_id{-1};
    gpu::GeListExecution exec{};
    bool retired{false};
};

struct GeState {
    gpu::GeContext ctx{};
    std::unique_ptr<gpu::D3D11GeBackend> hw_backend;
    std::array<std::optional<GeCallbackDescriptor>, 16> callbacks{};
    std::map<std::uint32_t, GeListRecord> lists;
    std::uint32_t next_list_id{0x35000000u};
};

CtrlState &ctrl() {
    static CtrlState state;
    return state;
}

DisplayState &display() {
    static DisplayState state;
    return state;
}

GeState &ge() {
    static GeState state;
    return state;
}

void write_ctrl_sample(psprecomp::GuestMemory &mem, std::uint32_t addr, const CtrlSample &s) {
    mem.store32(addr + 0u, s.timestamp);
    mem.store32(addr + 4u, s.buttons & 0x00FFFFFFu);
    mem.store8(addr + 8u, ctrl().mode != 0u ? s.lx : 0x80u);
    mem.store8(addr + 9u, ctrl().mode != 0u ? s.ly : 0x80u);
    for (std::uint32_t i = 10u; i < 16u; ++i) mem.store8(addr + i, 0u);
}

std::uint64_t next_ctrl_sample_deadline(std::uint64_t now) {
    constexpr std::uint64_t kBlankUs = 818u;
    const std::uint64_t base = Kernel::next_vblank_deadline(now >= kBlankUs ? now - kBlankUs : 0u);
    return base + kBlankUs;
}

void schedule_next_ctrl_sample();

void on_ctrl_sample_tick() {
    CtrlSample sample{};
    sample.timestamp = static_cast<std::uint32_t>(kernel().now_us());
    if (display().options.windowed && display().window.active()) {
        const auto live = display().window.poll_input();
        sample.buttons = live.buttons;
        sample.lx = live.lx;
        sample.ly = live.ly;
    }
    const std::uint64_t vb = kernel().vblank_count();
    for (const auto &inj : display().options.injected_inputs) {
        if (vb >= inj.start_vblank && vb < inj.start_vblank + inj.duration_vblanks) {
            sample.buttons |= inj.buttons;
        }
    }

    auto &c = ctrl();
    if (c.ring.size() >= 64u) c.ring.pop_front();
    c.ring.push_back(sample);
    if (c.unread < c.ring.size()) ++c.unread;

    bool consumed_by_waiter = false;
    kernel().wake_controller_waiters([&](Thread &thread) {
        if (thread.wait.out_address == 0u ||
            !kernel().runtime().memory().contains(thread.wait.out_address, 16u)) {
            return false;
        }
        write_ctrl_sample(kernel().runtime().memory(), thread.wait.out_address, sample);
        consumed_by_waiter = true;
        return true;
    });
    if (consumed_by_waiter && c.unread > 0u) --c.unread;

    schedule_next_ctrl_sample();
}

void schedule_next_ctrl_sample() {
    const std::uint64_t next = next_ctrl_sample_deadline(kernel().now_us());
    kernel().schedule_event(next, &on_ctrl_sample_tick);
}

void update_window_title(DisplayState &d, bool include_stats) {
    if (!d.options.windowed || !d.window.active()) return;
    std::string title = "Lunarian";
    if (d.live_opts.show_fps && include_stats) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), " | %.1f FPS | %.2f ms/f", d.last_fps, d.last_avg_ms);
        title += buf;
    }
    if (d.live_opts.speed != platform::EmulationSpeed::Normal) {
        title += " | ";
        title += platform::emulation_speed_label(d.live_opts.speed);
    }
    if (d.live_opts.muted) {
        title += " | Muted";
    }
    if (d.live_opts.has_active_boosts()) {
        title += " | Boosts";
    }
    if (d.ge_capture_active) {
        char cbuf[48];
        std::snprintf(cbuf, sizeof(cbuf), " | GE CAPTURE %u/60", static_cast<unsigned>(d.ge_capture_index));
        title += cbuf;
    }
    if (d.overlay_menu.is_open()) {
        title += " | MENU";
    } else if (d.live_opts.paused) {
        title += " | PAUSED";
    }
    d.window.set_title(title);
}

void finish_ge_capture(DisplayState &d) {
    if (!d.ge_capture_active) return;
    if (d.ge_capture_file != nullptr) {
        std::fflush(d.ge_capture_file);
        std::fclose(d.ge_capture_file);
        d.ge_capture_file = nullptr;
    }
    ge().ctx.trace_commands = false;
    ge().ctx.trace_stream = nullptr;
    const std::uint32_t captured = d.ge_capture_index;
    d.ge_capture_active = false;
    d.ge_capture_remaining = 0u;
    d.ge_capture_index = 0u;
    std::cout << "[ge-capture] finished " << captured << " frames -> " << d.ge_capture_dir.string()
              << " (frame_00.png..frame_" << (captured > 0u ? captured - 1u : 0u) << ".png + ge_trace.txt)\n";
    update_window_title(d, d.fps_started && d.last_fps > 0.0);
}

void start_ge_capture(DisplayState &d) {
    if (d.ge_capture_active) return;
    std::error_code ec;
    std::filesystem::create_directories(d.ge_capture_dir, ec);
    // Remove stale frame_*.png from any previous capture so the folder stays clean.
    for (const auto &entry : std::filesystem::directory_iterator(d.ge_capture_dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".png") {
            std::filesystem::remove(entry.path(), ec);
        }
    }
    const auto trace_path = d.ge_capture_dir / "ge_trace.txt";
    d.ge_capture_file = std::fopen(trace_path.string().c_str(), "wb");
    if (d.ge_capture_file == nullptr) {
        std::cerr << "[ge-capture] warning: failed to open " << trace_path.string() << "\n";
        return;
    }
    d.ge_capture_active = true;
    d.ge_capture_remaining = 60u;
    d.ge_capture_index = 0u;
    d.ge_capture_frame_t0 = std::chrono::steady_clock::now();
    d.ge_capture_frame_ge_us = 0u;
    d.ge_capture_ge_prev = ge().ctx.stats;
    std::fprintf(d.ge_capture_file,
                 "# FF4-Recomp F9 GE Capture (60 frames starting after presented frame #%llu)\n",
                 static_cast<unsigned long long>(d.frames_presented));
    std::fflush(d.ge_capture_file);
    std::cout << "[ge-capture] started 60-frame capture -> " << d.ge_capture_dir.string() << "\n";
    update_window_title(d, d.fps_started && d.last_fps > 0.0);
}

void save_live_screenshot(DisplayState &d, std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) return;
    std::vector<std::uint32_t> shot_rgba;
    const std::vector<std::uint32_t> *src_rgba = &d.rgba_scratch;
    std::uint32_t shot_w = width;
    std::uint32_t shot_h = height;
    if (ge().hw_backend && ge().hw_backend->ready() && d.current_fb) {
        if (ge().hw_backend->readback_framebuffer_rgba(kernel().runtime().memory(),
                                                       d.current_fb->address, d.current_fb->stride,
                                                       d.current_fb->format, width, height,
                                                       shot_rgba, shot_w, shot_h)) {
            src_rgba = &shot_rgba;
        }
    }
    if (src_rgba->empty()) return;
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm_val{};
#if defined(_WIN32)
    localtime_s(&tm_val, &tt);
#else
    localtime_r(&tt, &tm_val);
#endif
    char name[96];
    std::snprintf(name, sizeof(name), "lunarian_%04d%02d%02d_%02d%02d%02d_%03u.png",
                  tm_val.tm_year + 1900, tm_val.tm_mon + 1, tm_val.tm_mday,
                  tm_val.tm_hour, tm_val.tm_min, tm_val.tm_sec,
                  static_cast<unsigned>(++d.screenshot_counter % 1000u));
    const auto dir = d.options.screenshot_dir.empty() ? std::filesystem::path("local/screenshots")
                                                    : d.options.screenshot_dir;
    const auto path = dir / name;
    if (gpu::write_png_rgba(path, *src_rgba, shot_w, shot_h)) {
        std::cout << "[screenshot] wrote " << path.string() << " (" << shot_w << "x" << shot_h << ")\n";
    } else {
        std::cerr << "[screenshot] warning: failed to write " << path.string() << "\n";
    }
}

void open_live_saves_folder(DisplayState &d) {
#if defined(_WIN32)
    // Exit borderless fullscreen transiently so Explorer opens visibly in front.
    if (d.options.windowed && d.window.active() && d.live_opts.fullscreen) {
        d.live_opts.fullscreen = false;
        d.window.apply_options(d.live_opts, false, true, false);
        d.live_opts_version = d.window.options_version();
    }
    const std::filesystem::path ms0_root =
        !d.options.ms0_dir.empty()
            ? d.options.ms0_dir
            : (!d.options.options_ini_path.empty() ? d.options.options_ini_path.parent_path()
                                                   : std::filesystem::path("local/runner-ms0"));
    const std::filesystem::path save_dir = ms0_root / "PSP/SAVEDATA";
    std::error_code ec;
    std::filesystem::create_directories(save_dir, ec);
    ShellExecuteW(nullptr, L"open", save_dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    (void)d;
#endif
}

void sync_live_options(DisplayState &d) {
    if (!d.options.windowed || !d.window.active()) return;
    const std::uint64_t ver = d.window.options_version();
    if (ver != d.live_opts_version) {
        const auto prev = d.live_opts;
        d.live_opts = d.window.options();
        d.live_opts_version = ver;
        platform::audio_output_set_volume(d.live_opts.volume);
        platform::audio_output_set_muted(d.live_opts.muted);
        platform::audio_output_set_fast_forward(d.live_opts.speed != platform::EmulationSpeed::Normal);
        qol::set_gameplay_boosts_from_options(d.live_opts);
        if (d.live_opts.speed != prev.speed) {
            d.pacing_started = false;
        }
        if (d.live_opts.internal_scale != prev.internal_scale && ge().hw_backend && ge().hw_backend->ready() &&
            !d.overlay_menu.is_open()) {
            ge().hw_backend->set_internal_scale(d.live_opts.internal_scale);
        }
        if (d.live_opts.show_fps != prev.show_fps || d.live_opts.speed != prev.speed ||
            d.live_opts.muted != prev.muted || d.live_opts.paused != prev.paused ||
            d.live_opts.has_active_boosts() != prev.has_active_boosts()) {
            update_window_title(d, d.fps_started && d.last_fps > 0.0);
        }
    }
    if (d.window.consume_persistent_dirty() && !d.options.options_ini_path.empty()) {
        (void)platform::save_host_options_file(d.options.options_ini_path, d.live_opts);
    }
}

void run_overlay_modal(DisplayState &d, std::uint32_t width, std::uint32_t height) {
    const bool use_hw_swap = ge().hw_backend && ge().hw_backend->has_swapchain() && d.current_fb.has_value();
    if (!d.options.windowed || !d.window.active() || (!use_hw_swap && d.rgba_scratch.empty())) return;

    const std::uint32_t initial_internal_scale = d.live_opts.internal_scale;
    platform::audio_output_set_paused(true);
    d.window.set_overlay_open(true);
    d.window.set_input_suppressed(true);
    d.overlay_menu.open(d.last_overlay_tab);
    update_window_title(d, d.fps_started && d.last_fps > 0.0);

    // Drain any pending toggle/cancel edges from the opening press.
    while (d.window.consume_overlay_toggle_request()) {}
    while (d.window.consume_overlay_cancel_request()) {}

    using Clock = std::chrono::steady_clock;
    std::uint32_t prev_raw = d.window.poll_overlay_raw_buttons();
    bool prev_r3 = d.window.poll_r3_pressed();
    std::uint32_t repeat_dir = 0u;
    auto repeat_next = Clock::now();

    std::string toast;
    auto toast_until = Clock::time_point{};
    bool needs_redraw = true;

    while (d.overlay_menu.is_open() && !d.window.close_requested()) {
        const auto now = Clock::now();
        const std::uint64_t prev_ver = d.live_opts_version;
        sync_live_options(d);
        if (d.live_opts_version != prev_ver) {
            needs_redraw = true;
        }

        while (d.window.consume_screenshot_request()) {
            save_live_screenshot(d, width, height);
            toast = "Screenshot saved";
            toast_until = now + std::chrono::seconds(2);
            needs_redraw = true;
        }
        while (d.window.consume_open_saves_request()) {
            open_live_saves_folder(d);
            toast = "Opened saves folder";
            toast_until = now + std::chrono::seconds(2);
            needs_redraw = true;
        }

        if (!toast.empty() && now >= toast_until) {
            toast.clear();
            needs_redraw = true;
        }

        const bool r3_now = d.window.poll_r3_pressed();
        const bool r3_edge = r3_now && !prev_r3;
        prev_r3 = r3_now;

        const bool toggle_edge = d.window.consume_overlay_toggle_request();
        const bool cancel_edge = d.window.consume_overlay_cancel_request();

        const std::uint32_t raw = d.window.poll_overlay_raw_buttons();
        std::uint32_t step_mask = raw & ~prev_raw;
        prev_raw = raw;

        // Smooth key/D-pad repeat for directional movement & slider adjustments.
        constexpr std::uint32_t kRepeatMask = platform::OverlayInput::kUp | platform::OverlayInput::kDown |
                                              platform::OverlayInput::kLeft | platform::OverlayInput::kRight;
        const std::uint32_t held_dirs = raw & kRepeatMask;
        if (step_mask & kRepeatMask) {
            repeat_dir = step_mask & kRepeatMask;
            repeat_next = now + std::chrono::milliseconds(320);
        } else if (repeat_dir != 0u && (held_dirs & repeat_dir) == repeat_dir) {
            if (now >= repeat_next) {
                step_mask |= repeat_dir;
                repeat_next = now + std::chrono::milliseconds(90);
            }
        } else {
            repeat_dir = 0u;
        }

        if (r3_edge || toggle_edge || cancel_edge) {
            step_mask |= platform::OverlayInput::kCancel;
        }

        if (step_mask != platform::OverlayInput::kNone) {
            const auto res = d.overlay_menu.handle_input(step_mask, d.live_opts);
            needs_redraw = true;
            if (res.options_changed) {
                d.window.apply_options(d.live_opts, res.persistent_changed, res.fullscreen_changed,
                                       res.scale_changed);
                d.live_opts_version = d.window.options_version();
                platform::audio_output_set_volume(d.live_opts.volume);
                platform::audio_output_set_muted(d.live_opts.muted);
                platform::audio_output_set_fast_forward(d.live_opts.speed !=
                                                        platform::EmulationSpeed::Normal);
                qol::set_gameplay_boosts_from_options(d.live_opts);
                if (res.persistent_changed && !d.options.options_ini_path.empty()) {
                    (void)d.window.consume_persistent_dirty();
                    (void)platform::save_host_options_file(d.options.options_ini_path, d.live_opts);
                }
                update_window_title(d, d.fps_started && d.last_fps > 0.0);
            }
            if (res.request_screenshot) {
                save_live_screenshot(d, width, height);
            }
            if (res.request_open_saves) {
                open_live_saves_folder(d);
            }
            if (!res.toast_message.empty()) {
                toast = res.toast_message;
                toast_until = now + std::chrono::seconds(2);
            }
            if (res.request_quit) {
                d.window.request_close();
                break;
            }
        }

        if (needs_redraw && d.overlay_menu.is_open()) {
            platform::OverlayStatus st{};
            st.fps = d.last_fps;
            st.has_fps = d.fps_started && d.last_fps > 0.0;
            st.status_notice = toast;
            if (use_hw_swap) {
                platform::render_overlay_layer_rgba(d.overlay_rgba_scratch, width, height, d.overlay_menu,
                                                    d.live_opts, st);
                int cw = 1, ch = 1, dx = 0, dy = 0, dw = 1, dh = 1;
                if (d.window.get_viewport_rect(width, height, cw, ch, dx, dy, dw, dh)) {
                    (void)ge().hw_backend->present_to_swapchain(
                        kernel().runtime().memory(), d.current_fb->address, d.current_fb->stride,
                        d.current_fb->format, width, height, cw, ch, dx, dy, dw, dh, d.live_opts.filter,
                        d.overlay_rgba_scratch.data(), width, height);
                }
            } else {
                d.overlay_rgba_scratch = d.rgba_scratch;
                platform::render_overlay_rgba(d.overlay_rgba_scratch, width, height, d.overlay_menu,
                                              d.live_opts, st);
                d.window.present_rgba(d.overlay_rgba_scratch, width, height);
            }
            needs_redraw = false;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    d.last_overlay_tab = d.overlay_menu.active_tab();
    d.overlay_menu.close();
    d.window.set_overlay_open(false);
    d.prev_r3_down = d.window.poll_r3_pressed();
    d.input_release_guard = true;
    d.window.set_input_suppressed(true);

    if (ge().hw_backend && ge().hw_backend->ready() && d.live_opts.internal_scale != initial_internal_scale) {
        ge().hw_backend->set_internal_scale(d.live_opts.internal_scale);
    }

    // Restore clean game frame immediately so overlay disappears cleanly.
    if (!d.window.close_requested()) {
        if (use_hw_swap) {
            int cw = 1, ch = 1, dx = 0, dy = 0, dw = 1, dh = 1;
            if (d.window.get_viewport_rect(width, height, cw, ch, dx, dy, dw, dh)) {
                (void)ge().hw_backend->present_to_swapchain(
                    kernel().runtime().memory(), d.current_fb->address, d.current_fb->stride,
                    d.current_fb->format, width, height, cw, ch, dx, dy, dw, dh, d.live_opts.filter);
            }
        } else {
            d.window.present_rgba(d.rgba_scratch, width, height);
        }
    }

    platform::audio_output_set_paused(false);
    d.pacing_started = false;
    d.fps_started = false;
    update_window_title(d, false);
}

void present_current_framebuffer() {
    auto &d = display();
    if (d.options.windowed && d.window.close_requested()) {
        kernel().runtime().stop("Display window closed by user");
        return;
    }
    if (!d.current_fb) return;

    sync_live_options(d);

    ++d.frames_presented;
    const auto present_t0 = std::chrono::steady_clock::now();
    const gpu::FramebufferDesc desc{d.current_fb->address, d.current_fb->stride, d.current_fb->format,
                                    d.width, d.height};
    const bool dumping = !d.options.dump_frame_dir.empty();
    const bool want_overlay_preview =
        !d.options.dump_overlay_preview_path.empty() && !d.overlay_preview_written &&
        (d.options.max_frames == 0u || d.frames_presented == d.options.max_frames);
    const bool hw_ready = ge().hw_backend && ge().hw_backend->ready();
    const bool hw_swap = hw_ready && ge().hw_backend->has_swapchain();
    const bool need_cpu_pixels = (!hw_swap && d.options.windowed) || dumping || want_overlay_preview ||
                                 (d.ge_capture_active && d.ge_capture_file != nullptr);

    if (d.options.windowed && d.window.active() && hw_swap) {
        int cw = 1, ch = 1, dx = 0, dy = 0, dw = 1, dh = 1;
        if (d.window.get_viewport_rect(desc.width, desc.height, cw, ch, dx, dy, dw, dh)) {
            (void)ge().hw_backend->present_to_swapchain(
                kernel().runtime().memory(), desc.address, desc.stride, desc.format,
                desc.width, desc.height, cw, ch, dx, dy, dw, dh, d.live_opts.filter);
        }
        while (d.window.consume_screenshot_request()) {
            save_live_screenshot(d, desc.width, desc.height);
        }
        while (d.window.consume_open_saves_request()) {
            open_live_saves_folder(d);
        }
    }

    std::uint32_t out_w = desc.width;
    std::uint32_t out_h = desc.height;
    if (need_cpu_pixels) {
        const std::uint32_t every = std::max<std::uint32_t>(1u, d.options.dump_every);
        const bool has_dump_range = (d.options.dump_end_frame > 0u &&
                                     d.options.dump_end_frame >= d.options.dump_start_frame);
        const bool in_dump_range = !has_dump_range ||
                                   (d.frames_presented >= d.options.dump_start_frame &&
                                    d.frames_presented <= d.options.dump_end_frame);
        const bool dump_this_frame =
            dumping && in_dump_range &&
            ((!has_dump_range && d.first_non_black_frame == 0u) || (d.frames_presented % every) == 0u);
        if (hw_ready) {
            if (dump_this_frame || want_overlay_preview || (d.ge_capture_active && d.ge_capture_file != nullptr)) {
                (void)ge().hw_backend->readback_framebuffer_rgba(
                    kernel().runtime().memory(), desc.address, desc.stride, desc.format,
                    desc.width, desc.height, d.rgba_scratch, out_w, out_h);
            }
        } else {
            gpu::decode_framebuffer_rgba_into(kernel().runtime().memory(), desc, d.rgba_scratch);
        }
        if (want_overlay_preview && !d.rgba_scratch.empty()) {
            const auto sum = gpu::summarize_rgba(d.rgba_scratch);
            if (d.options.max_frames != 0u || sum.non_black_pixels > 0u) {
                d.overlay_rgba_scratch = d.rgba_scratch;
                platform::OverlayMenu preview_menu;
                preview_menu.open(platform::OverlayTab::Boosts);
                platform::HostOptions preview_opts = d.live_opts;
                // Move cursor onto EXP Multiplier to highlight active selection styling.
                (void)preview_menu.handle_input(platform::OverlayInput::kDown, preview_opts);
                (void)preview_menu.handle_input(platform::OverlayInput::kDown, preview_opts);
                platform::OverlayStatus st{};
                st.fps = 59.9;
                st.has_fps = true;
                if (out_w == desc.width && out_h == desc.height) {
                    platform::render_overlay_rgba(d.overlay_rgba_scratch, out_w, out_h,
                                                  preview_menu, preview_opts, st);
                } else {
                    std::vector<std::uint32_t> layer;
                    platform::render_overlay_layer_rgba(layer, desc.width, desc.height,
                                                        preview_menu, preview_opts, st);
                    for (std::uint32_t y = 0u; y < out_h; ++y) {
                        const std::uint32_t sy = (y * desc.height) / out_h;
                        const std::uint32_t *srow = layer.data() + static_cast<std::size_t>(sy) * desc.width;
                        std::uint32_t *drow = d.overlay_rgba_scratch.data() + static_cast<std::size_t>(y) * out_w;
                        for (std::uint32_t x = 0u; x < out_w; ++x) {
                            const std::uint32_t sx = (x * desc.width) / out_w;
                            const std::uint32_t ov = srow[sx];
                            const std::uint32_t a = (ov >> 24u) & 0xFFu;
                            if (a == 0u) continue;
                            if (a == 255u) {
                                drow[x] = ov;
                                continue;
                            }
                            const std::uint32_t bg = drow[x];
                            const std::uint32_t ia = 255u - a;
                            const std::uint32_t r = ((ov & 0xFFu) * a + (bg & 0xFFu) * ia + 127u) / 255u;
                            const std::uint32_t g = (((ov >> 8u) & 0xFFu) * a + ((bg >> 8u) & 0xFFu) * ia + 127u) / 255u;
                            const std::uint32_t b = (((ov >> 16u) & 0xFFu) * a + ((bg >> 16u) & 0xFFu) * ia + 127u) / 255u;
                            drow[x] = 0xFF000000u | (b << 16u) | (g << 8u) | r;
                        }
                    }
                }
                if (gpu::write_png_rgba(d.options.dump_overlay_preview_path, d.overlay_rgba_scratch,
                                        out_w, out_h)) {
                    d.overlay_preview_written = true;
                    std::cout << "[overlay-preview] wrote "
                              << d.options.dump_overlay_preview_path.string() << " on frame #"
                              << d.frames_presented << "\n";
                }
            }
        }
        if (d.options.windowed && d.window.active() && !hw_swap) {
            d.window.present_rgba(d.rgba_scratch, desc.width, desc.height);
            while (d.window.consume_screenshot_request()) {
                save_live_screenshot(d, desc.width, desc.height);
            }
            while (d.window.consume_open_saves_request()) {
                open_live_saves_folder(d);
            }
        }
        // Only run FNV-1a/pixel summary when dumping frames (skip on live --window frames for speed).
        if (dump_this_frame && !d.rgba_scratch.empty()) {
            const auto sum = gpu::summarize_rgba(d.rgba_scratch);
            if (sum.non_black_pixels > 0u && d.first_non_black_frame == 0u) {
                d.first_non_black_frame = d.frames_presented;
                d.first_non_black_pixels = sum.non_black_pixels;
                std::cout << "[display] first non-black frame #" << d.frames_presented
                          << " non_black_px=" << sum.non_black_pixels
                          << " fb=" << psprecomp::hex32(desc.address)
                          << " fmt=" << desc.format
                          << " size=" << out_w << "x" << out_h
                          << " t=" << kernel().now_us() << "us\n";
            }
            const bool is_first_non_black = (d.frames_presented == d.first_non_black_frame);
            if (is_first_non_black || (d.frames_presented % every) == 0u) {
                char filename[64];
                std::snprintf(filename, sizeof(filename), "frame_%05llu.png",
                              static_cast<unsigned long long>(d.frames_presented));
                const auto path = d.options.dump_frame_dir / filename;
                if (gpu::write_png_rgba(path, d.rgba_scratch, out_w, out_h)) {
                    ++d.frames_dumped;
                    std::cout << "[capture] wrote " << path.string()
                              << " (" << out_w << "x" << out_h << ")"
                              << " non_black_px=" << sum.non_black_pixels
                              << " hash=0x" << std::hex << sum.fnv1a_hash << std::dec << "\n";
                }
            }
        }
    }
    const auto present_t1 = std::chrono::steady_clock::now();

    if (d.ge_capture_active && d.ge_capture_file != nullptr && !d.rgba_scratch.empty()) {
        char fname[48];
        std::snprintf(fname, sizeof(fname), "frame_%02u.png", static_cast<unsigned>(d.ge_capture_index));
        const auto png_path = d.ge_capture_dir / fname;
        (void)gpu::write_png_rgba(png_path, d.rgba_scratch, out_w, out_h);

        const auto &s1 = ge().ctx.stats;
        const auto &s0 = d.ge_capture_ge_prev;
        const auto frame_total_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(present_t1 - d.ge_capture_frame_t0).count());
        const auto present_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(present_t1 - present_t0).count());
        const std::uint64_t tex_us = s1.tex_decode_us - s0.tex_decode_us;
        const std::uint64_t ge_us = d.ge_capture_frame_ge_us;
        const std::uint64_t raster_us = ge_us > tex_us ? ge_us - tex_us : 0u;
        std::fprintf(d.ge_capture_file,
                     "=== FRAME %02u/60 (presented=#%llu fb=%08X/%u/%u) total=%.2fms ge=%.2fms "
                     "(raster=%.2fms tex=%.2fms) present=%.2fms | lists=%llu prims=%llu tris=%llu "
                     "sprites=%llu trxs=%llu px=%llu hits=%llu misses=%llu flushes=%llu cluts=%llu ===\n",
                     static_cast<unsigned>(d.ge_capture_index),
                     static_cast<unsigned long long>(d.frames_presented),
                     desc.address, desc.stride, desc.format,
                     frame_total_us / 1000.0, ge_us / 1000.0, raster_us / 1000.0, tex_us / 1000.0,
                     present_us / 1000.0,
                     static_cast<unsigned long long>(s1.lists_processed - s0.lists_processed),
                     static_cast<unsigned long long>(s1.primitives - s0.primitives),
                     static_cast<unsigned long long>(s1.triangles - s0.triangles),
                     static_cast<unsigned long long>(s1.sprites - s0.sprites),
                     static_cast<unsigned long long>(s1.transfers - s0.transfers),
                     static_cast<unsigned long long>(s1.pixels_written - s0.pixels_written),
                     static_cast<unsigned long long>(s1.tex_cache_hits - s0.tex_cache_hits),
                     static_cast<unsigned long long>(s1.tex_cache_misses - s0.tex_cache_misses),
                     static_cast<unsigned long long>(s1.tex_flushes - s0.tex_flushes),
                     static_cast<unsigned long long>(s1.clut_loads - s0.clut_loads));
        std::fflush(d.ge_capture_file);

        ++d.ge_capture_index;
        d.ge_capture_frame_t0 = std::chrono::steady_clock::now();
        d.ge_capture_frame_ge_us = 0u;
        d.ge_capture_ge_prev = s1;
        if (d.ge_capture_remaining > 0u) --d.ge_capture_remaining;
        if (d.ge_capture_remaining == 0u) {
            finish_ge_capture(d);
        } else if ((d.ge_capture_index % 10u) == 0u) {
            update_window_title(d, d.fps_started && d.last_fps > 0.0);
        }
    }
    if (d.options.windowed && d.window.active()) {
        while (d.window.consume_ge_capture_request()) {
            start_ge_capture(d);
        }
    }

    if (d.options.windowed && d.window.active()) {
        if (!d.fps_started) {
            d.fps_started = true;
            d.fps_window_t0 = present_t1;
            d.last_frame_end = present_t1;
            d.fps_frame_count = 0u;
            d.fps_work_us_sum = 0u;
        } else {
            ++d.fps_frame_count;
            d.fps_work_us_sum += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(present_t1 - d.last_frame_end).count());
            const auto elapsed_us =
                std::chrono::duration_cast<std::chrono::microseconds>(present_t1 - d.fps_window_t0).count();
            if (elapsed_us >= 500'000) {
                d.last_fps = static_cast<double>(d.fps_frame_count) * 1'000'000.0 /
                             static_cast<double>(elapsed_us);
                d.last_avg_ms = static_cast<double>(d.fps_work_us_sum) /
                                (static_cast<double>(d.fps_frame_count) * 1000.0);
                update_window_title(d, true);
                d.fps_window_t0 = present_t1;
                d.fps_frame_count = 0u;
                d.fps_work_us_sum = 0u;
            }
        }
    }
    if (d.options.profile_end_frame > d.options.profile_start_frame) {
        if (d.frames_presented == d.options.profile_start_frame) {
            d.profile_active = true;
            d.profile_t0 = present_t1;
            d.profile_frames = 0u;
            d.profile_ge_us = 0u;
            d.profile_present_us = 0u;
            d.profile_ge_start = ge().ctx.stats;
        } else if (d.profile_active) {
            ++d.profile_frames;
            d.profile_present_us += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(present_t1 - present_t0).count());
            if (d.frames_presented == d.options.profile_end_frame) {
                d.profile_active = false;
                const auto total_us = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(present_t1 - d.profile_t0).count());
                const auto &s1 = ge().ctx.stats;
                const auto &s0 = d.profile_ge_start;
                const double nf = static_cast<double>(std::max<std::uint64_t>(1u, d.profile_frames));
                const std::uint64_t tex_us = s1.tex_decode_us - s0.tex_decode_us;
                const std::uint64_t ge_us = d.profile_ge_us;
                const std::uint64_t raster_us = ge_us > tex_us ? ge_us - tex_us : 0u;
                const std::uint64_t pres_us = d.profile_present_us;
                const std::uint64_t aot_us = total_us > (ge_us + pres_us) ? (total_us - ge_us - pres_us) : 0u;
                std::printf("[profile] frames %llu..%llu (%llu frames): total=%.2f ms/f (%.1f FPS) | "
                            "AOT+HLE=%.2f ms/f | GE_raster=%.2f ms/f | GE_tex=%.2f ms/f | present=%.2f ms/f\n",
                            static_cast<unsigned long long>(d.options.profile_start_frame),
                            static_cast<unsigned long long>(d.options.profile_end_frame),
                            static_cast<unsigned long long>(d.profile_frames),
                            (total_us / 1000.0) / nf, nf / (total_us / 1'000'000.0),
                            (aot_us / 1000.0) / nf, (raster_us / 1000.0) / nf,
                            (tex_us / 1000.0) / nf, (pres_us / 1000.0) / nf);
                std::printf("[profile] GE deltas: lists=%llu prims=%llu tris=%llu sprites=%llu px=%llu | "
                            "tex_hits=%llu tex_misses=%llu tex_flushes=%llu clut_loads=%llu\n",
                            static_cast<unsigned long long>(s1.lists_processed - s0.lists_processed),
                            static_cast<unsigned long long>(s1.primitives - s0.primitives),
                            static_cast<unsigned long long>(s1.triangles - s0.triangles),
                            static_cast<unsigned long long>(s1.sprites - s0.sprites),
                            static_cast<unsigned long long>(s1.pixels_written - s0.pixels_written),
                            static_cast<unsigned long long>(s1.tex_cache_hits - s0.tex_cache_hits),
                            static_cast<unsigned long long>(s1.tex_cache_misses - s0.tex_cache_misses),
                            static_cast<unsigned long long>(s1.tex_flushes - s0.tex_flushes),
                            static_cast<unsigned long long>(s1.clut_loads - s0.clut_loads));
                std::fflush(stdout);
            }
        }
    }

    // Release post-overlay input suppression once all overlay buttons are released.
    if (d.options.windowed && d.window.active()) {
        const bool r3_now = d.window.poll_r3_pressed();
        const bool r3_edge = r3_now && !d.prev_r3_down;
        d.prev_r3_down = r3_now;

        if (d.input_release_guard) {
            if (!r3_now && d.window.poll_overlay_raw_buttons() == platform::OverlayInput::kNone) {
                d.input_release_guard = false;
                d.window.set_input_suppressed(false);
            }
        } else if (r3_edge || d.window.consume_overlay_toggle_request()) {
            run_overlay_modal(d, desc.width, desc.height);
            if (d.window.close_requested()) {
                kernel().runtime().stop("Display window closed by user");
                return;
            }
        }
    }

    // Live Pause loop (F2 / menu) in windowed mode — keeps guest RAM & clock frozen cleanly.
    if (d.options.windowed && d.window.active() && d.live_opts.paused) {
        platform::audio_output_set_paused(true);
        update_window_title(d, d.fps_started && d.last_fps > 0.0);
        while (d.live_opts.paused && !d.window.close_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
            sync_live_options(d);
            while (d.window.consume_screenshot_request()) {
                save_live_screenshot(d, desc.width, desc.height);
            }
            while (d.window.consume_open_saves_request()) {
                open_live_saves_folder(d);
            }
        }
        platform::audio_output_set_paused(false);
        d.pacing_started = false;
        d.fps_started = false;
        if (d.window.close_requested()) {
            kernel().runtime().stop("Display window closed by user");
            return;
        }
        update_window_title(d, false);
    }

    const platform::EmulationSpeed speed =
        d.options.windowed ? d.live_opts.speed : platform::EmulationSpeed::Normal;
    if (d.options.pace_realtime && speed != platform::EmulationSpeed::Uncapped) {
        using Clock = std::chrono::steady_clock;
        const auto now = Clock::now();
        const std::uint64_t now_virt = kernel().now_us();
        const std::uint64_t speed_div = (speed == platform::EmulationSpeed::Fast4x)   ? 4u
                                        : (speed == platform::EmulationSpeed::Fast2x) ? 2u
                                                                                      : 1u;
        if (!d.pacing_started) {
            d.pacing_started = true;
            d.pace_real_base = now;
            d.pace_virtual_base = now_virt;
        } else {
            const std::uint64_t scaled_us = (now_virt - d.pace_virtual_base) / speed_div;
            const auto target = d.pace_real_base + std::chrono::microseconds(scaled_us);
            if (now > target + std::chrono::milliseconds(50)) {
                // Re-anchor after a load stall or slow frame so we never burst fast-forward.
                d.pace_real_base = now;
                d.pace_virtual_base = now_virt;
            } else if (target > now) {
                const auto remaining = target - now;
                if (remaining > std::chrono::microseconds(2000)) {
                    std::this_thread::sleep_for(remaining - std::chrono::microseconds(1500));
                }
                while (Clock::now() < target) {
                    std::this_thread::yield();
                }
            }
        }
    } else if (speed == platform::EmulationSpeed::Uncapped) {
        d.pacing_started = false;
    }
    if (d.fps_started) d.last_frame_end = std::chrono::steady_clock::now();

    if (d.options.max_frames != 0u && d.frames_presented >= d.options.max_frames) {
        kernel().runtime().stop("Reached --max-frames limit (" + std::to_string(d.frames_presented) + ")");
    }
}

void run_ge_record(Runtime &rt, std::uint32_t list_id, GeListRecord &rec) {
    const auto cb_sink = [list_id, cb_id = rec.callback_id](bool is_finish, std::uint32_t token) {
        if (cb_id < 0 || static_cast<std::size_t>(cb_id) >= ge().callbacks.size()) return;
        const auto &slot = ge().callbacks[static_cast<std::size_t>(cb_id)];
        if (!slot) return;
        const std::uint32_t fn = is_finish ? slot->finish : slot->signal;
        if (fn == 0u) return;
        InterruptCall call{};
        call.function = fn;
        call.arguments = {token, is_finish ? slot->finish_arg : slot->signal_arg, list_id, 0u};
        call.gp = slot->gp;
        kernel().queue_interrupt(std::move(call));
    };

    static const std::uint64_t trace_frame = []() noexcept -> std::uint64_t {
        if (const char *env = std::getenv("FF4_TRACE_GE_FRAME"); env != nullptr && env[0] != '\0') {
            return std::strtoull(env, nullptr, 10);
        }
        return 0u;
    }();
    auto &d = display();
    if (d.ge_capture_active && d.ge_capture_file != nullptr) {
        ge().ctx.trace_commands = true;
        ge().ctx.trace_stream = d.ge_capture_file;
    } else {
        ge().ctx.trace_commands = (trace_frame != 0u && d.frames_presented + 1u == trace_frame);
        ge().ctx.trace_stream = nullptr;
    }

    const bool timing_ge = d.profile_active || d.ge_capture_active;
    const auto ge_t0 = timing_ge ? std::chrono::steady_clock::now()
                                 : std::chrono::steady_clock::time_point{};
    if (!gpu::execute_ge_list(rt.memory(), ge().ctx, rec.exec, rec.stall, cb_sink)) {
        rt.stop(rec.exec.error);
    }
    if (timing_ge) {
        const auto ge_t1 = std::chrono::steady_clock::now();
        const auto dt_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(ge_t1 - ge_t0).count());
        if (d.profile_active) d.profile_ge_us += dt_us;
        if (d.ge_capture_active) d.ge_capture_frame_ge_us += dt_us;
    }
}

} // namespace

MediaSummary media_summary() noexcept {
    const auto &d = display();
    const auto &s = ge().ctx.stats;
    return MediaSummary{
        d.frames_presented, d.frames_dumped, d.first_non_black_frame, d.first_non_black_pixels,
        s.lists_processed,  s.primitives,    s.sprites,               s.triangles,
        s.transfers,        s.pixels_written,
    };
}

void notify_ge_cpu_vram_write(std::uint32_t addr) noexcept {
    if (ge().hw_backend && ge().hw_backend->ready()) {
        ge().hw_backend->notify_cpu_vram_write(addr);
    }
}

void shutdown_media() {
    finish_ge_capture(display());
    platform::audio_output_set_fast_forward(false);
#if defined(_WIN32)
    if (display().timer_period_active) {
        timeEndPeriod(1u);
        display().timer_period_active = false;
    }
#endif
    display().window.set_external_repaint_callback(nullptr);
    ge().ctx.hw_backend = nullptr;
    if (ge().hw_backend) {
        ge().hw_backend->shutdown();
        ge().hw_backend.reset();
    }
    display().window.shutdown();
}

void register_media(HleRegistrar &hle, const MediaOptions &options) {
    ctrl() = CtrlState{};
    shutdown_media();
    display().mode = 0u;
    display().width = 480u;
    display().height = 272u;
    display().current_fb.reset();
    display().pending_fb.reset();
    display().options = options;
    display().frames_presented = 0u;
    display().frames_dumped = 0u;
    display().first_non_black_frame = 0u;
    display().first_non_black_pixels = 0u;
    display().overlay_preview_written = false;
    display().prev_r3_down = false;
    display().input_release_guard = false;
    display().overlay_menu.close();
    display().pacing_started = false;
    display().fps_started = false;
    display().profile_active = false;
    ge() = GeState{};

#if defined(_WIN32)
    if (options.pace_realtime && !display().timer_period_active) {
        if (timeBeginPeriod(1u) == TIMERR_NOERROR) display().timer_period_active = true;
    }
#endif

    platform::HostOptions init_opts{};
    if (options.windowed && !options.options_ini_path.empty()) {
        (void)platform::load_host_options_with_fallback(options.options_ini_path, init_opts);
    }
    if (options.window_scale_set) init_opts.scale = platform::clamp_window_scale(options.window_scale);
    if (options.internal_scale_set) init_opts.internal_scale = platform::clamp_internal_scale(options.internal_scale);
    if (options.filter_set) {
        init_opts.filter = options.filter;
    }
    if (options.volume_set) {
        init_opts.volume = platform::clamp_volume(options.volume);
        init_opts.muted = false;
    }
    if (options.no_encounters) init_opts.random_encounters = false;
    if (options.exp_mult_set) init_opts.exp_multiplier = options.exp_mult;
    if (options.gil_mult_set) init_opts.gil_multiplier = options.gil_mult;
    init_opts.paused = false;
    init_opts.sanitize();

    display().live_opts = init_opts;
    qol::reset_gameplay_boost_stats();
    qol::set_gameplay_boosts_from_options(init_opts);

    if (options.windowed) {
        platform::audio_output_set_volume(init_opts.volume);
        platform::audio_output_set_muted(init_opts.muted);
        platform::audio_output_set_fast_forward(init_opts.speed != platform::EmulationSpeed::Normal);
        if (!display().window.start(init_opts, "Lunarian", true)) {
            std::cerr << "[display] warning: failed to create Win32 display window\n";
        } else {
            display().window.set_ge_capture_enabled(options.enable_ge_capture);
            void *hwnd = display().window.native_hwnd();
            int cw = 960, ch = 544, dx = 0, dy = 0, dw = 960, dh = 544;
            (void)display().window.get_viewport_rect(480u, 272u, cw, ch, dx, dy, dw, dh);
            auto hw = std::make_unique<gpu::D3D11GeBackend>();
            if (hwnd != nullptr && hw->init(hwnd, cw, ch, init_opts.internal_scale)) {
                ge().hw_backend = std::move(hw);
                ge().ctx.hw_backend = ge().hw_backend.get();
                display().window.set_external_repaint_callback(
                    [](int c_w, int c_h, int d_x, int d_y, int d_w, int d_h, platform::ScaleFilter flt) -> bool {
                        return ge().hw_backend && ge().hw_backend->re_present_last(c_w, c_h, d_x, d_y, d_w, d_h, flt);
                    });
            }
        }
        display().live_opts_version = display().window.options_version();
    } else {
        display().live_opts_version = 0u;
        if (options.internal_scale_set) {
            auto hw = std::make_unique<gpu::D3D11GeBackend>();
            if (hw->init(nullptr, 0, 0, init_opts.internal_scale)) {
                ge().hw_backend = std::move(hw);
                ge().ctx.hw_backend = ge().hw_backend.get();
            }
        }
    }

    kernel().add_vblank_hook([]() {
        auto &d = display();
        if (d.pending_fb) {
            d.current_fb = d.pending_fb;
            d.pending_fb.reset();
        }
        present_current_framebuffer();
    });

    ctrl().clock_armed = true;
    schedule_next_ctrl_sample();

    // -----------------------------------------------------------------------
    // sceCtrl
    hle.add("sceCtrl", 0x1F4011E6u, "sceCtrlSetSamplingMode", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t value = arg(ctx, 0);
        if (value > 1u) {
            kernel().finish(ctx, 0x80000107u);
            return;
        }
        const std::uint32_t prev = ctrl().mode;
        ctrl().mode = value;
        kernel().finish(ctx, prev);
    });
    hle.add("sceCtrl", 0x6A2774F3u, "sceCtrlSetSamplingCycle", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t value = arg(ctx, 0);
        if ((value != 0u && value < 5555u) || value > 20000u) {
            kernel().finish(ctx, 0x800001FEu);
            return;
        }
        if (value != 0u) {
            rt.stop("Controller non-zero periodic sampling cycle unsupported: " + std::to_string(value));
            return;
        }
        const std::uint32_t prev = ctrl().cycle;
        ctrl().cycle = value;
        kernel().finish(ctx, prev);
    });
    hle.add("sceCtrl", 0xA7144800u, "sceCtrlSetIdleCancelThreshold", [](Runtime &, AllegrexContext &ctx) {
        const auto reset = static_cast<std::int32_t>(arg(ctx, 0));
        const auto back = static_cast<std::int32_t>(arg(ctx, 1));
        if (reset < -1 || reset > 128 || back < -1 || back > 128) {
            kernel().finish(ctx, 0x800001FEu);
            return;
        }
        ctrl().idle_reset = reset;
        ctrl().idle_back = back;
        kernel().finish(ctx, 0u);
    });

    const auto ctrl_read = [](bool peek) {
        return [peek](Runtime &rt, AllegrexContext &ctx) {
            const std::uint32_t dst = arg(ctx, 0);
            const std::uint32_t count = arg(ctx, 1);
            if (count == 0u || count > 64u || (dst & 3u) != 0u ||
                !rt.memory().contains(dst, static_cast<std::size_t>(count) * 16u)) {
                rt.stop("Invalid sceCtrlRead/Peek destination or count");
                return;
            }
            auto &c = ctrl();
            if (peek) {
                const std::uint32_t avail = static_cast<std::uint32_t>(
                    std::min<std::size_t>(count, std::max<std::size_t>(1u, c.ring.size())));
                for (std::uint32_t i = 0; i < avail; ++i) {
                    const CtrlSample sample = c.ring.empty()
                        ? CtrlSample{static_cast<std::uint32_t>(kernel().now_us()), 0u, 0x80u, 0x80u}
                        : c.ring[c.ring.size() - avail + i];
                    write_ctrl_sample(rt.memory(), dst + i * 16u, sample);
                }
                kernel().finish(ctx, avail);
                return;
            }
            if (c.unread == 0u) {
                WaitState wait{};
                wait.type = WaitType::Controller;
                wait.out_address = dst;
                wait.value = count;
                kernel().block(ctx, wait, 1u);
                return;
            }
            const std::uint32_t take = static_cast<std::uint32_t>(std::min<std::size_t>(count, c.unread));
            const std::size_t start = c.ring.size() - c.unread;
            for (std::uint32_t i = 0; i < take; ++i)
                write_ctrl_sample(rt.memory(), dst + i * 16u, c.ring[start + i]);
            c.unread -= take;
            kernel().finish(ctx, take);
        };
    };
    hle.add("sceCtrl", 0x1F803938u, "sceCtrlReadBufferPositive", ctrl_read(false));
    hle.add("sceCtrl", 0x3A622550u, "sceCtrlPeekBufferPositive", ctrl_read(true));

    // -----------------------------------------------------------------------
    // sceDisplay
    hle.add("sceDisplay", 0x0E20F177u, "sceDisplaySetMode", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t mode = arg(ctx, 0);
        const std::uint32_t width = arg(ctx, 1);
        const std::uint32_t height = arg(ctx, 2);
        if (mode != 0u || width != 480u || height != 272u) {
            rt.stop("Unsupported sceDisplaySetMode(" + std::to_string(mode) + ", " +
                    std::to_string(width) + ", " + std::to_string(height) + ")");
            return;
        }
        display().mode = mode;
        display().width = width;
        display().height = height;
        WaitState wait{};
        wait.type = WaitType::VBlank;
        kernel().block(ctx, wait, 0u);
    });
    hle.add("sceDisplay", 0x289D82FEu, "sceDisplaySetFrameBuf", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t address = arg(ctx, 0);
        const std::uint32_t stride = arg(ctx, 1);
        const std::uint32_t format = arg(ctx, 2);
        const std::uint32_t sync = arg(ctx, 3);
        if (address == 0u) {
            display().pending_fb.reset();
            display().current_fb.reset();
            kernel().finish(ctx, 0u);
            return;
        }
        if ((address & 15u) != 0u || stride < display().width || (stride & 63u) != 0u || format > 3u ||
            sync > 1u) {
            rt.stop("Unsupported sceDisplaySetFrameBuf parameters");
            return;
        }
        const DisplayFramebuffer fb{address, stride, format};
        if (sync == 0u) {
            display().current_fb = fb;
            display().pending_fb.reset();
        } else {
            display().pending_fb = fb;
        }
        kernel().finish(ctx, 0u);
    });
    hle.add("sceDisplay", 0xEEDA2E54u, "sceDisplayGetFrameBuf", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t addr_ptr = arg(ctx, 0);
        const std::uint32_t stride_ptr = arg(ctx, 1);
        const std::uint32_t fmt_ptr = arg(ctx, 2);
        const auto fb = display().current_fb.value_or(DisplayFramebuffer{0u, 0u, 0u});
        if (addr_ptr != 0u) rt.memory().store32(addr_ptr, fb.address);
        if (stride_ptr != 0u) rt.memory().store32(stride_ptr, fb.stride);
        if (fmt_ptr != 0u) rt.memory().store32(fmt_ptr, fb.format);
        kernel().finish(ctx, 0u);
    });
    hle.add("sceDisplay", 0x46F186C3u, "sceDisplayWaitVblankStartCB", [](Runtime &, AllegrexContext &ctx) {
        (void)kernel().deliver_callbacks();
        WaitState wait{};
        wait.type = WaitType::VBlank;
        wait.callbacks = true;
        kernel().block(ctx, wait, 0u);
    });
    hle.add("sceDisplay", 0x77ED8B3Au, "sceDisplayWaitVblankStartMultiCB", [](Runtime &, AllegrexContext &ctx) {
        (void)kernel().deliver_callbacks();
        const std::uint32_t vblanks = std::max<std::uint32_t>(1u, arg(ctx, 0));
        if (vblanks == 1u) {
            WaitState wait{};
            wait.type = WaitType::VBlank;
            wait.callbacks = true;
            kernel().block(ctx, wait, 0u);
            return;
        }
        std::uint64_t target = kernel().now_us();
        for (std::uint32_t i = 0; i < vblanks; ++i) target = Kernel::next_vblank_deadline(target);
        WaitState wait{};
        wait.type = WaitType::Delay;
        wait.deadline_us = target;
        wait.callbacks = true;
        kernel().block(ctx, wait, 0u);
    });
    hle.add("sceDisplay", 0x210EAB3Au, "sceDisplayGetAccumulatedHcount", [](Runtime &, AllegrexContext &ctx) {
        const std::uint64_t hcount = (kernel().now_us() * 286ull * 3ull) / 50050ull;
        kernel().finish(ctx, static_cast<std::uint32_t>(hcount));
    });

    // -----------------------------------------------------------------------
    // sceGe_user (software-to-VRAM processor & rasterizer)
    hle.add("sceGe_user", 0xE47E40E4u, "sceGeEdramGetAddr", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, psprecomp::GuestMemory::kVramPhysicalBase);
    });
    hle.add("sceGe_user", 0xA4FC06A4u, "sceGeSetCallback", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t addr = arg(ctx, 0);
        if (addr == 0u || (addr & 3u) != 0u || !rt.memory().contains(addr, 16u)) {
            rt.stop("Invalid sceGeSetCallback descriptor address");
            return;
        }
        const GeCallbackDescriptor desc{
            rt.memory().load32(addr + 0u),
            rt.memory().load32(addr + 4u),
            rt.memory().load32(addr + 8u),
            rt.memory().load32(addr + 12u),
            ctx.gpr[28],
        };
        auto &slots = ge().callbacks;
        std::size_t slot = 0u;
        while (slot < slots.size() && slots[slot].has_value()) ++slot;
        if (slot == slots.size()) {
            kernel().finish(ctx, error::kNoMemory);
            return;
        }
        slots[slot] = desc;
        kernel().finish(ctx, static_cast<std::uint32_t>(slot));
    });
    hle.add("sceGe_user", 0x05DB22CEu, "sceGeUnsetCallback", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t slot = arg(ctx, 0);
        if (slot < ge().callbacks.size()) ge().callbacks[slot].reset();
        kernel().finish(ctx, 0u);
    });

    const auto enqueue_list = [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t start = arg(ctx, 0) & 0x0FFFFFFFu;
        const std::uint32_t stall = arg(ctx, 1) & 0x0FFFFFFFu;
        const std::int32_t cb_id = static_cast<std::int32_t>(arg(ctx, 2));
        if (start == 0u || (start & 3u) != 0u || !rt.memory().contains(start, 4u)) {
            rt.stop("Invalid sceGeListEnQueue list address " + psprecomp::hex32(arg(ctx, 0)));
            return;
        }
        const std::uint32_t id = ge().next_list_id++;
        GeListRecord rec{};
        rec.start = start;
        rec.stall = stall;
        rec.callback_id = cb_id;
        rec.exec.next_pc = start;
        auto [it, ok] = ge().lists.emplace(id, std::move(rec));
        (void)ok;
        if (stall == 0u || stall != start) {
            run_ge_record(rt, id, it->second);
            if (rt.stopped()) return;
        }
        kernel().finish(ctx, id);
    };
    hle.add("sceGe_user", 0xAB49E76Au, "sceGeListEnQueue", enqueue_list);
    hle.add("sceGe_user", 0x1C0D95A6u, "sceGeListEnQueueHead", enqueue_list);
    hle.add("sceGe_user", 0xE0D68148u, "sceGeListUpdateStallAddr", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t id = arg(ctx, 0);
        const std::uint32_t stall = arg(ctx, 1) & 0x0FFFFFFFu;
        auto found = ge().lists.find(id);
        if (found == ge().lists.end()) {
            rt.stop("sceGeListUpdateStallAddr unknown list id=" + psprecomp::hex32(id));
            return;
        }
        found->second.stall = stall;
        if (!found->second.exec.finished) {
            run_ge_record(rt, id, found->second);
            if (rt.stopped()) return;
        }
        kernel().finish(ctx, 0u);
    });
    hle.add("sceGe_user", 0x03444EB4u, "sceGeListSync", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t id = arg(ctx, 0);
        const std::uint32_t mode = arg(ctx, 1);
        auto found = ge().lists.find(id);
        if (found == ge().lists.end()) {
            rt.stop("sceGeListSync unknown list id=" + psprecomp::hex32(id));
            return;
        }
        if (mode > 1u) {
            rt.stop("sceGeListSync unsupported mode=" + std::to_string(mode));
            return;
        }
        if (!found->second.exec.finished) {
            kernel().finish(ctx, mode == 1u ? 3u : 0u);
            return;
        }
        kernel().finish(ctx, 0u);
    });
    hle.add("sceGe_user", 0xB287BD61u, "sceGeDrawSync", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t mode = arg(ctx, 0);
        if (mode > 1u) {
            rt.stop("sceGeDrawSync unsupported mode=" + std::to_string(mode));
            return;
        }
        for (auto &[id, rec] : ge().lists) {
            (void)id;
            if (!rec.exec.finished && mode == 1u) {
                kernel().finish(ctx, 1u);
                return;
            }
            if (mode == 0u && rec.exec.finished) rec.retired = true;
        }
        // Prune retired lists so long sessions don't grow the list map unboundedly.
        if (mode == 0u && ge().lists.size() > 64u) {
            for (auto it = ge().lists.begin(); it != ge().lists.end();) {
                if (it->second.retired) it = ge().lists.erase(it);
                else ++it;
            }
        }
        kernel().finish(ctx, 0u);
    });
}

} // namespace ff4_runner
