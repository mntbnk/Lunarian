// ThreadManForUser and Kernel_Library HLE bindings for the standalone FF4 runner.
// Adapted in part from Yakumo's MIT-licensed MHP3rd ThreadMan HLE
// (external/yakumo/profiles/mhp3rd/host/hle/hle_threadman.cpp, MIT License)
// combined with FF4's verified LwMutex and thread-status contracts.
#include "hle_common.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <cstring>

namespace ff4_runner {
namespace {

constexpr std::uint32_t kEventFlagWaitMulti = 0x200u;
constexpr std::uint32_t kMutexAttrRecursive = 0x200u;

std::int32_t as_signed(std::uint32_t value) noexcept { return static_cast<std::int32_t>(value); }
std::uint32_t as_unsigned(std::int32_t value) noexcept { return static_cast<std::uint32_t>(value); }

std::uint32_t thread_status_bits(ThreadStatus status) noexcept {
    switch (status) {
    case ThreadStatus::Running: return 0x01u;
    case ThreadStatus::Ready: return 0x02u;
    case ThreadStatus::Waiting: return 0x04u;
    case ThreadStatus::Dormant: return 0x10u;
    case ThreadStatus::Dead: return 0x20u;
    }
    return 0x10u;
}

void write_thread_info(psprecomp::GuestMemory &mem, std::uint32_t addr, const Thread &t) {
    const std::uint32_t requested_size = mem.load32(addr);
    const std::uint32_t size = requested_size == 0u ? 108u : std::min<std::uint32_t>(requested_size, 108u);
    mem.zero(addr, size);
    if (size >= 4u) mem.store32(addr + 0u, size);
    if (size >= 36u) write_cstring(mem, addr + 4u, t.name, 32u);
    if (size >= 40u) mem.store32(addr + 36u, t.attributes);
    if (size >= 44u) mem.store32(addr + 40u, thread_status_bits(t.status));
    if (size >= 48u) mem.store32(addr + 44u, t.entry);
    if (size >= 52u) mem.store32(addr + 48u, t.stack_bottom);
    if (size >= 56u) mem.store32(addr + 52u, t.stack_size);
    if (size >= 60u) mem.store32(addr + 56u, t.gp);
    if (size >= 64u) mem.store32(addr + 60u, t.initial_priority);
    if (size >= 68u) mem.store32(addr + 64u, t.priority);
    if (size >= 76u) mem.store32(addr + 72u, static_cast<std::uint32_t>(t.wait.object));
    if (size >= 80u) mem.store32(addr + 76u, t.wakeup_count);
    if (size >= 84u) mem.store32(addr + 80u, static_cast<std::uint32_t>(t.exit_status));
}

void register_threads(HleRegistrar &hle) {
    hle.add("ThreadManForUser", 0x446D8DE6u, "sceKernelCreateThread", [](Runtime &rt, AllegrexContext &ctx) {
        const std::string name = read_cstring(rt.memory(), arg(ctx, 0), 32u);
        kernel().finish(ctx,
                        as_unsigned(kernel().create_thread(name, arg(ctx, 1), arg(ctx, 2), arg(ctx, 3),
                                                           arg(ctx, 4), ctx.gpr[28])));
    });
    hle.add("ThreadManForUser", 0xF475845Du, "sceKernelStartThread", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx,
                        as_unsigned(kernel().start_thread(ctx, as_signed(arg(ctx, 0)), arg(ctx, 1), arg(ctx, 2))));
    });
    hle.add("ThreadManForUser", 0xAA73C935u, "sceKernelExitThread", [](Runtime &, AllegrexContext &ctx) {
        kernel().exit_current_thread(ctx, as_signed(arg(ctx, 0)), false);
    });
    hle.add("ThreadManForUser", 0x809CE29Bu, "sceKernelExitDeleteThread", [](Runtime &, AllegrexContext &ctx) {
        kernel().exit_current_thread(ctx, as_signed(arg(ctx, 0)), true);
    });
    hle.add("ThreadManForUser", 0x9FA03CD3u, "sceKernelDeleteThread", [](Runtime &, AllegrexContext &ctx) {
        const SceUID uid = as_signed(arg(ctx, 0));
        kernel().finish(ctx, uid == kernel().current_uid() ? error::kNotDormant
                                                           : as_unsigned(kernel().delete_thread(uid)));
    });
    hle.add("ThreadManForUser", 0x616403BAu, "sceKernelTerminateThread", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, as_unsigned(kernel().terminate_thread(ctx, as_signed(arg(ctx, 0)), false)));
    });
    hle.add("ThreadManForUser", 0xEA748E31u, "sceKernelChangeCurrentThreadAttr",
            [](Runtime &, AllegrexContext &ctx) {
                if (Thread *thread = kernel().current_thread())
                    thread->attributes = (thread->attributes & ~arg(ctx, 0)) | arg(ctx, 1);
                kernel().finish(ctx, 0u);
            });
    hle.add("ThreadManForUser", 0x3B183E26u, "sceKernelGetThreadExitStatus",
            [](Runtime &, AllegrexContext &ctx) {
                const Thread *thread = kernel().find_thread(as_signed(arg(ctx, 0)));
                if (thread == nullptr)
                    kernel().finish(ctx, error::kUnknownThid);
                else if (thread->status != ThreadStatus::Dormant)
                    kernel().finish(ctx, error::kNotDormant);
                else if (!thread->started)
                    kernel().finish(ctx, error::kDormant);
                else
                    kernel().finish(ctx, as_unsigned(thread->exit_status));
            });
    hle.add("ThreadManForUser", 0x17C1684Eu, "sceKernelReferThreadStatus",
            [](Runtime &rt, AllegrexContext &ctx) {
                const SceUID requested = as_signed(arg(ctx, 0));
                const std::uint32_t out = arg(ctx, 1);
                const Thread *thread = requested == 0 ? kernel().current_thread() : kernel().find_thread(requested);
                if (thread == nullptr) {
                    kernel().finish(ctx, error::kUnknownThid);
                    return;
                }
                if (out == 0u || (out & 3u) != 0u || !rt.memory().contains(out, 4u)) {
                    kernel().finish(ctx, error::kIllegalAddr);
                    return;
                }
                write_thread_info(rt.memory(), out, *thread);
                kernel().finish(ctx, 0u);
            });

    const auto wait_thread_end = [](bool with_cb) {
        return [with_cb](Runtime &, AllegrexContext &ctx) {
            if (with_cb) (void)kernel().deliver_callbacks();
            const SceUID uid = as_signed(arg(ctx, 0));
            if (uid == kernel().current_uid()) {
                kernel().finish(ctx, error::kIllegalThid);
                return;
            }
            const Thread *target = kernel().find_thread(uid);
            if (target == nullptr) {
                kernel().finish(ctx, error::kUnknownThid);
                return;
            }
            if (target->status == ThreadStatus::Dormant || target->status == ThreadStatus::Dead) {
                kernel().finish(ctx, as_unsigned(target->exit_status));
                return;
            }
            WaitState wait{};
            wait.type = WaitType::ThreadEnd;
            wait.object = uid;
            wait.timeout_address = arg(ctx, 1);
            wait.callbacks = with_cb;
            kernel().block(ctx, wait, 0u);
        };
    };
    hle.add("ThreadManForUser", 0x278C0DF5u, "sceKernelWaitThreadEnd", wait_thread_end(false));
    hle.add("ThreadManForUser", 0x840E8133u, "sceKernelWaitThreadEndCB", wait_thread_end(true));

    hle.add("ThreadManForUser", 0x82826F70u, "sceKernelSleepThreadCB", [](Runtime &, AllegrexContext &ctx) {
        Thread *thread = kernel().current_thread();
        (void)kernel().deliver_callbacks();
        if (thread != nullptr && thread->wakeup_count != 0u) {
            --thread->wakeup_count;
            kernel().finish(ctx, 0u);
            return;
        }
        WaitState wait{};
        wait.type = WaitType::Sleep;
        wait.callbacks = true;
        kernel().block(ctx, wait, 0u);
    });
    hle.add("ThreadManForUser", 0xD59EAD2Fu, "sceKernelWakeupThread", [](Runtime &, AllegrexContext &ctx) {
        Thread *thread = kernel().find_thread(as_signed(arg(ctx, 0)));
        if (thread == nullptr) {
            kernel().finish(ctx, error::kUnknownThid);
            return;
        }
        if (thread->status == ThreadStatus::Waiting && thread->wait.type == WaitType::Sleep)
            kernel().wake(*thread, 0u);
        else
            ++thread->wakeup_count;
        kernel().finish(ctx, 0u);
    });

    hle.add("ThreadManForUser", 0xCEADEB47u, "sceKernelDelayThread", [](Runtime &, AllegrexContext &ctx) {
        kernel().delay_current(ctx, arg(ctx, 0), 0u, false);
    });
    hle.add("ThreadManForUser", 0x68DA9E36u, "sceKernelDelayThreadCB", [](Runtime &, AllegrexContext &ctx) {
        (void)kernel().deliver_callbacks();
        kernel().delay_current(ctx, arg(ctx, 0), 0u, true);
    });

    hle.add("ThreadManForUser", 0x369ED59Du, "sceKernelGetSystemTimeLow", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, static_cast<std::uint32_t>(kernel().now_us()));
    });
}

void register_semaphores(HleRegistrar &hle) {
    hle.add("ThreadManForUser", 0xD6DA4BA1u, "sceKernelCreateSema", [](Runtime &rt, AllegrexContext &ctx) {
        const auto initial = as_signed(arg(ctx, 2));
        const auto maximum = as_signed(arg(ctx, 3));
        if (maximum <= 0 || initial < 0 || initial > maximum) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        const SceUID uid = kernel().allocate_uid();
        kernel().semaphores[uid] =
            Semaphore{read_cstring(rt.memory(), arg(ctx, 0), 32u), arg(ctx, 1), initial, maximum, {}};
        kernel().finish(ctx, as_unsigned(uid));
    });
    hle.add("ThreadManForUser", 0x28B6489Cu, "sceKernelDeleteSema", [](Runtime &, AllegrexContext &ctx) {
        auto found = kernel().semaphores.find(as_signed(arg(ctx, 0)));
        if (found == kernel().semaphores.end()) {
            kernel().finish(ctx, error::kUnknownSemid);
            return;
        }
        kernel().cancel_waiters(found->second.waiters, error::kWaitDelete);
        kernel().semaphores.erase(found);
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x3F53E640u, "sceKernelSignalSema", [](Runtime &, AllegrexContext &ctx) {
        const SceUID uid = as_signed(arg(ctx, 0));
        auto found = kernel().semaphores.find(uid);
        if (found == kernel().semaphores.end()) {
            kernel().finish(ctx, error::kUnknownSemid);
            return;
        }
        const auto signal = as_signed(arg(ctx, 1));
        if (signal <= 0) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        if (found->second.count + signal - static_cast<std::int32_t>(found->second.waiters.size()) >
            found->second.max_count) {
            kernel().finish(ctx, error::kSemaOverflow);
            return;
        }
        found->second.count += signal;
        kernel().release_semaphore_waiters(uid);
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x6D212BACu, "sceKernelWaitSemaCB", [](Runtime &, AllegrexContext &ctx) {
        (void)kernel().deliver_callbacks();
        const SceUID uid = as_signed(arg(ctx, 0));
        auto found = kernel().semaphores.find(uid);
        const auto wanted = as_signed(arg(ctx, 1));
        if (found == kernel().semaphores.end()) {
            kernel().finish(ctx, error::kUnknownSemid);
            return;
        }
        if (wanted <= 0 || wanted > found->second.max_count) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        Semaphore &sema = found->second;
        if (sema.waiters.empty() && sema.count >= wanted) {
            sema.count -= wanted;
            kernel().finish(ctx, 0u);
            return;
        }
        sema.waiters.push_back(kernel().current_uid());
        WaitState wait{};
        wait.type = WaitType::Semaphore;
        wait.object = uid;
        wait.value = static_cast<std::uint32_t>(wanted);
        wait.timeout_address = arg(ctx, 2);
        wait.callbacks = true;
        kernel().block(ctx, wait, 0u);
    });
}

void register_event_flags(HleRegistrar &hle) {
    hle.add("ThreadManForUser", 0x55C20A00u, "sceKernelCreateEventFlag", [](Runtime &rt, AllegrexContext &ctx) {
        const SceUID uid = kernel().allocate_uid();
        kernel().event_flags[uid] =
            EventFlag{read_cstring(rt.memory(), arg(ctx, 0), 32u), arg(ctx, 1), arg(ctx, 2), {}};
        kernel().finish(ctx, as_unsigned(uid));
    });
    hle.add("ThreadManForUser", 0xEF9E4C70u, "sceKernelDeleteEventFlag", [](Runtime &, AllegrexContext &ctx) {
        auto found = kernel().event_flags.find(as_signed(arg(ctx, 0)));
        if (found == kernel().event_flags.end()) {
            kernel().finish(ctx, error::kUnknownEvfid);
            return;
        }
        kernel().cancel_waiters(found->second.waiters, error::kWaitDelete);
        kernel().event_flags.erase(found);
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x1FB15A32u, "sceKernelSetEventFlag", [](Runtime &, AllegrexContext &ctx) {
        const SceUID uid = as_signed(arg(ctx, 0));
        auto found = kernel().event_flags.find(uid);
        if (found == kernel().event_flags.end()) {
            kernel().finish(ctx, error::kUnknownEvfid);
            return;
        }
        found->second.pattern |= arg(ctx, 1);
        kernel().release_event_flag_waiters(uid);
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x812346E4u, "sceKernelClearEventFlag", [](Runtime &, AllegrexContext &ctx) {
        auto found = kernel().event_flags.find(as_signed(arg(ctx, 0)));
        if (found == kernel().event_flags.end()) {
            kernel().finish(ctx, error::kUnknownEvfid);
            return;
        }
        found->second.pattern &= arg(ctx, 1);
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x402FCF22u, "sceKernelWaitEventFlag", [](Runtime &rt, AllegrexContext &ctx) {
        const SceUID uid = as_signed(arg(ctx, 0));
        const std::uint32_t bits = arg(ctx, 1);
        const std::uint32_t mode = arg(ctx, 2);
        const std::uint32_t out = arg(ctx, 3);
        auto found = kernel().event_flags.find(uid);
        if (found == kernel().event_flags.end()) {
            kernel().finish(ctx, error::kUnknownEvfid);
            return;
        }
        if ((mode & ~0x31u) != 0u || (mode & 0x30u) == 0x30u) {
            kernel().finish(ctx, error::kIllegalMode);
            return;
        }
        if (bits == 0u) {
            kernel().finish(ctx, error::kEvfIllegalPattern);
            return;
        }
        EventFlag &flag = found->second;
        if (Kernel::event_flag_matches(flag.pattern, bits, mode)) {
            if (out != 0u) rt.memory().store32(out, flag.pattern);
            if ((mode & 0x10u) != 0u)
                flag.pattern = 0u;
            else if ((mode & 0x20u) != 0u)
                flag.pattern &= ~bits;
            kernel().finish(ctx, 0u);
            return;
        }
        if ((flag.attributes & kEventFlagWaitMulti) == 0u && !flag.waiters.empty()) {
            kernel().finish(ctx, error::kEvfMulti);
            return;
        }
        flag.waiters.push_back(kernel().current_uid());
        WaitState wait{};
        wait.type = WaitType::EventFlag;
        wait.object = uid;
        wait.value = bits;
        wait.mode = mode;
        wait.out_address = out;
        wait.timeout_address = arg(ctx, 4);
        kernel().block(ctx, wait, 0u);
    });
}

void register_mutexes(HleRegistrar &hle) {
    hle.add("ThreadManForUser", 0xB7D098C6u, "sceKernelCreateMutex", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t attr = arg(ctx, 1);
        const auto count = as_signed(arg(ctx, 2));
        if (count < 0 || ((attr & kMutexAttrRecursive) == 0u && count > 1)) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        const SceUID uid = kernel().allocate_uid();
        Mutex mutex{read_cstring(rt.memory(), arg(ctx, 0), 32u), attr, 0, count, {}};
        if (mutex.lock_count > 0) mutex.owner = kernel().current_uid();
        kernel().mutexes[uid] = std::move(mutex);
        kernel().finish(ctx, as_unsigned(uid));
    });
    hle.add("ThreadManForUser", 0xF8170FBEu, "sceKernelDeleteMutex", [](Runtime &, AllegrexContext &ctx) {
        auto found = kernel().mutexes.find(as_signed(arg(ctx, 0)));
        if (found == kernel().mutexes.end()) {
            kernel().finish(ctx, error::kMutexNotFound);
            return;
        }
        kernel().cancel_waiters(found->second.waiters, error::kWaitDelete);
        kernel().mutexes.erase(found);
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x5BF4DD27u, "sceKernelLockMutexCB", [](Runtime &, AllegrexContext &ctx) {
        (void)kernel().deliver_callbacks();
        const SceUID uid = as_signed(arg(ctx, 0));
        const auto count = as_signed(arg(ctx, 1));
        auto found = kernel().mutexes.find(uid);
        if (found == kernel().mutexes.end()) {
            kernel().finish(ctx, error::kMutexNotFound);
            return;
        }
        Mutex &mutex = found->second;
        if (count <= 0 || ((mutex.attributes & kMutexAttrRecursive) == 0u && count > 1)) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        if (mutex.lock_count == 0) {
            mutex.owner = kernel().current_uid();
            mutex.lock_count = count;
            kernel().finish(ctx, 0u);
            return;
        }
        if (mutex.owner == kernel().current_uid()) {
            if ((mutex.attributes & kMutexAttrRecursive) == 0u) {
                kernel().finish(ctx, error::kMutexRecursiveNotAllowed);
                return;
            }
            if (static_cast<std::int64_t>(mutex.lock_count) + count > 0x7FFFFFFFLL) {
                kernel().finish(ctx, error::kMutexLockOverflow);
                return;
            }
            mutex.lock_count += count;
            kernel().finish(ctx, 0u);
            return;
        }
        mutex.waiters.push_back(kernel().current_uid());
        WaitState wait{};
        wait.type = WaitType::Mutex;
        wait.object = uid;
        wait.value = static_cast<std::uint32_t>(count);
        wait.timeout_address = arg(ctx, 2);
        wait.callbacks = true;
        kernel().block(ctx, wait, 0u);
    });
    hle.add("ThreadManForUser", 0x6B30100Fu, "sceKernelUnlockMutex", [](Runtime &, AllegrexContext &ctx) {
        const SceUID uid = as_signed(arg(ctx, 0));
        const auto count = as_signed(arg(ctx, 1));
        auto found = kernel().mutexes.find(uid);
        if (found == kernel().mutexes.end()) {
            kernel().finish(ctx, error::kMutexNotFound);
            return;
        }
        Mutex &mutex = found->second;
        if (count <= 0 || ((mutex.attributes & kMutexAttrRecursive) == 0u && count > 1)) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        if (mutex.lock_count == 0 || mutex.owner != kernel().current_uid()) {
            kernel().finish(ctx, error::kMutexUnlocked);
            return;
        }
        if (count > mutex.lock_count) {
            kernel().finish(ctx, error::kMutexUnlockUnderflow);
            return;
        }
        mutex.lock_count -= count;
        if (mutex.lock_count == 0) {
            mutex.owner = 0;
            kernel().release_mutex_waiters(uid);
        }
        kernel().finish(ctx, 0u);
    });

    // Lightweight mutexes: 32-byte guest workarea is authoritative for userspace fast paths.
    hle.add("ThreadManForUser", 0x19CFF145u, "sceKernelCreateLwMutex", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t workarea = arg(ctx, 0);
        const std::uint32_t name_addr = arg(ctx, 1);
        const std::uint32_t attr = arg(ctx, 2);
        const std::uint32_t count = arg(ctx, 3);
        if (attr >= 0x400u) {
            kernel().finish(ctx, error::kIllegalAttr);
            return;
        }
        if (count > 0x7FFFFFFFu || ((attr & kMutexAttrRecursive) == 0u && count > 1u)) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        if ((workarea & 3u) != 0u || !rt.memory().contains(workarea, 32u)) {
            rt.stop("Invalid LwMutex workarea address " + psprecomp::hex32(workarea));
            return;
        }
        const std::uint32_t canonical = psprecomp::GuestMemory::canonical(workarea);
        const SceUID uid = kernel().allocate_uid();
        const std::uint32_t owner = count != 0u ? static_cast<std::uint32_t>(kernel().current_uid()) : 0u;
        auto &mem = rt.memory();
        mem.zero(workarea, 32u);
        mem.store32(workarea + 0u, count);
        mem.store32(workarea + 4u, owner);
        mem.store32(workarea + 8u, attr);
        mem.store32(workarea + 12u, 0u);
        mem.store32(workarea + 16u, static_cast<std::uint32_t>(uid));
        kernel().lwmutexes[uid] = LwMutex{read_cstring(mem, name_addr, 31u), canonical, attr, {}};
        kernel().finish(ctx, 0u);
    });
    hle.add("ThreadManForUser", 0x60107536u, "sceKernelDeleteLwMutex", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t workarea = arg(ctx, 0);
        if ((workarea & 3u) != 0u || !rt.memory().contains(workarea, 32u)) {
            kernel().finish(ctx, error::kIllegalAddr);
            return;
        }
        const SceUID uid = as_signed(rt.memory().load32(workarea + 16u));
        auto found = kernel().lwmutexes.find(uid);
        if (found == kernel().lwmutexes.end()) {
            kernel().finish(ctx, error::kLwMutexNotFound);
            return;
        }
        kernel().cancel_waiters(found->second.waiters, error::kWaitDelete);
        rt.memory().store32(workarea + 16u, 0xFFFFFFFFu);
        kernel().lwmutexes.erase(found);
        kernel().finish(ctx, 0u);
    });

    const auto lock_lwmutex = [](bool with_cb) {
        return [with_cb](Runtime &rt, AllegrexContext &ctx) {
            if (with_cb) (void)kernel().deliver_callbacks();
            const std::uint32_t workarea = arg(ctx, 0);
            const std::uint32_t count = arg(ctx, 1);
            const std::uint32_t timeout_addr = arg(ctx, 2);
            if ((workarea & 3u) != 0u || !rt.memory().contains(workarea, 32u)) {
                kernel().finish(ctx, error::kIllegalAddr);
                return;
            }
            auto &mem = rt.memory();
            const SceUID uid = as_signed(mem.load32(workarea + 16u));
            auto found = kernel().lwmutexes.find(uid);
            if (found == kernel().lwmutexes.end()) {
                kernel().finish(ctx, error::kLwMutexNotFound);
                return;
            }
            const std::uint32_t attr = mem.load32(workarea + 8u);
            const bool recursive = (attr & kMutexAttrRecursive) != 0u;
            if (count == 0u || count > 0x7FFFFFFFu || (!recursive && count > 1u)) {
                kernel().finish(ctx, error::kIllegalCount);
                return;
            }
            const std::uint32_t level = mem.load32(workarea + 0u);
            const std::uint32_t owner = mem.load32(workarea + 4u);
            const std::uint32_t self = static_cast<std::uint32_t>(kernel().current_uid());
            if (level == 0u) {
                mem.store32(workarea + 0u, count);
                mem.store32(workarea + 4u, self);
                kernel().finish(ctx, 0u);
                return;
            }
            if (owner == self) {
                if (!recursive) {
                    kernel().finish(ctx, error::kLwMutexAlreadyLocked);
                    return;
                }
                if (static_cast<std::uint64_t>(level) + count > 0x7FFFFFFFull) {
                    kernel().finish(ctx, error::kLwMutexOverflow);
                    return;
                }
                mem.store32(workarea + 0u, level + count);
                kernel().finish(ctx, 0u);
                return;
            }
            found->second.waiters.push_back(kernel().current_uid());
            mem.store32(workarea + 12u, static_cast<std::uint32_t>(found->second.waiters.size()));
            WaitState wait{};
            wait.type = WaitType::LwMutex;
            wait.object = uid;
            wait.value = count;
            wait.timeout_address = timeout_addr;
            wait.callbacks = with_cb;
            kernel().block(ctx, wait, 0u);
        };
    };
    hle.add("Kernel_Library", 0xBEA46419u, "sceKernelLockLwMutex", lock_lwmutex(false));
    hle.add("Kernel_Library", 0x1FC64E09u, "sceKernelLockLwMutexCB", lock_lwmutex(true));
    hle.add("Kernel_Library", 0x15B6446Bu, "sceKernelUnlockLwMutex", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t workarea = arg(ctx, 0);
        const std::uint32_t count = arg(ctx, 1);
        if ((workarea & 3u) != 0u || !rt.memory().contains(workarea, 32u)) {
            kernel().finish(ctx, error::kIllegalAddr);
            return;
        }
        auto &mem = rt.memory();
        const SceUID uid = as_signed(mem.load32(workarea + 16u));
        auto found = kernel().lwmutexes.find(uid);
        if (found == kernel().lwmutexes.end()) {
            kernel().finish(ctx, error::kLwMutexNotFound);
            return;
        }
        const std::uint32_t attr = mem.load32(workarea + 8u);
        if (count == 0u || count > 0x7FFFFFFFu || ((attr & kMutexAttrRecursive) == 0u && count > 1u)) {
            kernel().finish(ctx, error::kIllegalCount);
            return;
        }
        const std::uint32_t level = mem.load32(workarea + 0u);
        const std::uint32_t owner = mem.load32(workarea + 4u);
        const std::uint32_t self = static_cast<std::uint32_t>(kernel().current_uid());
        if (level == 0u || owner != self) {
            kernel().finish(ctx, error::kLwMutexNotLocked);
            return;
        }
        if (count > level) {
            kernel().finish(ctx, error::kLwMutexUnderflow);
            return;
        }
        mem.store32(workarea + 0u, level - count);
        if (level == count) {
            mem.store32(workarea + 4u, 0u);
            kernel().release_lwmutex_waiters(uid);
        }
        kernel().finish(ctx, 0u);
    });
}

void register_callbacks(HleRegistrar &hle) {
    hle.add("ThreadManForUser", 0xE81CAF8Fu, "sceKernelCreateCallback", [](Runtime &rt, AllegrexContext &ctx) {
        const SceUID uid = kernel().allocate_uid();
        kernel().callbacks[uid] =
            Callback{read_cstring(rt.memory(), arg(ctx, 0), 32u), arg(ctx, 1), arg(ctx, 2),
                     kernel().current_uid()};
        kernel().finish(ctx, as_unsigned(uid));
    });
    hle.add("ThreadManForUser", 0xEDBA5844u, "sceKernelDeleteCallback", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, kernel().callbacks.erase(as_signed(arg(ctx, 0))) != 0u ? 0u : error::kUnknownCbid);
    });
}

void register_kernel_library(HleRegistrar &hle) {
    hle.add("Kernel_Library", 0x092968F4u, "sceKernelCpuSuspendIntr", [](Runtime &, AllegrexContext &ctx) {
        const bool was_enabled = kernel().interrupts_enabled();
        kernel().set_interrupts_enabled(false);
        kernel().finish(ctx, was_enabled ? 1u : 0u);
    });
    hle.add("Kernel_Library", 0x5F10D406u, "sceKernelCpuResumeIntr", [](Runtime &, AllegrexContext &ctx) {
        kernel().set_interrupts_enabled(arg(ctx, 0) != 0u);
        kernel().finish(ctx, 0u);
    });
    hle.add("Kernel_Library", 0x293B45B8u, "sceKernelGetThreadId", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, as_unsigned(kernel().current_uid()));
    });
    hle.add("Kernel_Library", 0xA089ECA4u, "sceKernelMemset", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t address = arg(ctx, 0);
        const auto value = static_cast<std::uint8_t>(arg(ctx, 1));
        const std::uint32_t size = arg(ctx, 2);
        for (std::uint32_t i = 0; i < size; ++i) rt.memory().store8(address + i, value);
        kernel().finish(ctx, address);
    });
    hle.add("Kernel_Library", 0x1839852Au, "sceKernelMemcpy", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t dst = arg(ctx, 0);
        const std::uint32_t src = arg(ctx, 1);
        const std::uint32_t size = arg(ctx, 2);
        if (dst < src || dst >= src + size) {
            for (std::uint32_t i = 0; i < size; ++i) rt.memory().store8(dst + i, rt.memory().load8(src + i));
        } else {
            for (std::uint32_t i = size; i-- > 0u;) rt.memory().store8(dst + i, rt.memory().load8(src + i));
        }
        kernel().finish(ctx, dst);
    });
}

} // namespace

void register_threadman(HleRegistrar &hle) {
    register_threads(hle);
    register_semaphores(hle);
    register_event_flags(hle);
    register_mutexes(hle);
    register_callbacks(hle);
    register_kernel_library(hle);
}

} // namespace ff4_runner
