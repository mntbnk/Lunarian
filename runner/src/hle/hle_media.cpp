// sceCtrl, sceDisplay, and Phase B software-VRAM sceGe_user HLE bindings
// for the standalone FF4 runner.
#include "hle_common.hpp"
#include "gpu/framebuffer_capture.hpp"
#include "gpu/ge_processor.hpp"
#include "platform/display_window.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <deque>
#include <iostream>
#include <map>
#include <optional>
#include <thread>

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
    std::uint64_t frames_presented{};
    std::uint64_t frames_dumped{};
    std::uint64_t first_non_black_frame{};
    std::uint32_t first_non_black_pixels{};
    bool pacing_started{false};
    std::chrono::steady_clock::time_point pace_real_base{};
    std::uint64_t pace_virtual_base{};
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

void present_current_framebuffer() {
    auto &d = display();
    if (d.options.windowed && d.window.close_requested()) {
        kernel().runtime().stop("Display window closed by user");
        return;
    }
    if (!d.current_fb) return;

    ++d.frames_presented;
    const gpu::FramebufferDesc desc{d.current_fb->address, d.current_fb->stride, d.current_fb->format,
                                    d.width, d.height};
    const bool need_pixels = d.options.windowed || !d.options.dump_frame_dir.empty();
    if (need_pixels) {
        const auto rgba = gpu::decode_framebuffer_rgba(kernel().runtime().memory(), desc);
        const auto sum = gpu::summarize_rgba(rgba);
        if (sum.non_black_pixels > 0u && d.first_non_black_frame == 0u) {
            d.first_non_black_frame = d.frames_presented;
            d.first_non_black_pixels = sum.non_black_pixels;
            std::cout << "[display] first non-black frame #" << d.frames_presented
                      << " non_black_px=" << sum.non_black_pixels
                      << " fb=" << psprecomp::hex32(desc.address)
                      << " fmt=" << desc.format
                      << " t=" << kernel().now_us() << "us\n";
        }
        if (d.options.windowed && d.window.active()) {
            d.window.present_rgba(rgba, desc.width, desc.height);
        }
        if (!d.options.dump_frame_dir.empty()) {
            const std::uint32_t every = std::max<std::uint32_t>(1u, d.options.dump_every);
            const bool is_first_non_black = (d.frames_presented == d.first_non_black_frame);
            if (is_first_non_black || (d.frames_presented % every) == 0u) {
                char filename[64];
                std::snprintf(filename, sizeof(filename), "frame_%05llu.png",
                              static_cast<unsigned long long>(d.frames_presented));
                const auto path = d.options.dump_frame_dir / filename;
                if (gpu::write_png_rgba(path, rgba, desc.width, desc.height)) {
                    ++d.frames_dumped;
                    std::cout << "[capture] wrote " << path.string()
                              << " non_black_px=" << sum.non_black_pixels
                              << " hash=0x" << std::hex << sum.fnv1a_hash << std::dec << "\n";
                }
            }
        }
    }

    if (d.options.pace_realtime) {
        using Clock = std::chrono::steady_clock;
        const auto now = Clock::now();
        if (!d.pacing_started) {
            d.pacing_started = true;
            d.pace_real_base = now;
            d.pace_virtual_base = kernel().now_us();
        } else {
            const auto target = d.pace_real_base +
                                std::chrono::microseconds(kernel().now_us() - d.pace_virtual_base);
            if (target > now) std::this_thread::sleep_until(target);
        }
    }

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

    if (!gpu::execute_ge_list(rt.memory(), ge().ctx, rec.exec, rec.stall, cb_sink)) {
        rt.stop(rec.exec.error);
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

void shutdown_media() { display().window.shutdown(); }

void register_media(HleRegistrar &hle, const MediaOptions &options) {
    ctrl() = CtrlState{};
    display().window.shutdown();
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
    display().pacing_started = false;
    ge() = GeState{};

    if (options.windowed) {
        if (!display().window.start(options.window_scale)) {
            std::cerr << "[display] warning: failed to create Win32 display window\n";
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
    // sceGe_user (Phase B software-to-VRAM processor & rasterizer)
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
