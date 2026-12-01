// sceUtility dialog and savedata HLE bindings for the standalone FF4 runner:
// MsgDialog, Savedata (modes 0-22 backed by --ms0/PSP/SAVEDATA), OSK,
// GamedataInstall, Screenshot, and UnloadModule.
//
// Portions adapted from external/yakumo/profiles/mhp3rd/host/hle/hle_utility.cpp
// and hle_savedata.cpp (MIT License), with savedata modes 11-22 matching PPSSPP's
// SceUtilitySavedataParam offsets.
#include "hle_common.hpp"
#include "hle/utility_store.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <array>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace ff4_runner {
namespace {

using utility::DialogLifecycle;

// ---------------------------------------------------------------------------
// pspUtilityMsgDialogParams offsets (after 0x30 common dialog header + 0x04 unknown)
namespace msg {
constexpr std::uint32_t kMode = 0x34u;
constexpr std::uint32_t kErrorValue = 0x38u;
constexpr std::uint32_t kMessage = 0x3Cu; // char[512]
constexpr std::uint32_t kOptions = 0x23Cu;
constexpr std::uint32_t kButtonPressed = 0x240u;
constexpr std::uint32_t kMinSizeWithOptions = 0x244u;

constexpr std::uint32_t kModeError = 0u;
constexpr std::uint32_t kOptionYesNo = 0x10u;
constexpr std::uint32_t kOptionDefaultNo = 0x100u;
constexpr std::uint32_t kButtonYes = 1u;
constexpr std::uint32_t kButtonNo = 2u;
} // namespace msg

// ---------------------------------------------------------------------------
// SceUtilitySavedataParam offsets
namespace sd {
constexpr std::uint32_t kMode = 0x30u;
constexpr std::uint32_t kBind = 0x34u;
constexpr std::uint32_t kOverwrite = 0x38u;
constexpr std::uint32_t kGameName = 0x3Cu;     // char[13]
constexpr std::uint32_t kSaveName = 0x4Cu;     // char[20]
constexpr std::uint32_t kSaveNameList = 0x60u; // char (*)[20]
constexpr std::uint32_t kFileName = 0x64u;     // char[13]
constexpr std::uint32_t kDataBuf = 0x74u;
constexpr std::uint32_t kDataBufSize = 0x78u;
constexpr std::uint32_t kDataSize = 0x7Cu;
constexpr std::uint32_t kTitle = 0x80u;          // char[128]
constexpr std::uint32_t kSavedataTitle = 0x100u; // char[128]
constexpr std::uint32_t kDetail = 0x180u;        // char[1024]
constexpr std::uint32_t kParentalLevel = 0x580u;
constexpr std::uint32_t kIcon0 = 0x584u;
constexpr std::uint32_t kIcon1 = 0x594u;
constexpr std::uint32_t kPic1 = 0x5A4u;
constexpr std::uint32_t kSnd0 = 0x5B4u;
constexpr std::uint32_t kMsFree = 0x5D0u;
constexpr std::uint32_t kMsData = 0x5D4u;
constexpr std::uint32_t kUtilityData = 0x5D8u;
constexpr std::uint32_t kIdList = 0x5F4u;
constexpr std::uint32_t kFileList = 0x5F8u;
constexpr std::uint32_t kSizeInfo = 0x5FCu;

enum Mode : std::uint32_t {
    kAutoLoad = 0,
    kAutoSave = 1,
    kLoad = 2,
    kSave = 3,
    kListLoad = 4,
    kListSave = 5,
    kListDelete = 6,
    kDelete = 7,
    kSizes = 8,
    kAutoDelete = 9,
    kSingleDelete = 10,
    kList = 11,
    kFiles = 12,
    kMakeDataSecure = 13,
    kMakeData = 14,
    kReadDataSecure = 15,
    kReadData = 16,
    kWriteDataSecure = 17,
    kWriteData = 18,
    kEraseSecure = 19,
    kErase = 20,
    kDeleteData = 21,
    kGetSize = 22,
};

constexpr std::uint32_t kOk = 0u;
constexpr std::uint32_t kLoadNoData = 0x80110307u;
constexpr std::uint32_t kLoadParam = 0x80110308u;
constexpr std::uint32_t kRwNoData = 0x80110327u;
constexpr std::uint32_t kDeleteNoData = 0x80110347u;
constexpr std::uint32_t kSaveAccessError = 0x80110385u;
constexpr std::uint32_t kSaveParam = 0x80110388u;
constexpr std::uint32_t kSizesNoData = 0x801103C7u;

constexpr std::uint32_t kClusterSize = 0x8000u;  // 32 KiB
constexpr std::uint32_t kFreeClusters = 0x8000u; // 1 GiB (fits signed 32-bit cleanly)

const char *mode_name(std::uint32_t mode) {
    static constexpr const char *kNames[] = {
        "AUTOLOAD",     "AUTOSAVE",       "LOAD",          "SAVE",       "LISTLOAD",
        "LISTSAVE",     "LISTDELETE",     "DELETE",        "SIZES",      "AUTODELETE",
        "SINGLEDELETE", "LIST",           "FILES",         "MAKEDATASEC","MAKEDATA",
        "READDATASEC",  "READDATA",       "WRITEDATASEC",  "WRITEDATA",  "ERASESEC",
        "ERASE",        "DELETEDATA",     "GETSIZE",
    };
    return mode < std::size(kNames) ? kNames[mode] : "UNKNOWN";
}
} // namespace sd

// ---------------------------------------------------------------------------
// SceUtilityOskParams offsets
namespace osk {
constexpr std::uint32_t kFieldCount = 0x30u;
constexpr std::uint32_t kFields = 0x34u;
constexpr std::uint32_t kState = 0x38u;
constexpr std::uint32_t kInitialText = 0x20u;
constexpr std::uint32_t kOutputLength = 0x24u;
constexpr std::uint32_t kOutputText = 0x28u;
constexpr std::uint32_t kResult = 0x2Cu;
constexpr std::uint32_t kResultUnchanged = 0u;
constexpr std::uint32_t kResultChanged = 2u;
} // namespace osk

struct UtilityState {
    std::filesystem::path memory_stick;
    bool windowed{false};
    DialogLifecycle msg_dialog;
    DialogLifecycle savedata_dialog;
    DialogLifecycle osk_dialog;
    std::uint32_t osk_params{};
    DialogLifecycle install_dialog;
    DialogLifecycle screenshot_dialog;
};

UtilityState &util_state() {
    static UtilityState state;
    return state;
}

void write_size_str(psprecomp::GuestMemory &mem, std::uint32_t addr, std::uint64_t kb) {
    const std::string text = (kb >= 1024u * 1024u) ? (std::to_string(kb / (1024u * 1024u)) + " GB")
                           : (kb >= 1024u)         ? (std::to_string(kb / 1024u) + " MB")
                                                   : (std::to_string(kb) + " KB");
    write_cstring(mem, addr, text, 8u);
}

void write_psp_date(psprecomp::GuestMemory &mem, std::uint32_t addr, const std::tm &tm) {
    mem.store16(addr + 0u, static_cast<std::uint16_t>(tm.tm_year + 1900));
    mem.store16(addr + 2u, static_cast<std::uint16_t>(tm.tm_mon + 1));
    mem.store16(addr + 4u, static_cast<std::uint16_t>(tm.tm_mday));
    mem.store16(addr + 6u, static_cast<std::uint16_t>(tm.tm_hour));
    mem.store16(addr + 8u, static_cast<std::uint16_t>(tm.tm_min));
    mem.store16(addr + 10u, static_cast<std::uint16_t>(tm.tm_sec));
    mem.store32(addr + 12u, 0u);
}

std::tm current_local_tm() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    return tm;
}

std::string read_save_name(const psprecomp::GuestMemory &mem, std::uint32_t addr) {
    std::string s = read_cstring(mem, addr, 20u);
    return s == "<>" ? std::string{} : s;
}

std::vector<std::string> read_save_name_list(const psprecomp::GuestMemory &mem, std::uint32_t list_addr) {
    std::vector<std::string> out;
    if (list_addr == 0u) return out;
    for (std::uint32_t i = 0u; i < 64u; ++i) {
        const std::uint32_t entry = list_addr + i * 20u;
        if (!mem.contains(entry, 1u) || mem.load8(entry) == 0u) break;
        out.push_back(read_save_name(mem, entry));
    }
    return out;
}

std::uint32_t sd_load(psprecomp::GuestMemory &mem, std::uint32_t params, const std::string &game,
                      const std::string &save, const std::string &file, bool rw_error) {
    const std::uint32_t buf = mem.load32(params + sd::kDataBuf);
    const std::uint32_t cap = mem.load32(params + sd::kDataBufSize);
    if (game.empty() || file.empty() || buf == 0u || !mem.contains(buf, cap)) return sd::kLoadParam;

    utility::SaveRecord rec;
    if (!utility::read_save_record(util_state().memory_stick, game, save, file, rec)) {
        return rw_error ? sd::kRwNoData : sd::kLoadNoData;
    }
    const std::uint32_t count = static_cast<std::uint32_t>(std::min<std::size_t>(rec.data.size(), cap));
    if (count > 0u) mem.copy_in(buf, std::span<const std::uint8_t>(rec.data.data(), count));
    mem.store32(params + sd::kDataSize, count);
    mem.store32(params + sd::kBind, 1021u);
    write_cstring(mem, params + sd::kTitle, rec.meta.title, 128u);
    write_cstring(mem, params + sd::kSavedataTitle, rec.meta.savedata_title, 128u);
    write_cstring(mem, params + sd::kDetail, rec.meta.detail, 1024u);
    mem.store8(params + sd::kParentalLevel, rec.meta.parental_level);
    return sd::kOk;
}

std::uint32_t sd_save(psprecomp::GuestMemory &mem, std::uint32_t params, const std::string &game,
                      const std::string &save, const std::string &file) {
    const std::uint32_t buf = mem.load32(params + sd::kDataBuf);
    const std::uint32_t size = mem.load32(params + sd::kDataSize);
    if (game.empty() || file.empty() || buf == 0u || !mem.contains(buf, size)) return sd::kSaveParam;

    utility::SaveRecord rec;
    rec.data.resize(size);
    if (size > 0u) mem.copy_out(buf, rec.data);
    rec.meta.title = read_cstring(mem, params + sd::kTitle, 128u);
    rec.meta.savedata_title = read_cstring(mem, params + sd::kSavedataTitle, 128u);
    rec.meta.detail = read_cstring(mem, params + sd::kDetail, 1024u);
    rec.meta.parental_level = mem.load8(params + sd::kParentalLevel);

    if (!utility::write_save_record(util_state().memory_stick, game, save, file, rec)) {
        return sd::kSaveAccessError;
    }
    return sd::kOk;
}

std::uint32_t sd_sizes(psprecomp::GuestMemory &mem, std::uint32_t params) {
    std::uint32_t outcome = sd::kOk;
    if (const std::uint32_t ms_free = mem.load32(params + sd::kMsFree);
        ms_free != 0u && mem.contains(ms_free, 20u)) {
        const std::uint64_t free_kb = static_cast<std::uint64_t>(sd::kClusterSize) * sd::kFreeClusters / 1024u;
        mem.store32(ms_free + 0u, sd::kClusterSize);
        mem.store32(ms_free + 4u, sd::kFreeClusters);
        mem.store32(ms_free + 8u, static_cast<std::uint32_t>(free_kb));
        write_size_str(mem, ms_free + 12u, free_kb);
    }
    if (const std::uint32_t ms_data = mem.load32(params + sd::kMsData);
        ms_data != 0u && mem.contains(ms_data, 64u)) {
        const std::string g = read_cstring(mem, ms_data + 0u, 13u);
        const std::string s = read_save_name(mem, ms_data + 16u);
        const std::uint64_t bytes = utility::save_folder_bytes(util_state().memory_stick, g, s);
        const std::uint32_t info = ms_data + 36u;
        const std::uint32_t clusters = static_cast<std::uint32_t>((bytes + sd::kClusterSize - 1u) / sd::kClusterSize);
        const std::uint64_t kb = (bytes + 1023u) / 1024u;
        mem.store32(info + 0u, clusters);
        mem.store32(info + 4u, static_cast<std::uint32_t>(kb));
        write_size_str(mem, info + 8u, kb);
        mem.store32(info + 16u, static_cast<std::uint32_t>(kb));
        write_size_str(mem, info + 20u, kb);
        if (bytes == 0u) outcome = sd::kSizesNoData;
    }
    if (const std::uint32_t needed = mem.load32(params + sd::kUtilityData);
        needed != 0u && mem.contains(needed, 28u)) {
        std::uint64_t bytes = mem.load32(params + sd::kDataSize) + 0x2010u;
        for (const std::uint32_t f : {sd::kIcon0, sd::kIcon1, sd::kPic1, sd::kSnd0}) {
            bytes += mem.load32(params + f + 8u);
        }
        const std::uint32_t clusters = static_cast<std::uint32_t>((bytes + sd::kClusterSize - 1u) / sd::kClusterSize);
        const std::uint64_t kb = static_cast<std::uint64_t>(clusters) * sd::kClusterSize / 1024u;
        mem.store32(needed + 0u, clusters);
        mem.store32(needed + 4u, static_cast<std::uint32_t>(kb));
        write_size_str(mem, needed + 8u, kb);
        mem.store32(needed + 16u, static_cast<std::uint32_t>(kb));
        write_size_str(mem, needed + 20u, kb);
    }
    return outcome;
}

std::uint32_t sd_list(psprecomp::GuestMemory &mem, std::uint32_t params, const std::string &game) {
    const std::uint32_t id_list = mem.load32(params + sd::kIdList);
    if (id_list == 0u || !mem.contains(id_list, 12u)) return sd::kOk;
    const std::uint32_t max_count = mem.load32(id_list + 0u);
    const std::uint32_t entries_addr = mem.load32(id_list + 8u);
    const auto base = util_state().memory_stick / "PSP" / "SAVEDATA";
    const auto now_tm = current_local_tm();
    std::uint32_t count = 0u;
    std::error_code ec;
    if (std::filesystem::is_directory(base, ec)) {
        for (const auto &ent : std::filesystem::directory_iterator(base, ec)) {
            if (!ent.is_directory(ec)) continue;
            const std::string dir_name = ent.path().filename().string();
            if (dir_name.size() < game.size() || dir_name.compare(0u, game.size(), game) != 0) continue;
            const std::string suffix = dir_name.substr(game.size());
            if (entries_addr != 0u && count < max_count && mem.contains(entries_addr + count * 72u, 72u)) {
                const std::uint32_t e = entries_addr + count * 72u;
                mem.store32(e + 0u, 0x11FFu);
                write_psp_date(mem, e + 4u, now_tm);
                write_psp_date(mem, e + 20u, now_tm);
                write_psp_date(mem, e + 36u, now_tm);
                write_cstring(mem, e + 52u, suffix, 20u);
            }
            ++count;
        }
    }
    mem.store32(id_list + 4u, std::min(count, max_count));
    return sd::kOk;
}

std::uint32_t sd_files(psprecomp::GuestMemory &mem, std::uint32_t params, const std::string &game,
                       const std::string &save) {
    const std::uint32_t fl = mem.load32(params + sd::kFileList);
    if (fl == 0u || !mem.contains(fl, 36u)) return sd::kOk;
    const std::uint32_t max_sec = mem.load32(fl + 0u);
    const std::uint32_t max_norm = mem.load32(fl + 4u);
    const std::uint32_t max_sys = mem.load32(fl + 8u);
    const std::uint32_t p_sec = mem.load32(fl + 24u);
    const std::uint32_t p_norm = mem.load32(fl + 28u);
    const std::uint32_t p_sys = mem.load32(fl + 32u);

    const auto dir = utility::save_folder(util_state().memory_stick, game, save);
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        mem.store32(fl + 12u, 0u);
        mem.store32(fl + 16u, 0u);
        mem.store32(fl + 20u, 0u);
        return sd::kLoadNoData;
    }

    const auto now_tm = current_local_tm();
    std::uint32_t n_sec = 0u, n_norm = 0u, n_sys = 0u;
    for (const auto &ent : std::filesystem::directory_iterator(dir, ec)) {
        if (!ent.is_regular_file(ec)) continue;
        const std::string name = ent.path().filename().string();
        if (name == "FF4_META.BIN") continue;
        const std::uint64_t fsz = ent.file_size(ec);
        const bool is_sys = (name == "PARAM.SFO" || name == "ICON0.PNG" || name == "ICON1.PMF" ||
                             name == "PIC1.PNG" || name == "SND0.AT3");
        auto emit = [&](std::uint32_t base, std::uint32_t cap, std::uint32_t &cnt) {
            if (base != 0u && cnt < cap && mem.contains(base + cnt * 80u, 80u)) {
                const std::uint32_t e = base + cnt * 80u;
                mem.store32(e + 0u, 0x21FFu);
                mem.store32(e + 4u, 0u);
                store64(mem, e + 8u, fsz);
                write_psp_date(mem, e + 16u, now_tm);
                write_psp_date(mem, e + 32u, now_tm);
                write_psp_date(mem, e + 48u, now_tm);
                write_cstring(mem, e + 64u, name, 16u);
            }
            ++cnt;
        };
        if (is_sys) {
            emit(p_sys, max_sys, n_sys);
        } else {
            emit(p_norm, max_norm, n_norm);
            emit(p_sec, max_sec, n_sec);
        }
    }
    mem.store32(fl + 12u, std::min(n_sec, max_sec));
    mem.store32(fl + 16u, std::min(n_norm, max_norm));
    mem.store32(fl + 20u, std::min(n_sys, max_sys));
    return sd::kOk;
}

std::uint32_t sd_getsize(psprecomp::GuestMemory &mem, std::uint32_t params) {
    const std::uint32_t si = mem.load32(params + sd::kSizeInfo);
    if (si == 0u || !mem.contains(si, 60u)) return sd::kOk;
    const std::uint32_t n_sec = mem.load32(si + 0u);
    const std::uint32_t n_norm = mem.load32(si + 4u);
    const std::uint32_t p_sec = mem.load32(si + 8u);
    const std::uint32_t p_norm = mem.load32(si + 12u);
    std::uint64_t needed = 2ull * sd::kClusterSize;
    auto add_list = [&](std::uint32_t ptr, std::uint32_t cnt) {
        if (ptr == 0u) return;
        for (std::uint32_t i = 0u; i < cnt && mem.contains(ptr + i * 24u, 8u); ++i) {
            const std::uint64_t sz = load64(mem, ptr + i * 24u);
            needed += ((sz + sd::kClusterSize - 1u) / sd::kClusterSize) * sd::kClusterSize;
        }
    };
    add_list(p_sec, n_sec);
    add_list(p_norm, n_norm);
    const std::uint64_t free_kb = static_cast<std::uint64_t>(sd::kClusterSize) * sd::kFreeClusters / 1024u;
    const std::uint64_t need_kb = needed / 1024u;
    mem.store32(si + 16u, sd::kClusterSize);
    mem.store32(si + 20u, sd::kFreeClusters);
    mem.store32(si + 24u, static_cast<std::uint32_t>(free_kb));
    write_size_str(mem, si + 28u, free_kb);
    mem.store32(si + 36u, static_cast<std::uint32_t>(need_kb));
    write_size_str(mem, si + 40u, need_kb);
    mem.store32(si + 48u, static_cast<std::uint32_t>(need_kb));
    write_size_str(mem, si + 52u, need_kb);
    return sd::kOk;
}

std::uint32_t execute_savedata(psprecomp::GuestMemory &mem, std::uint32_t params) {
    const std::uint32_t mode = mem.load32(params + sd::kMode);
    const std::string game = read_cstring(mem, params + sd::kGameName, 13u);
    const std::string save = read_save_name(mem, params + sd::kSaveName);
    const std::string file = read_cstring(mem, params + sd::kFileName, 13u);

    std::cout << "[savedata] mode=" << sd::mode_name(mode) << "(" << mode << ")"
              << " game=\"" << game << "\" save=\"" << save << "\" file=\"" << file << "\"\n";

    auto pick_list = [&](bool must_exist) -> std::optional<std::string> {
        const auto names = read_save_name_list(mem, mem.load32(params + sd::kSaveNameList));
        for (const auto &n : names) {
            if (!must_exist || utility::save_exists(util_state().memory_stick, game, n, file)) return n;
        }
        if (!must_exist) return save;
        return std::nullopt;
    };

    std::uint32_t res = sd::kLoadParam;
    switch (mode) {
    case sd::kAutoLoad:
    case sd::kLoad:
        res = sd_load(mem, params, game, save, file, false);
        break;
    case sd::kReadDataSecure:
    case sd::kReadData:
        res = sd_load(mem, params, game, save, file, true);
        break;
    case sd::kAutoSave:
    case sd::kSave:
    case sd::kMakeDataSecure:
    case sd::kMakeData:
    case sd::kWriteDataSecure:
    case sd::kWriteData:
        res = sd_save(mem, params, game, save, file);
        break;
    case sd::kListLoad: {
        const auto chosen = pick_list(true);
        if (!chosen) {
            res = sd::kLoadNoData;
        } else {
            write_cstring(mem, params + sd::kSaveName, *chosen, 20u);
            res = sd_load(mem, params, game, *chosen, file, false);
        }
        break;
    }
    case sd::kListSave: {
        const auto chosen = pick_list(false);
        const std::string target = chosen.value_or(save);
        write_cstring(mem, params + sd::kSaveName, target, 20u);
        res = sd_save(mem, params, game, target, file);
        break;
    }
    case sd::kListDelete: {
        const auto chosen = pick_list(true);
        if (!chosen) {
            res = sd::kDeleteNoData;
        } else {
            write_cstring(mem, params + sd::kSaveName, *chosen, 20u);
            res = utility::delete_save_folder(util_state().memory_stick, game, *chosen) ? sd::kOk
                                                                                        : sd::kDeleteNoData;
        }
        break;
    }
    case sd::kDelete:
    case sd::kAutoDelete:
    case sd::kSingleDelete:
    case sd::kEraseSecure:
    case sd::kErase:
    case sd::kDeleteData:
        res = utility::delete_save_folder(util_state().memory_stick, game, save) ? sd::kOk : sd::kDeleteNoData;
        break;
    case sd::kSizes:
        res = sd_sizes(mem, params);
        break;
    case sd::kList:
        res = sd_list(mem, params, game);
        break;
    case sd::kFiles:
        res = sd_files(mem, params, game, save);
        break;
    case sd::kGetSize:
        res = sd_getsize(mem, params);
        break;
    default:
        std::cerr << "[savedata] unsupported mode=" << mode << "\n";
        res = sd::kLoadParam;
        break;
    }
    std::cout << "[savedata] -> result=" << psprecomp::hex32(res) << "\n";
    return res;
}

} // namespace

void register_utility(HleRegistrar &hle, const std::filesystem::path &memory_stick, bool windowed) {
    util_state() = UtilityState{};
    util_state().memory_stick = memory_stick;
    util_state().windowed = windowed;

    // -----------------------------------------------------------------------
    // sceUtilityUnloadModule
    hle.add("sceUtility", 0xE49BFE92u, "sceUtilityUnloadModule", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t id = arg(ctx, 0);
        system_state().loaded_utility_modules.erase(id);
        kernel().finish(ctx, 0u);
    });

    // -----------------------------------------------------------------------
    // sceUtilityMsgDialog*
    hle.add("sceUtility", 0x2AD8E239u, "sceUtilityMsgDialogInitStart", [](Runtime &rt, AllegrexContext &ctx) {
        auto &mem = rt.memory();
        const std::uint32_t params = arg(ctx, 0);
        if (params == 0u || !mem.contains(params, 0x40u)) {
            kernel().finish(ctx, error::kIllegalAddr);
            return;
        }
        const std::uint32_t size = mem.load32(params + utility::common::kSizeOffset);
        const std::uint32_t mode = mem.load32(params + msg::kMode);
        const std::uint32_t err_val = mem.load32(params + msg::kErrorValue);
        const std::uint32_t options =
            (size >= msg::kMinSizeWithOptions && mem.contains(params + msg::kOptions, 4u))
                ? mem.load32(params + msg::kOptions)
                : 0u;
        const std::string text = (mode == msg::kModeError) ? std::string{} : read_cstring(mem, params + msg::kMessage, 512u);

        const bool yes_no = (options & msg::kOptionYesNo) != 0u;
        const bool default_no = (options & msg::kOptionDefaultNo) != 0u;
        // Respect DEFAULTNO on Yes/No prompts (e.g. optional Data Install prompt -> "No" proceeds to game);
        // otherwise confirm ("OK" / "Yes").
        const std::uint32_t button = (yes_no && default_no) ? msg::kButtonNo : msg::kButtonYes;

        std::cout << "[msgdialog] InitStart params=" << psprecomp::hex32(params)
                  << " size=" << psprecomp::hex32(size)
                  << " mode=" << mode
                  << " error=" << psprecomp::hex32(err_val)
                  << " options=" << psprecomp::hex32(options)
                  << " msg=\"" << text << "\""
                  << " -> button=" << (button == msg::kButtonYes ? "YES/OK(1)" : "NO(2)") << "\n";

        if (size >= msg::kMinSizeWithOptions && mem.contains(params + msg::kButtonPressed, 4u)) {
            mem.store32(params + msg::kButtonPressed, button);
        }
        mem.store32(params + utility::common::kResultOffset, 0u);
        util_state().msg_dialog.start();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x95FC253Bu, "sceUtilityMsgDialogUpdate", [](Runtime &, AllegrexContext &ctx) {
        (void)util_state().msg_dialog.poll();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x9A1C91D7u, "sceUtilityMsgDialogGetStatus",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, util_state().msg_dialog.poll()); });
    hle.add("sceUtility", 0x67AF3428u, "sceUtilityMsgDialogShutdownStart", [](Runtime &, AllegrexContext &ctx) {
        if (!util_state().msg_dialog.active()) {
            kernel().finish(ctx, utility::kErrorInvalidStatus);
            return;
        }
        (void)util_state().msg_dialog.shutdown();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x4928BD96u, "sceUtilityMsgDialogAbort", [](Runtime &, AllegrexContext &ctx) {
        util_state().msg_dialog.abort();
        kernel().finish(ctx, 0u);
    });

    // -----------------------------------------------------------------------
    // sceUtilitySavedata*
    hle.add("sceUtility", 0x50C4CD57u, "sceUtilitySavedataInitStart", [](Runtime &rt, AllegrexContext &ctx) {
        auto &mem = rt.memory();
        const std::uint32_t params = arg(ctx, 0);
        if (params == 0u || !mem.contains(params, 0x80u)) {
            kernel().finish(ctx, error::kIllegalAddr);
            return;
        }
        const std::uint32_t outcome = execute_savedata(mem, params);
        mem.store32(params + utility::common::kResultOffset, outcome);
        util_state().savedata_dialog.start();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0xD4B95FFBu, "sceUtilitySavedataUpdate", [](Runtime &, AllegrexContext &ctx) {
        (void)util_state().savedata_dialog.poll();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x8874DBE0u, "sceUtilitySavedataGetStatus",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, util_state().savedata_dialog.poll()); });
    hle.add("sceUtility", 0x9790B33Cu, "sceUtilitySavedataShutdownStart", [](Runtime &, AllegrexContext &ctx) {
        if (!util_state().savedata_dialog.active()) {
            kernel().finish(ctx, utility::kErrorInvalidStatus);
            return;
        }
        (void)util_state().savedata_dialog.shutdown();
        kernel().finish(ctx, 0u);
    });

    // -----------------------------------------------------------------------
    // sceUtilityOsk*
    hle.add("sceUtility", 0xF6269B82u, "sceUtilityOskInitStart", [](Runtime &rt, AllegrexContext &ctx) {
        auto &mem = rt.memory();
        const std::uint32_t params = arg(ctx, 0);
        if (util_state().osk_dialog.active()) {
            kernel().finish(ctx, utility::kErrorInvalidStatus);
            return;
        }
        util_state().osk_params = params;
        if (params != 0u && mem.contains(params, 0x3Cu)) {
            const std::uint32_t count = mem.load32(params + osk::kFieldCount);
            const std::uint32_t field = mem.load32(params + osk::kFields);
            if (count > 0u && field != 0u && mem.contains(field, 0x34u)) {
                const std::uint32_t init_ptr = mem.load32(field + osk::kInitialText);
                const std::uint32_t out_len = mem.load32(field + osk::kOutputLength);
                const std::uint32_t out_ptr = mem.load32(field + osk::kOutputText);
                if (out_ptr != 0u && out_len > 0u && mem.contains(out_ptr, out_len * 2u)) {
                    if (init_ptr != 0u && mem.contains(init_ptr, 2u)) {
                        for (std::uint32_t i = 0u; i + 1u < out_len; ++i) {
                            const std::uint16_t ch = mem.load16(init_ptr + i * 2u);
                            mem.store16(out_ptr + i * 2u, ch);
                            if (ch == 0u) break;
                            mem.store16(out_ptr + (i + 1u) * 2u, 0u);
                        }
                        mem.store32(field + osk::kResult, osk::kResultUnchanged);
                    } else {
                        const char *def = "Cecil";
                        std::uint32_t i = 0u;
                        for (; def[i] != '\0' && i + 1u < out_len; ++i) {
                            mem.store16(out_ptr + i * 2u, static_cast<std::uint16_t>(def[i]));
                        }
                        mem.store16(out_ptr + i * 2u, 0u);
                        mem.store32(field + osk::kResult, osk::kResultChanged);
                    }
                }
            }
            mem.store32(params + utility::common::kResultOffset, 0u);
            mem.store32(params + osk::kState, utility::status::kInit);
        }
        util_state().osk_dialog.start();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x4B85C861u, "sceUtilityOskUpdate", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t st = util_state().osk_dialog.poll();
        if (util_state().osk_params != 0u) rt.memory().store32(util_state().osk_params + osk::kState, st);
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0xF3F76017u, "sceUtilityOskGetStatus", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t st = util_state().osk_dialog.poll();
        if (util_state().osk_params != 0u) rt.memory().store32(util_state().osk_params + osk::kState, st);
        kernel().finish(ctx, st);
    });
    hle.add("sceUtility", 0x3DFAEBA9u, "sceUtilityOskShutdownStart", [](Runtime &rt, AllegrexContext &ctx) {
        if (!util_state().osk_dialog.active()) {
            kernel().finish(ctx, utility::kErrorInvalidStatus);
            return;
        }
        (void)util_state().osk_dialog.shutdown();
        if (util_state().osk_params != 0u) {
            rt.memory().store32(util_state().osk_params + osk::kState, utility::status::kFinished);
        }
        kernel().finish(ctx, 0u);
    });

    // -----------------------------------------------------------------------
    // sceUtilityGamedataInstall*
    hle.add("sceUtility", 0x24AC31EBu, "sceUtilityGamedataInstallInitStart", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t params = arg(ctx, 0);
        std::cout << "[gamedata-install] InitStart params=" << psprecomp::hex32(params) << " (skipped/not needed)\n";
        if (params != 0u && rt.memory().contains(params, 0x20u)) {
            rt.memory().store32(params + utility::common::kResultOffset, 0u);
        }
        util_state().install_dialog.start();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x4AECD179u, "sceUtilityGamedataInstallUpdate", [](Runtime &, AllegrexContext &ctx) {
        (void)util_state().install_dialog.poll();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0xB57E95D9u, "sceUtilityGamedataInstallGetStatus",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, util_state().install_dialog.poll()); });
    hle.add("sceUtility", 0x32E32DCBu, "sceUtilityGamedataInstallShutdownStart", [](Runtime &, AllegrexContext &ctx) {
        if (!util_state().install_dialog.active()) {
            kernel().finish(ctx, utility::kErrorInvalidStatus);
            return;
        }
        (void)util_state().install_dialog.shutdown();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0x180F7B62u, "sceUtilityGamedataInstallAbort", [](Runtime &, AllegrexContext &ctx) {
        util_state().install_dialog.abort();
        kernel().finish(ctx, 0u);
    });

    // -----------------------------------------------------------------------
    // sceUtilityScreenshot*
    hle.add("sceUtility", 0x0251B134u, "sceUtilityScreenshotInitStart", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t params = arg(ctx, 0);
        if (params != 0u && rt.memory().contains(params, 0x20u)) {
            rt.memory().store32(params + utility::common::kResultOffset, 0u);
        }
        util_state().screenshot_dialog.start();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0xAB083EA9u, "sceUtilityScreenshotUpdate", [](Runtime &, AllegrexContext &ctx) {
        (void)util_state().screenshot_dialog.poll();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUtility", 0xD81957B7u, "sceUtilityScreenshotGetStatus",
            [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, util_state().screenshot_dialog.poll()); });
    hle.add("sceUtility", 0xF9E0008Cu, "sceUtilityScreenshotShutdownStart", [](Runtime &, AllegrexContext &ctx) {
        if (!util_state().screenshot_dialog.active()) {
            kernel().finish(ctx, utility::kErrorInvalidStatus);
            return;
        }
        (void)util_state().screenshot_dialog.shutdown();
        kernel().finish(ctx, 0u);
    });
}

} // namespace ff4_runner
