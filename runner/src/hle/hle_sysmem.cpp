// SysMemUserForUser, StdioForUser, UtilsForUser, sceSuspendForUser, and
// InterruptManager HLE bindings for the standalone FF4 runner.
// Adapted in part from Yakumo's MIT-licensed MHP3rd SysMem HLE
// (external/yakumo/profiles/mhp3rd/host/hle/hle_sysmem.cpp, MIT License).
#include "hle_common.hpp"

#include "psprecomp/common.hpp"

#include <ctime>
#include <iostream>

namespace ff4_runner {
namespace {

std::uint32_t as_unsigned(std::int32_t value) noexcept { return static_cast<std::uint32_t>(value); }

std::string format_guest(const psprecomp::GuestMemory &memory, const AllegrexContext &ctx,
                         const std::string &format) {
    std::string out;
    unsigned next = 1u;
    for (std::size_t i = 0; i < format.size(); ++i) {
        if (format[i] != '%' || i + 1 >= format.size()) {
            out.push_back(format[i]);
            continue;
        }
        std::size_t j = i + 1;
        while (j < format.size() &&
               std::string_view("-+ #0123456789.lhz").find(format[j]) != std::string_view::npos) {
            ++j;
        }
        if (j >= format.size()) break;
        const char conversion = format[j];
        const std::uint32_t value = next < 8u ? arg(ctx, next) : 0u;
        switch (conversion) {
        case '%':
            out.push_back('%');
            break;
        case 'd':
        case 'i':
            out += std::to_string(static_cast<std::int32_t>(value));
            ++next;
            break;
        case 'u':
            out += std::to_string(value);
            ++next;
            break;
        case 'x':
        case 'X':
        case 'p':
            out += psprecomp::hex32(value);
            ++next;
            break;
        case 'c':
            out.push_back(static_cast<char>(value));
            ++next;
            break;
        case 's':
            out += read_cstring(memory, value, 256u);
            ++next;
            break;
        default:
            out += format.substr(i, j - i + 1);
            ++next;
            break;
        }
        i = j;
    }
    return out;
}

} // namespace

void register_sysmem(HleRegistrar &hle) {
    // SysMemUserForUser
    hle.add("SysMemUserForUser", 0x237DBD4Fu, "sceKernelAllocPartitionMemory",
            [](Runtime &rt, AllegrexContext &ctx) {
                const std::string name = read_cstring(rt.memory(), arg(ctx, 1), 32u);
                kernel().finish(ctx,
                                as_unsigned(kernel().allocate_block(name, arg(ctx, 2), arg(ctx, 3), arg(ctx, 4))));
            });
    hle.add("SysMemUserForUser", 0xB6D61D02u, "sceKernelFreePartitionMemory",
            [](Runtime &, AllegrexContext &ctx) {
                kernel().finish(ctx, as_unsigned(kernel().free_block(static_cast<SceUID>(arg(ctx, 0)))));
            });
    hle.add("SysMemUserForUser", 0x9D9A5BA1u, "sceKernelGetBlockHeadAddr",
            [](Runtime &, AllegrexContext &ctx) {
                const MemoryBlock *block = kernel().find_block(static_cast<SceUID>(arg(ctx, 0)));
                kernel().finish(ctx, block != nullptr ? block->address : 0u);
            });
    hle.add("SysMemUserForUser", 0xF77D77CBu, "sceKernelSetCompilerVersion",
            [](Runtime &, AllegrexContext &ctx) {
                system_state().compiler_version = arg(ctx, 0);
                kernel().finish(ctx, 0u);
            });
    hle.add("SysMemUserForUser", 0x1B4217BCu, "sceKernelSetCompiledSdkVersion603_605",
            [](Runtime &, AllegrexContext &ctx) {
                system_state().sdk_version = arg(ctx, 0);
                kernel().finish(ctx, 0u);
            });
    hle.add("SysMemUserForUser", 0x13A5ABEFu, "sceKernelPrintf", [](Runtime &rt, AllegrexContext &ctx) {
        std::cerr << "[guest] " << format_guest(rt.memory(), ctx, read_cstring(rt.memory(), arg(ctx, 0), 1024u));
        kernel().finish(ctx, 0u);
    });

    // StdioForUser
    hle.add("StdioForUser", 0x172D316Eu, "sceKernelStdin",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 0u); });
    hle.add("StdioForUser", 0xA6BAB2E9u, "sceKernelStdout",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 1u); });
    hle.add("StdioForUser", 0xF78BA90Au, "sceKernelStderr",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 2u); });

    // UtilsForUser
    const auto dcache_barrier = [](Runtime &rt, AllegrexContext &ctx) {
        rt.memory().memory_barrier();
        kernel().finish(ctx, 0u);
    };
    hle.add("UtilsForUser", 0x79D1C3FAu, "sceKernelDcacheWritebackAll", dcache_barrier);
    hle.add("UtilsForUser", 0x3EE30821u, "sceKernelDcacheWritebackRange", dcache_barrier);
    hle.add("UtilsForUser", 0x34B9FA9Eu, "sceKernelDcacheWritebackInvalidateRange", dcache_barrier);
    hle.add("UtilsForUser", 0x6AD345D7u, "sceKernelSetGPO",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 0u); });
    hle.add("UtilsForUser", 0x91E4F6A7u, "sceKernelLibcClock", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, static_cast<std::uint32_t>(kernel().now_us()));
    });
    hle.add("UtilsForUser", 0x27CC57F0u, "sceKernelLibcTime", [](Runtime &rt, AllegrexContext &ctx) {
        const auto seconds = static_cast<std::uint32_t>(std::time(nullptr));
        if (arg(ctx, 0) != 0u) rt.memory().store32(arg(ctx, 0), seconds);
        kernel().finish(ctx, seconds);
    });
    hle.add("UtilsForUser", 0x71EC4271u, "sceKernelLibcGettimeofday", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t tv = arg(ctx, 0);
        if (tv != 0u) {
            const std::uint64_t now = kernel().now_us();
            rt.memory().store32(tv + 0u, static_cast<std::uint32_t>(std::time(nullptr)));
            rt.memory().store32(tv + 4u, static_cast<std::uint32_t>(now % 1'000'000u));
        }
        kernel().finish(ctx, 0u);
    });

    // sceSuspendForUser
    const auto ok_zero = [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 0u); };
    hle.add("sceSuspendForUser", 0x090CCB3Fu, "sceKernelPowerTick", ok_zero);
    hle.add("sceSuspendForUser", 0xEADB1BD7u, "sceKernelPowerLock", ok_zero);
    hle.add("sceSuspendForUser", 0x3AEE7261u, "sceKernelPowerUnlock", ok_zero);
    hle.add("sceSuspendForUser", 0xA14F40B2u, "sceKernelVolatileMemTryLock",
            [](Runtime &rt, AllegrexContext &ctx) {
                if (arg(ctx, 1) != 0u) rt.memory().store32(arg(ctx, 1), kVolatileMemoryBase);
                if (arg(ctx, 2) != 0u) rt.memory().store32(arg(ctx, 2), kVolatileMemorySize);
                kernel().finish(ctx, 0u);
            });
    hle.add("sceSuspendForUser", 0xA569E425u, "sceKernelVolatileMemUnlock", ok_zero);

    // InterruptManager
    hle.add("InterruptManager", 0xCA04A2B9u, "sceKernelRegisterSubIntrHandler",
            [](Runtime &, AllegrexContext &ctx) {
                kernel().sub_interrupts[arg(ctx, 0)][arg(ctx, 1)] =
                    SubInterruptHandler{arg(ctx, 2), arg(ctx, 3), false};
                kernel().finish(ctx, 0u);
            });
    hle.add("InterruptManager", 0xD61E6961u, "sceKernelReleaseSubIntrHandler",
            [](Runtime &, AllegrexContext &ctx) {
                if (auto found = kernel().sub_interrupts.find(arg(ctx, 0));
                    found != kernel().sub_interrupts.end()) {
                    found->second.erase(arg(ctx, 1));
                }
                kernel().finish(ctx, 0u);
            });
    hle.add("InterruptManager", 0xFB8E22ECu, "sceKernelEnableSubIntr",
            [](Runtime &, AllegrexContext &ctx) {
                if (auto intr = kernel().sub_interrupts.find(arg(ctx, 0));
                    intr != kernel().sub_interrupts.end()) {
                    if (auto sub = intr->second.find(arg(ctx, 1)); sub != intr->second.end())
                        sub->second.enabled = true;
                }
                kernel().finish(ctx, 0u);
            });
}

} // namespace ff4_runner
