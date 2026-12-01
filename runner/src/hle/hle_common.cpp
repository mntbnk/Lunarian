// Shared HLE utilities and NID-aware registrar implementation.
#include "hle_common.hpp"

#include "psprecomp/common.hpp"

#include <iostream>

namespace ff4_runner {

SystemState &system_state() {
    static SystemState state;
    return state;
}

std::string read_cstring(const psprecomp::GuestMemory &memory, std::uint32_t address, std::size_t max_length) {
    if (address == 0u) return {};
    std::string out;
    out.reserve(std::min<std::size_t>(max_length, 64u));
    for (std::size_t i = 0; i < max_length; ++i) {
        const std::uint64_t addr = static_cast<std::uint64_t>(address) + i;
        if (addr > 0xFFFFFFFFull || !memory.contains(static_cast<std::uint32_t>(addr), 1u)) break;
        const std::uint8_t byte = memory.load8(static_cast<std::uint32_t>(addr));
        if (byte == 0u) break;
        out.push_back(static_cast<char>(byte));
    }
    return out;
}

void write_cstring(psprecomp::GuestMemory &memory, std::uint32_t address, std::string_view text,
                   std::size_t capacity) {
    if (address == 0u || capacity == 0u) return;
    const std::size_t count = std::min(text.size(), capacity - 1u);
    for (std::size_t i = 0; i < count; ++i)
        memory.store8(address + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(text[i]));
    memory.store8(address + static_cast<std::uint32_t>(count), 0u);
}

void store64(psprecomp::GuestMemory &memory, std::uint32_t address, std::uint64_t value) {
    memory.store32(address, static_cast<std::uint32_t>(value));
    memory.store32(address + 4u, static_cast<std::uint32_t>(value >> 32u));
}

std::uint64_t load64(const psprecomp::GuestMemory &memory, std::uint32_t address) {
    return static_cast<std::uint64_t>(memory.load32(address)) |
           (static_cast<std::uint64_t>(memory.load32(address + 4u)) << 32u);
}

HleRegistrar::HleRegistrar(Runtime &runtime, bool trace_hle)
    : runtime_(runtime), trace_hle_(trace_hle) {}

void HleRegistrar::declare_name(std::string_view library, std::uint32_t nid, std::string_view name) {
    runtime_.nids().add(std::string(library), nid, std::string(name));
}

void HleRegistrar::add(std::string_view library, std::uint32_t nid, std::string_view name,
                       HleFunction function) {
    declare_name(library, nid, name);
    bound_.emplace(std::string(library), nid);
    if (!trace_hle_) {
        runtime_.register_hle(std::string(library), nid, std::move(function));
        return;
    }
    std::string label = std::string(library) + "::" + std::string(name);
    runtime_.register_hle(std::string(library), nid,
                          [fn = std::move(function), label = std::move(label)](Runtime &rt,
                                                                               AllegrexContext &ctx) {
                              std::cerr << "[hle] t=" << kernel().now_us()
                                        << "us uid=" << psprecomp::hex32(static_cast<std::uint32_t>(kernel().current_uid()))
                                        << " " << label
                                        << "(a0=" << psprecomp::hex32(ctx.gpr[4])
                                        << ", a1=" << psprecomp::hex32(ctx.gpr[5])
                                        << ", a2=" << psprecomp::hex32(ctx.gpr[6])
                                        << ", a3=" << psprecomp::hex32(ctx.gpr[7])
                                        << ") ra=" << psprecomp::hex32(ctx.gpr[31]) << "\n";
                              fn(rt, ctx);
                          });
}

bool HleRegistrar::bound(const std::string &library, std::uint32_t nid) const {
    return bound_.contains({library, nid});
}

void declare_known_unimplemented_nids(HleRegistrar &hle) {
    // Declare remaining FFIV import names so fail-closed Runtime::stop() reports
    // exact symbol names rather than bare NIDs.
    hle.declare_name("IoFileMgrForUser", 0x06A70004u, "sceIoMkdir");
    hle.declare_name("IoFileMgrForUser", 0x63632449u, "sceIoIoctl");
    hle.declare_name("IoFileMgrForUser", 0x779103A0u, "sceIoRename");
    hle.declare_name("IoFileMgrForUser", 0xAB96437Fu, "sceIoSync");
    hle.declare_name("LoadExecForUser", 0xBD2F1094u, "sceKernelLoadExec");
    hle.declare_name("ModuleMgrForUser", 0x2E0911AAu, "sceKernelUnloadModule");
    hle.declare_name("ModuleMgrForUser", 0x50F0C1ECu, "sceKernelStartModule");
    hle.declare_name("ModuleMgrForUser", 0x8F2DF740u, "sceKernelStopUnloadSelfModuleWithStatus");
    hle.declare_name("ModuleMgrForUser", 0x977DE386u, "sceKernelLoadModule");
    hle.declare_name("ModuleMgrForUser", 0xD1FF982Au, "sceKernelStopModule");
    hle.declare_name("ModuleMgrForUser", 0xD8B73127u, "sceKernelGetModuleIdByAddress");
    hle.declare_name("ModuleMgrForUser", 0xF0A26395u, "sceKernelGetModuleId");
    hle.declare_name("sceAudio", 0x01562BA3u, "sceAudioOutput2Reserve");
    hle.declare_name("sceAudio", 0x136CAF51u, "sceAudioOutputBlocking");
    hle.declare_name("sceAudio", 0x13F592BCu, "sceAudioOutputPannedBlocking");
    hle.declare_name("sceAudio", 0x2D53F36Eu, "sceAudioOutput2OutputBlocking");
    hle.declare_name("sceAudio", 0x5EC81C55u, "sceAudioChReserve");
    hle.declare_name("sceAudio", 0x6FC46853u, "sceAudioChRelease");
    hle.declare_name("sceAudio", 0x95FD0C2Du, "sceAudioChangeChannelConfig");
    hle.declare_name("sceAudio", 0xB011922Fu, "sceAudioGetChannelRestLength");
    hle.declare_name("sceAudio", 0xB7E1D8E7u, "sceAudioChangeChannelVolume");
    hle.declare_name("sceAudio", 0xCB2E439Eu, "sceAudioSetChannelDataLen");
    hle.declare_name("sceAudio", 0xE2D56B2Du, "sceAudioOutputPanned");
    hle.declare_name("sceAtrac3plus", 0x0E2A73ABu, "sceAtracSetData");
    hle.declare_name("sceAtrac3plus", 0x36FAABFBu, "sceAtracGetNextSample");
    hle.declare_name("sceAtrac3plus", 0x61EB33F5u, "sceAtracReleaseAtracID");
    hle.declare_name("sceAtrac3plus", 0x6A8C3CD5u, "sceAtracDecodeData");
    hle.declare_name("sceAtrac3plus", 0x780F88D1u, "sceAtracGetAtracID");
    hle.declare_name("sceAtrac3plus", 0x868120B5u, "sceAtracSetLoopNum");
    hle.declare_name("sceAtrac3plus", 0x9AE849A7u, "sceAtracGetRemainFrame");
    hle.declare_name("sceAtrac3plus", 0xA2BBA8BEu, "sceAtracGetSoundSample");
    hle.declare_name("sceAtrac3plus", 0xB3B5D042u, "sceAtracGetOutputChannel");
    hle.declare_name("sceAtrac3plus", 0xECA32A99u, "sceAtracIsSecondBufferNeeded");
    hle.declare_name("sceMpeg", 0x682A619Bu, "sceMpegInit");
    hle.declare_name("sceMpeg", 0x874624D6u, "sceMpegFinish");
    hle.declare_name("scePsmfPlayer", 0x1078C008u, "scePsmfPlayerStop");
    hle.declare_name("scePsmfPlayer", 0x1E57A8E7u, "scePsmfPlayerConfigPlayer");
    hle.declare_name("scePsmfPlayer", 0x235D8787u, "scePsmfPlayerCreate");
    hle.declare_name("scePsmfPlayer", 0x3D6D25A9u, "scePsmfPlayerSetPsmf");
    hle.declare_name("scePsmfPlayer", 0x3ED62233u, "scePsmfPlayerGetCurrentPts");
    hle.declare_name("scePsmfPlayer", 0x46F61F8Bu, "scePsmfPlayerGetVideoData");
    hle.declare_name("scePsmfPlayer", 0x95A84EE5u, "scePsmfPlayerStart");
    hle.declare_name("scePsmfPlayer", 0x9B71A274u, "scePsmfPlayerDelete");
    hle.declare_name("scePsmfPlayer", 0xA0B8CA55u, "scePsmfPlayerUpdate");
    hle.declare_name("scePsmfPlayer", 0xB9848A74u, "scePsmfPlayerGetAudioData");
    hle.declare_name("scePsmfPlayer", 0xDF089680u, "scePsmfPlayerGetPsmfInfo");
    hle.declare_name("scePsmfPlayer", 0xE792CD94u, "scePsmfPlayerReleasePsmf");
    hle.declare_name("scePsmfPlayer", 0xF8EF08A6u, "scePsmfPlayerGetCurrentStatus");
    hle.declare_name("sceUtility", 0x0251B134u, "sceUtilityScreenshotInitStart");
    hle.declare_name("sceUtility", 0x180F7B62u, "sceUtilityGamedataInstallAbort");
    hle.declare_name("sceUtility", 0x24AC31EBu, "sceUtilityGamedataInstallInitStart");
    hle.declare_name("sceUtility", 0x2AD8E239u, "sceUtilityMsgDialogInitStart");
    hle.declare_name("sceUtility", 0x32E32DCBu, "sceUtilityGamedataInstallShutdownStart");
    hle.declare_name("sceUtility", 0x3DFAEBA9u, "sceUtilityOskShutdownStart");
    hle.declare_name("sceUtility", 0x4928BD96u, "sceUtilityMsgDialogAbort");
    hle.declare_name("sceUtility", 0x4AECD179u, "sceUtilityGamedataInstallUpdate");
    hle.declare_name("sceUtility", 0x4B85C861u, "sceUtilityOskUpdate");
    hle.declare_name("sceUtility", 0x50C4CD57u, "sceUtilitySavedataInitStart");
    hle.declare_name("sceUtility", 0x67AF3428u, "sceUtilityMsgDialogShutdownStart");
    hle.declare_name("sceUtility", 0x8874DBE0u, "sceUtilitySavedataGetStatus");
    hle.declare_name("sceUtility", 0x95FC253Bu, "sceUtilityMsgDialogUpdate");
    hle.declare_name("sceUtility", 0x9790B33Cu, "sceUtilitySavedataShutdownStart");
    hle.declare_name("sceUtility", 0x9A1C91D7u, "sceUtilityMsgDialogGetStatus");
    hle.declare_name("sceUtility", 0xAB083EA9u, "sceUtilityScreenshotUpdate");
    hle.declare_name("sceUtility", 0xB57E95D9u, "sceUtilityGamedataInstallGetStatus");
    hle.declare_name("sceUtility", 0xD4B95FFBu, "sceUtilitySavedataUpdate");
    hle.declare_name("sceUtility", 0xD81957B7u, "sceUtilityScreenshotGetStatus");
    hle.declare_name("sceUtility", 0xE49BFE92u, "sceUtilityUnloadModule");
    hle.declare_name("sceUtility", 0xF3F76017u, "sceUtilityOskGetStatus");
    hle.declare_name("sceUtility", 0xF6269B82u, "sceUtilityOskInitStart");
    hle.declare_name("sceUtility", 0xF9E0008Cu, "sceUtilityScreenshotShutdownStart");
    hle.declare_name("sceOpenPSID", 0xC69BEBCEu, "sceOpenPSIDGetOpenPSID");
    hle.declare_name("sceSasCore", 0x019B25EBu, "__sceSasSetADSR");
    hle.declare_name("sceSasCore", 0x07F58C24u, "__sceSasGetAllEnvelopeHeights");
    hle.declare_name("sceSasCore", 0x267A6DD2u, "__sceSasRevParam");
    hle.declare_name("sceSasCore", 0x2C8E6AB3u, "__sceSasGetPauseFlag");
    hle.declare_name("sceSasCore", 0x33D4AB37u, "__sceSasRevType");
    hle.declare_name("sceSasCore", 0x42778A9Fu, "__sceSasInit");
    hle.declare_name("sceSasCore", 0x440CA7D8u, "__sceSasSetVolume");
    hle.declare_name("sceSasCore", 0x50A14DFCu, "__sceSasCoreWithMix");
    hle.declare_name("sceSasCore", 0x5F9529F6u, "__sceSasSetSL");
    hle.declare_name("sceSasCore", 0x68A46B95u, "__sceSasGetEndFlag");
    hle.declare_name("sceSasCore", 0x74AE582Au, "__sceSasGetEnvelopeHeight");
    hle.declare_name("sceSasCore", 0x76F01ACAu, "__sceSasSetKeyOn");
    hle.declare_name("sceSasCore", 0x787D04D5u, "__sceSasSetPause");
    hle.declare_name("sceSasCore", 0x99944089u, "__sceSasSetVoice");
    hle.declare_name("sceSasCore", 0x9EC3676Au, "__sceSasSetADSRmode");
    hle.declare_name("sceSasCore", 0xA0CF2FA4u, "__sceSasSetKeyOff");
    hle.declare_name("sceSasCore", 0xA3589D81u, "__sceSasCore");
    hle.declare_name("sceSasCore", 0xAD84D37Fu, "__sceSasSetPitch");
    hle.declare_name("sceSasCore", 0xB7660A23u, "__sceSasSetNoise");
    hle.declare_name("sceSasCore", 0xBD11B7C2u, "__sceSasGetGrain");
    hle.declare_name("sceSasCore", 0xCBCD4F79u, "__sceSasSetSimpleADSR");
    hle.declare_name("sceSasCore", 0xD1E0A01Eu, "__sceSasSetGrain");
    hle.declare_name("sceSasCore", 0xD5A229C9u, "__sceSasRevEVOL");
    hle.declare_name("sceSasCore", 0xE175EF66u, "__sceSasGetOutputmode");
    hle.declare_name("sceSasCore", 0xE1CD9561u, "__sceSasSetVoicePCM");
    hle.declare_name("sceSasCore", 0xE855BF76u, "__sceSasSetOutputmode");
    hle.declare_name("sceSasCore", 0xF983B186u, "__sceSasRevVON");
    hle.declare_name("sceUtility", 0xE49BFE92u, "sceUtilityUnloadModule");
}

} // namespace ff4_runner
