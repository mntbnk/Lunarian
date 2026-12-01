// LoadExecForUser, scePower, sceImpose, sceRtc, and sceUtility HLE bindings
// for the standalone FF4 runner.
#include "hle_common.hpp"

#include "psprecomp/common.hpp"

#include <ctime>

namespace ff4_runner {
namespace {

constexpr std::uint32_t kUtilityModuleAvcodec = 0x300u;
constexpr std::uint32_t kUtilityModuleSascore = 0x301u;
constexpr std::uint32_t kUtilityModuleAtrac3Plus = 0x302u;
constexpr std::uint32_t kUtilityAlreadyLoaded = 0x80111102u;
constexpr std::uint64_t kUtilityLoadDelayUs = 25000u;

} // namespace

void register_system(HleRegistrar &hle) {
    // LoadExecForUser
    hle.add("LoadExecForUser", 0x4AC57943u, "sceKernelRegisterExitCallback",
            [](Runtime &, AllegrexContext &ctx) {
                const SceUID cb = static_cast<SceUID>(arg(ctx, 0));
                if (!kernel().callbacks.contains(cb)) {
                    kernel().finish(ctx, system_state().sdk_version >= 0x03090500u ? error::kIllegalArgument : 0u);
                    return;
                }
                system_state().exit_callback = cb;
                kernel().finish(ctx, 0u);
            });
    hle.add("LoadExecForUser", 0x05572A5Fu, "sceKernelExitGame", [](Runtime &rt, AllegrexContext &) {
        rt.stop("Guest requested sceKernelExitGame");
    });

    // scePower
    hle.add("scePower", 0x04B7766Eu, "scePowerRegisterCallback", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t request = arg(ctx, 0);
        const SceUID cb = static_cast<SceUID>(arg(ctx, 1));
        const bool automatic = request == 0xFFFFFFFFu;
        if (!automatic && request >= 32u) {
            kernel().finish(ctx, 0x80000102u);
            return;
        }
        if (!automatic && request >= 16u) {
            kernel().finish(ctx, 0x80000023u);
            return;
        }
        if (cb == 0 || !kernel().callbacks.contains(cb)) {
            kernel().finish(ctx, 0x80000100u);
            return;
        }
        auto &slots = system_state().power_callbacks;
        std::uint32_t slot = request;
        if (automatic) {
            slot = 0u;
            while (slot < slots.size() && slots[slot] != 0) ++slot;
            if (slot == slots.size()) {
                kernel().finish(ctx, 0x80000022u);
                return;
            }
        } else if (slots[slot] != 0) {
            kernel().finish(ctx, 0x80000020u);
            return;
        }
        slots[slot] = cb;
        // AC power (0x1000) | battery present (0x80) | 100% (0x64) = 0x10E4
        kernel().notify_callback(cb, 0x10E4u);
        kernel().finish(ctx, automatic ? slot : 0u);
    });
    hle.add("scePower", 0x469989ADu, "scePowerGetBatteryLifePercent",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 100u); });
    hle.add("scePower", 0xFDB5BFE9u, "scePowerGetCpuClockFrequencyInt",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 222u); });

    // sceImpose
    hle.add("sceImpose", 0x24FD7BCFu, "sceImposeGetLanguageMode", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t lang_ptr = arg(ctx, 0);
        const std::uint32_t btn_ptr = arg(ctx, 1);
        if ((lang_ptr & 3u) != 0u || (btn_ptr & 3u) != 0u || !rt.memory().contains(lang_ptr, 4u) ||
            !rt.memory().contains(btn_ptr, 4u)) {
            rt.stop("Invalid sceImposeGetLanguageMode output pointers");
            return;
        }
        rt.memory().store32(lang_ptr, system_state().language);
        rt.memory().store32(btn_ptr, system_state().button_assign);
        kernel().finish(ctx, 0u);
    });
    hle.add("sceImpose", 0x36AA6E91u, "sceImposeSetLanguageMode", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t language = arg(ctx, 0);
        const std::uint32_t button = arg(ctx, 1);
        if (language > 11u || button > 1u) {
            rt.stop("Unsupported sceImposeSetLanguageMode values");
            return;
        }
        system_state().language = language;
        system_state().button_assign = button;
        kernel().finish(ctx, 0u);
    });

    // sceRtc
    hle.add("sceRtc", 0xE7C27D1Bu, "sceRtcGetCurrentClockLocalTime", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t out = arg(ctx, 0);
        if (out == 0u || !rt.memory().contains(out, 16u)) {
            kernel().finish(ctx, error::kIllegalAddr);
            return;
        }
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        rt.memory().store16(out + 0u, static_cast<std::uint16_t>(tm.tm_year + 1900));
        rt.memory().store16(out + 2u, static_cast<std::uint16_t>(tm.tm_mon + 1));
        rt.memory().store16(out + 4u, static_cast<std::uint16_t>(tm.tm_mday));
        rt.memory().store16(out + 6u, static_cast<std::uint16_t>(tm.tm_hour));
        rt.memory().store16(out + 8u, static_cast<std::uint16_t>(tm.tm_min));
        rt.memory().store16(out + 10u, static_cast<std::uint16_t>(tm.tm_sec));
        rt.memory().store32(out + 12u, static_cast<std::uint32_t>(kernel().now_us() % 1'000'000u));
        kernel().finish(ctx, 0u);
    });

    // sceOpenPSID
    hle.add("sceOpenPSID", 0xC69BEBCEu, "sceOpenPSIDGetOpenPSID", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t out = arg(ctx, 0);
        if (out == 0u || !rt.memory().contains(out, 16u)) {
            kernel().finish(ctx, error::kIllegalAddr);
            return;
        }
        // Deterministic 16-byte console OpenPSID (adapted from Yakumo/PPSSPP contract).
        for (std::uint32_t i = 0u; i < 16u; ++i) {
            rt.memory().store8(out + i, static_cast<std::uint8_t>(0x10u + i));
        }
        kernel().finish(ctx, 0u);
    });

    // sceUtility: verified module load contract (0x300, 0x301, 0x302).
    // Decoder/audio APIs remain unbound and fail closed when called.
    hle.add("sceUtility", 0x2A2B3DE0u, "sceUtilityLoadModule", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t id = arg(ctx, 0);
        if (id != kUtilityModuleAvcodec && id != kUtilityModuleSascore && id != kUtilityModuleAtrac3Plus) {
            rt.stop("Unsupported sceUtilityLoadModule id=" + psprecomp::hex32(id));
            return;
        }
        auto &loaded = system_state().loaded_utility_modules;
        if (loaded.contains(id)) {
            kernel().delay_current(ctx, kUtilityLoadDelayUs, kUtilityAlreadyLoaded);
            return;
        }
        if (id == kUtilityModuleAtrac3Plus) {
            if (!loaded.contains(kUtilityModuleAvcodec)) {
                rt.stop("sceUtilityLoadModule(0x302) requires AVCODEC (0x300) loaded first");
                return;
            }
            const SceUID block = kernel().allocate_block("UtilityModule/302_av_atrac3plus", 0u, 0x8000u, 0u);
            if (block < 0) {
                rt.stop("Failed to reserve 32 KiB ATRAC3+ utility module memory");
                return;
            }
            const MemoryBlock *info = kernel().find_block(block);
            system_state().atrac_module_block = block;
            system_state().atrac_module_address = info->address;
            // Clear the 6 x 256-byte ATRAC context slots matching FF4's verified contract.
            rt.memory().zero(info->address, 6u * 256u);
        }
        loaded.insert(id);
        kernel().delay_current(ctx, kUtilityLoadDelayUs, 0u);
    });

    // Idle dialog status queries: report PSP_UTILITY_DIALOG_NONE (0) when no dialog
    // has been started. All *InitStart functions remain unbound and fail closed.
    const auto dialog_idle = [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 0u); };
    hle.add("sceUtility", 0x9A1C91D7u, "sceUtilityMsgDialogGetStatus", dialog_idle);
    hle.add("sceUtility", 0x8874DBE0u, "sceUtilitySavedataGetStatus", dialog_idle);
    hle.add("sceUtility", 0xF3F76017u, "sceUtilityOskGetStatus", dialog_idle);
    hle.add("sceUtility", 0xB57E95D9u, "sceUtilityGamedataInstallGetStatus", dialog_idle);
    hle.add("sceUtility", 0xD81957B7u, "sceUtilityScreenshotGetStatus", dialog_idle);
}

} // namespace ff4_runner
