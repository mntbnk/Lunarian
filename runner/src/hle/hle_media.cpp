// sceCtrl, sceDisplay, and state-only sceGe_user HLE bindings for Phase A
// of the standalone FF4 runner. Fail-closed on GE draw/transfer commands
// until Phase B adds a renderer.
#include "hle_common.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <map>
#include <optional>

namespace ff4_runner {
namespace {

// ---------------------------------------------------------------------------
// sceCtrl (neutral samples paced at VBlank + 818 us)

struct CtrlSample {
    std::uint32_t timestamp{};
    std::uint32_t buttons{};
    std::uint8_t lx{0x80u};
    std::uint8_t ly{0x80u};
};

struct CtrlState {
    std::uint32_t mode{0u};  // 0 = digital, 1 = analog
    std::uint32_t cycle{0u};
    std::int32_t idle_reset{-1};
    std::int32_t idle_back{-1};
    std::deque<CtrlSample> ring;
    std::size_t unread{0u};
    bool clock_armed{false};
};

CtrlState &ctrl() {
    static CtrlState state;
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
    sample.buttons = 0u;
    sample.lx = 0x80u;
    sample.ly = 0x80u;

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

// ---------------------------------------------------------------------------
// sceDisplay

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
};

DisplayState &display() {
    static DisplayState state;
    return state;
}

// ---------------------------------------------------------------------------
// State-only sceGe_user (reusing FF4's verified register/matrix model,
// fail-closed on draw/control/transfer commands until Phase B renderer)

struct GeCallbackDescriptor {
    std::uint32_t signal{};
    std::uint32_t signal_arg{};
    std::uint32_t finish{};
    std::uint32_t finish_arg{};
    std::uint32_t gp{};
};

template <unsigned Size>
struct GeMatrix {
    std::optional<unsigned> cursor;
    std::array<std::optional<std::uint32_t>, Size> bits{};
};

struct GeRegisters {
    std::array<std::optional<std::uint32_t>, 256> commands{};
    GeMatrix<96> bone;
    GeMatrix<12> world;
    GeMatrix<12> view;
    GeMatrix<12> texture;
    GeMatrix<16> projection;
    std::uint32_t vertex{};
    std::uint32_t index{};
    std::uint32_t offset{};
    unsigned texture_flushes{};
    unsigned texture_syncs{};
    unsigned empty_palette_loads{};

    GeRegisters() { commands[0x10] = 0x10000000u; }
};

struct GeList {
    std::uint32_t start{};
    std::uint32_t next_pc{};
    std::uint32_t stall{};
    std::int32_t callback_id{-1};
    unsigned words{};
    bool finish{};
    bool completed{};
    bool retired{};
};

struct GeState {
    GeRegisters registers;
    std::array<std::optional<GeCallbackDescriptor>, 16> callbacks{};
    std::map<std::uint32_t, GeList> lists;
    std::uint32_t next_list_id{0x35000000u};
};

GeState &ge() {
    static GeState state;
    return state;
}

bool ge_plain_register(unsigned command) noexcept {
    return command == 0x12u || (command >= 0x15u && command <= 0x28u) ||
           (command >= 0x2Cu && command <= 0x33u) || (command >= 0x36u && command <= 0x38u) ||
           (command >= 0x42u && command <= 0x4Du) || command == 0x50u || command == 0x51u ||
           (command >= 0x53u && command <= 0x58u) || (command >= 0x5Bu && command <= 0xB5u) ||
           (command >= 0xB8u && command <= 0xC3u) || (command >= 0xC5u && command <= 0xCAu) ||
           (command >= 0xCDu && command <= 0xD0u) || (command >= 0xD2u && command <= 0xE9u) ||
           command == 0xEBu || command == 0xECu || command == 0xEEu;
}

template <unsigned Size>
bool ge_matrix_write(GeMatrix<Size> &matrix, GeRegisters &regs, unsigned command,
                     unsigned number_cmd, unsigned data) {
    if (command == number_cmd) {
        matrix.cursor = data & (Size == 96u ? 0x7Fu : 0xFu);
        regs.commands[command] = (command << 24u) | *matrix.cursor;
        return true;
    }
    if (!matrix.cursor || *matrix.cursor >= Size) return false;
    matrix.bits[*matrix.cursor] = data << 8u;
    ++(*matrix.cursor);
    regs.commands[number_cmd] = (number_cmd << 24u) | *matrix.cursor;
    regs.commands[command] = command << 24u;
    return true;
}

// Processes a GE command list starting at list.next_pc up to exclusive_stall (if set)
// or FINISH+END. Stops fail-closed on draw/transfer/control commands.
bool process_ge_list(Runtime &rt, GeList &list, std::uint32_t list_id, std::string &error) {
    const auto &memory = rt.memory();
    auto candidate = ge().registers;
    std::uint32_t pc = list.next_pc;
    const std::uint32_t stall = list.stall;
    bool saw_finish = list.finish;
    std::uint32_t finish_token = 0u;
    unsigned processed_words = 0u;

    for (unsigned step = 0; step < 65536u; ++step) {
        if (stall != 0u && (pc & 0x0FFFFFFFu) == (stall & 0x0FFFFFFFu)) {
            ge().registers = std::move(candidate);
            list.next_pc = pc;
            list.words += processed_words;
            list.finish = saw_finish;
            return true;
        }
        if ((pc & 3u) != 0u || !memory.contains(pc, 4u)) {
            error = "GE list PC out of bounds: " + psprecomp::hex32(pc);
            return false;
        }
        const std::uint32_t word = memory.load32(pc);
        const unsigned command = word >> 24u;
        const unsigned data = word & 0x00FFFFFFu;
        pc += 4u;
        ++processed_words;

        candidate.commands[command] = word;
        if (ge_plain_register(command)) continue;

        switch (command) {
        case 0x00u:
        case 0xFFu:
            break;
        case 0x10u: // BASE
            break;
        case 0x13u: // OFFSET_ADDR
            candidate.offset = data << 8u;
            break;
        case 0x01u: // VADDR
        case 0x02u: { // IADDR
            if (!candidate.commands[0x10u]) {
                error = "GE VADDR/IADDR requires BASE";
                return false;
            }
            const std::uint32_t value =
                (((((*candidate.commands[0x10u]) & 0xF0000u) << 8u) | data) + candidate.offset) & 0x0FFFFFFFu;
            (command == 0x01u ? candidate.vertex : candidate.index) = value;
            break;
        }
        case 0x2Au:
        case 0x2Bu:
            if (!ge_matrix_write(candidate.bone, candidate, command, 0x2Au, data)) {
                error = "GE bone matrix index out of range";
                return false;
            }
            break;
        case 0x3Au:
        case 0x3Bu:
            if (!ge_matrix_write(candidate.world, candidate, command, 0x3Au, data)) {
                error = "GE world matrix index out of range";
                return false;
            }
            break;
        case 0x3Cu:
        case 0x3Du:
            if (!ge_matrix_write(candidate.view, candidate, command, 0x3Cu, data)) {
                error = "GE view matrix index out of range";
                return false;
            }
            break;
        case 0x3Eu:
        case 0x3Fu:
            if (!ge_matrix_write(candidate.projection, candidate, command, 0x3Eu, data)) {
                error = "GE projection matrix index out of range";
                return false;
            }
            break;
        case 0x40u:
        case 0x41u:
            if (!ge_matrix_write(candidate.texture, candidate, command, 0x40u, data)) {
                error = "GE texture matrix index out of range";
                return false;
            }
            break;
        case 0xC4u: // CLOAD
            if (data != 0u) {
                error = "GE nonempty CLOAD requires Phase B renderer (cmd=" + psprecomp::hex32(word) +
                        " at " + psprecomp::hex32(pc - 4u) + ")";
                return false;
            }
            ++candidate.empty_palette_loads;
            break;
        case 0xCBu: // TEXFLUSH
            ++candidate.texture_flushes;
            break;
        case 0xCCu: // TEXSYNC
            ++candidate.texture_syncs;
            break;
        case 0x0Fu: // FINISH
            saw_finish = true;
            finish_token = data & 0xFFFFu;
            break;
        case 0x0Cu: { // END
            ge().registers = std::move(candidate);
            list.next_pc = pc;
            list.words += processed_words;
            list.finish = saw_finish;
            list.completed = true;
            rt.memory().memory_barrier();
            if (saw_finish && list.callback_id >= 0 &&
                static_cast<std::size_t>(list.callback_id) < ge().callbacks.size() &&
                ge().callbacks[static_cast<std::size_t>(list.callback_id)].has_value()) {
                const auto desc = *ge().callbacks[static_cast<std::size_t>(list.callback_id)];
                if (desc.finish != 0u) {
                    InterruptCall call{};
                    call.function = desc.finish;
                    call.arguments = {finish_token, desc.finish_arg, list_id, 0u};
                    call.gp = desc.gp;
                    kernel().queue_interrupt(std::move(call));
                }
            }
            return true;
        }
        default:
            error = "GE draw/control/transfer command requires Phase B renderer: cmd=" +
                    psprecomp::hex32(word) + " at " + psprecomp::hex32(pc - 4u);
            if (std::getenv("FF4_DUMP_GE_STOP") != nullptr) {
                std::cerr << "[ge-dump] list_start=" << psprecomp::hex32(list.start)
                          << " stop_pc=" << psprecomp::hex32(pc - 4u)
                          << " base=" << psprecomp::hex32(candidate.commands[0x10u].value_or(0u))
                          << " offset=" << psprecomp::hex32(candidate.offset) << "\n";
                for (std::uint32_t i = 0; i < 16u; ++i) {
                    const std::uint32_t addr = list.start + i * 4u;
                    if (!memory.contains(addr, 4u)) break;
                    std::cerr << "  [" << psprecomp::hex32(addr) << "] " << psprecomp::hex32(memory.load32(addr)) << "\n";
                }
                if (command == 0x08u || command == 0x0Au) {
                    const std::uint32_t base = candidate.commands[0x10u].value_or(0u);
                    const std::uint32_t target = (((base & 0x000F0000u) << 8u) | data) + candidate.offset;
                    std::cerr << "[ge-dump] jump/call target=" << psprecomp::hex32(target) << "\n";
                    for (std::uint32_t i = 0; i < 48u; ++i) {
                        const std::uint32_t addr = target + i * 4u;
                        if (!memory.contains(addr, 4u)) break;
                        const std::uint32_t w = memory.load32(addr);
                        std::cerr << "  [" << psprecomp::hex32(addr) << "] " << psprecomp::hex32(w) << "\n";
                        if ((w >> 24u) == 0x0Cu) break;
                    }
                }
            }
            return false;
        }
    }
    error = "GE command list exceeded per-submission word budget";
    return false;
}

} // namespace

void register_media(HleRegistrar &hle) {
    ctrl() = CtrlState{};
    display() = DisplayState{};
    ge() = GeState{};

    // Latch deferred framebuffer on every VBlank.
    kernel().add_vblank_hook([]() {
        auto &d = display();
        if (d.pending_fb) {
            d.current_fb = d.pending_fb;
            d.pending_fb.reset();
        }
    });

    // Arm the controller sampling clock (first tick at first VBlank + 818 us).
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
        // PSP has 286 scanlines per vertical refresh (~58.33 us/scanline).
        const std::uint64_t hcount = (kernel().now_us() * 286ull * 3ull) / 50050ull;
        kernel().finish(ctx, static_cast<std::uint32_t>(hcount));
    });

    // -----------------------------------------------------------------------
    // sceGe_user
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
        GeList list{};
        list.start = start;
        list.next_pc = start;
        list.stall = stall;
        list.callback_id = cb_id;
        auto [it, inserted] = ge().lists.emplace(id, list);
        (void)inserted;
        if (stall == 0u || stall != start) {
            std::string error;
            if (!process_ge_list(rt, it->second, id, error)) {
                rt.stop(error);
                return;
            }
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
        if (!found->second.completed) {
            std::string error;
            if (!process_ge_list(rt, found->second, id, error)) {
                rt.stop(error);
                return;
            }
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
        if (!found->second.completed) {
            kernel().finish(ctx, mode == 1u ? 3u : 0u); // 3 = stalled/queued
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
        for (auto &[id, list] : ge().lists) {
            (void)id;
            if (!list.completed && mode == 1u) {
                kernel().finish(ctx, 1u); // drawing/queued
                return;
            }
            if (mode == 0u && list.completed) list.retired = true;
        }
        kernel().finish(ctx, 0u);
    });
}

} // namespace ff4_runner
