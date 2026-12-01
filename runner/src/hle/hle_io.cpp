// IoFileMgrForUser and sceUmdUser HLE bindings for the standalone FF4 runner.
// Adapted in part from Yakumo's MIT-licensed MHP3rd IO HLE
// (external/yakumo/profiles/mhp3rd/host/hle/hle_io.cpp, MIT License),
// preserving FF4's verified Memory Stick devctl and UMD activation contracts.
#include "hle_common.hpp"
#include "kernel/iso_image.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <ctime>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <vector>

namespace ff4_runner {
namespace {

namespace io_error {
constexpr std::uint32_t kFileNotFound = 0x80010002u;
constexpr std::uint32_t kBadFileDescriptor = 0x80010009u;
constexpr std::uint32_t kDeviceNotFound = 0x80010013u;
constexpr std::uint32_t kInvalidArgument = 0x80010016u;
constexpr std::uint32_t kReadOnly = 0x8001001Eu;
} // namespace io_error

constexpr std::uint32_t kOpenWrite = 0x0002u;
constexpr std::uint32_t kOpenAppend = 0x0100u;
constexpr std::uint32_t kOpenCreate = 0x0200u;
constexpr std::uint32_t kOpenTruncate = 0x0400u;

enum class Device { Disc, MemoryStick, Unknown };

struct OpenFile {
    enum class Kind { Disc, Host, Directory } kind{};
    std::string path;
    std::uint64_t disc_offset{};
    std::uint64_t size{};
    std::uint64_t position{};
    std::unique_ptr<std::fstream> host;
    bool has_async_result{false};
    std::int64_t async_result{0};
    bool close_after_async{false};
};

struct OpenDir {
    std::vector<std::pair<std::string, bool>> entries; // (name, is_dir)
    std::vector<std::uint64_t> sizes;
    std::vector<std::uint32_t> lbas;
    std::size_t index{0u};
};

struct IoState {
    std::unique_ptr<IsoImage> disc;
    std::filesystem::path memory_stick;
    bool trace{false};
    std::map<std::uint32_t, OpenFile> files;
    std::map<std::uint32_t, OpenDir> dirs;
    std::uint32_t next_fd{3u};
    std::vector<SceUID> ms_callbacks;

    // UMD state
    std::optional<SceUID> umd_callback;
    std::uint32_t umd_drive_stat{0x02u}; // PSP_UMD_PRESENT
    bool umd_activated{false};
    bool umd_replace_prohibited{false};
};

IoState &io() {
    static IoState state;
    return state;
}

struct SplitPath {
    Device device{Device::Unknown};
    std::string path;
};

SplitPath split_path(const std::string &full) {
    SplitPath result;
    const auto colon = full.find(':');
    std::string device = colon == std::string::npos ? "disc0" : full.substr(0, colon);
    std::transform(device.begin(), device.end(), device.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (device == "disc0" || device == "umd0" || device == "umd1" || device == "isofs0")
        result.device = Device::Disc;
    else if (device == "ms0" || device == "fatms0")
        result.device = Device::MemoryStick;

    std::string rest = colon == std::string::npos ? full : full.substr(colon + 1u);
    std::replace(rest.begin(), rest.end(), '\\', '/');
    std::vector<std::string> parts;
    std::size_t start = 0u;
    while (start <= rest.size()) {
        const auto end = rest.find('/', start);
        std::string part = rest.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (part == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        if (end == std::string::npos) break;
        start = end + 1u;
    }
    for (std::size_t i = 0; i < parts.size(); ++i) result.path += (i == 0 ? "" : "/") + parts[i];
    return result;
}

std::optional<std::pair<std::uint64_t, std::uint64_t>> parse_lbn_path(const std::string &path) {
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto lbn = lower.find("sce_lbn");
    const auto size = lower.find("_size");
    if (lbn != 0u || size == std::string::npos) return std::nullopt;
    const auto parse = [](const std::string &text) -> std::optional<std::uint64_t> {
        std::string digits = text;
        int base = 10;
        if (digits.starts_with("0x")) {
            digits = digits.substr(2);
            base = 16;
        }
        std::uint64_t value{};
        const auto [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), value, base);
        if (ec != std::errc{} || ptr != digits.data() + digits.size()) return std::nullopt;
        return value;
    };
    const auto sector = parse(lower.substr(7, size - 7));
    const auto length = parse(lower.substr(size + 5));
    if (!sector || !length) return std::nullopt;
    return std::make_pair(*sector, *length);
}

std::filesystem::path host_path(const std::string &path) { return io().memory_stick / path; }

void write_date_time(psprecomp::GuestMemory &memory, std::uint32_t address, std::time_t time) {
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    memory.store16(address + 0u, static_cast<std::uint16_t>(tm.tm_year + 1900));
    memory.store16(address + 2u, static_cast<std::uint16_t>(tm.tm_mon + 1));
    memory.store16(address + 4u, static_cast<std::uint16_t>(tm.tm_mday));
    memory.store16(address + 6u, static_cast<std::uint16_t>(tm.tm_hour));
    memory.store16(address + 8u, static_cast<std::uint16_t>(tm.tm_min));
    memory.store16(address + 10u, static_cast<std::uint16_t>(tm.tm_sec));
    memory.store32(address + 12u, 0u);
}

void write_stat(psprecomp::GuestMemory &memory, std::uint32_t address, bool directory,
                std::uint64_t size, std::uint32_t lba) {
    memory.zero(address, 88u);
    memory.store32(address + 0u, (directory ? 0x1000u : 0x2000u) | 0x1FFu);
    memory.store32(address + 4u, (directory ? 0x10u : 0x20u) | 0x7u);
    store64(memory, address + 8u, size);
    const std::time_t now = std::time(nullptr);
    write_date_time(memory, address + 16u, now);
    write_date_time(memory, address + 32u, now);
    write_date_time(memory, address + 48u, now);
    memory.store32(address + 64u, lba);
}

std::int64_t open_file_impl(const std::string &full_path, std::uint32_t flags) {
    const SplitPath split = split_path(full_path);
    OpenFile file;
    file.path = full_path;
    if (split.device == Device::Disc) {
        if (!io().disc) return static_cast<std::int32_t>(io_error::kDeviceNotFound);
        if ((flags & kOpenWrite) != 0u) return static_cast<std::int32_t>(io_error::kReadOnly);
        if (const auto lbn = parse_lbn_path(split.path)) {
            file.kind = OpenFile::Kind::Disc;
            file.disc_offset = lbn->first * IsoImage::kSectorSize;
            file.size = lbn->second;
        } else if (split.path.empty()) {
            file.kind = OpenFile::Kind::Disc;
            file.size = io().disc->size_bytes();
        } else if (const auto entry = io().disc->find(split.path)) {
            file.kind = entry->directory ? OpenFile::Kind::Directory : OpenFile::Kind::Disc;
            file.disc_offset = static_cast<std::uint64_t>(entry->lba) * IsoImage::kSectorSize;
            file.size = entry->size;
        } else {
            return static_cast<std::int32_t>(io_error::kFileNotFound);
        }
    } else if (split.device == Device::MemoryStick) {
        const auto path = host_path(split.path);
        std::error_code ec;
        const bool exists = std::filesystem::exists(path, ec);
        if (!exists && (flags & kOpenCreate) == 0u) return static_cast<std::int32_t>(io_error::kFileNotFound);
        std::ios::openmode mode = std::ios::binary | std::ios::in;
        if ((flags & kOpenWrite) != 0u) {
            std::filesystem::create_directories(path.parent_path(), ec);
            mode |= std::ios::out;
            if (!exists || (flags & kOpenTruncate) != 0u) mode |= std::ios::trunc;
            if ((flags & kOpenAppend) != 0u) mode |= std::ios::app;
        }
        file.kind = OpenFile::Kind::Host;
        file.host = std::make_unique<std::fstream>(path, mode);
        if (!*file.host) return static_cast<std::int32_t>(io_error::kFileNotFound);
        file.size = std::filesystem::exists(path, ec) ? std::filesystem::file_size(path, ec) : 0u;
    } else {
        return static_cast<std::int32_t>(io_error::kDeviceNotFound);
    }
    const std::uint32_t fd = io().next_fd++;
    io().files.emplace(fd, std::move(file));
    return fd;
}

std::int64_t read_file_impl(Runtime &rt, std::uint32_t fd, std::uint32_t dst, std::uint32_t size) {
    auto found = io().files.find(fd);
    if (found == io().files.end()) return static_cast<std::int32_t>(io_error::kBadFileDescriptor);
    if (size == 0u) return 0;
    if (!rt.memory().contains(dst, size)) return static_cast<std::int32_t>(io_error::kInvalidArgument);
    OpenFile &file = found->second;
    std::vector<std::uint8_t> buffer(size);
    std::size_t got = 0u;
    if (file.kind == OpenFile::Kind::Disc) {
        if (!io().disc || file.position >= file.size) return 0;
        const std::size_t to_read =
            static_cast<std::size_t>(std::min<std::uint64_t>(size, file.size - file.position));
        got = io().disc->read(file.disc_offset + file.position,
                              std::span<std::uint8_t>(buffer.data(), to_read));
    } else if (file.kind == OpenFile::Kind::Host) {
        file.host->clear();
        file.host->seekg(static_cast<std::streamoff>(file.position));
        file.host->read(reinterpret_cast<char *>(buffer.data()), static_cast<std::streamsize>(size));
        got = static_cast<std::size_t>(file.host->gcount());
        file.host->clear();
    }
    file.position += got;
    if (got != 0u) rt.memory().copy_in(dst, std::span<const std::uint8_t>(buffer.data(), got));
    return static_cast<std::int64_t>(got);
}

std::int64_t write_file_impl(Runtime &rt, std::uint32_t fd, std::uint32_t src, std::uint32_t size) {
    if (fd == 1u || fd == 2u) {
        std::string text;
        text.reserve(size);
        for (std::uint32_t i = 0; i < size; ++i) text.push_back(static_cast<char>(rt.memory().load8(src + i)));
        if (fd == 1u)
            std::cout << "[stdout] " << text;
        else
            std::cerr << "[stderr] " << text;
        return static_cast<std::int64_t>(size);
    }
    auto found = io().files.find(fd);
    if (found == io().files.end()) return static_cast<std::int32_t>(io_error::kBadFileDescriptor);
    OpenFile &file = found->second;
    if (file.kind != OpenFile::Kind::Host) return static_cast<std::int32_t>(io_error::kReadOnly);
    if (!rt.memory().contains(src, size)) return static_cast<std::int32_t>(io_error::kInvalidArgument);
    std::vector<std::uint8_t> buffer(size);
    rt.memory().copy_out(src, buffer);
    file.host->clear();
    file.host->seekp(static_cast<std::streamoff>(file.position));
    file.host->write(reinterpret_cast<const char *>(buffer.data()), static_cast<std::streamsize>(size));
    file.host->flush();
    file.position += size;
    file.size = std::max(file.size, file.position);
    return static_cast<std::int64_t>(size);
}

std::int64_t lseek_file_impl(std::uint32_t fd, std::int64_t offset, std::uint32_t whence) {
    auto found = io().files.find(fd);
    if (found == io().files.end()) return static_cast<std::int32_t>(io_error::kBadFileDescriptor);
    OpenFile &file = found->second;
    std::int64_t target = 0;
    if (whence == 0u)
        target = offset;
    else if (whence == 1u)
        target = static_cast<std::int64_t>(file.position) + offset;
    else if (whence == 2u)
        target = static_cast<std::int64_t>(file.size) + offset;
    else
        return static_cast<std::int32_t>(io_error::kInvalidArgument);
    if (target < 0) return static_cast<std::int32_t>(io_error::kInvalidArgument);
    file.position = static_cast<std::uint64_t>(target);
    return target;
}

} // namespace

GuestFileSlice resolve_guest_file_slice(const std::string &psp_path) {
    GuestFileSlice slice{};
    const SplitPath split = split_path(psp_path);
    if (split.device == Device::Disc) {
        if (!io().disc) return slice;
        if (const auto lbn = parse_lbn_path(split.path)) {
            slice.valid = true;
            slice.is_disc = true;
            slice.disc_offset = lbn->first * IsoImage::kSectorSize;
            slice.size = lbn->second;
            return slice;
        }
        if (const auto entry = io().disc->find(split.path); entry && !entry->directory) {
            slice.valid = true;
            slice.is_disc = true;
            slice.disc_offset = static_cast<std::uint64_t>(entry->lba) * IsoImage::kSectorSize;
            slice.size = entry->size;
            return slice;
        }
    } else if (split.device == Device::MemoryStick) {
        const auto path = host_path(split.path);
        std::error_code ec;
        if (std::filesystem::is_regular_file(path, ec)) {
            slice.valid = true;
            slice.is_disc = false;
            slice.host_path = path;
            slice.size = std::filesystem::file_size(path, ec);
            return slice;
        }
    }
    return slice;
}

std::size_t read_disc_slice(std::uint64_t offset, std::span<std::uint8_t> output) {
    if (!io().disc) return 0u;
    return io().disc->read(offset, output);
}

void register_io(HleRegistrar &hle, const std::filesystem::path &disc_image,
                 const std::filesystem::path &memory_stick, bool trace_io) {
    io() = IoState{};
    io().trace = trace_io || (std::getenv("FF4_TRACE_IO") != nullptr);
    if (!disc_image.empty()) io().disc = std::make_unique<IsoImage>(disc_image);
    io().memory_stick = memory_stick;
    if (!memory_stick.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(memory_stick, ec);
    }

    // Synchronous IoFileMgrForUser
    hle.add("IoFileMgrForUser", 0x109F50BCu, "sceIoOpen", [](Runtime &rt, AllegrexContext &ctx) {
        const std::string path = read_cstring(rt.memory(), arg(ctx, 0), 256u);
        const std::int64_t fd = open_file_impl(path, arg(ctx, 1));
        if (io().trace) {
            std::cerr << "[io] open \"" << path << "\" flags=" << psprecomp::hex32(arg(ctx, 1))
                      << " -> " << psprecomp::hex32(static_cast<std::uint32_t>(fd)) << "\n";
        }
        kernel().finish(ctx, static_cast<std::uint32_t>(fd));
    });
    hle.add("IoFileMgrForUser", 0x810C4BC3u, "sceIoClose", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        const bool erased = io().files.erase(fd) != 0u;
        kernel().finish(ctx, erased ? 0u : io_error::kBadFileDescriptor);
    });
    hle.add("IoFileMgrForUser", 0x6A638D83u, "sceIoRead", [](Runtime &rt, AllegrexContext &ctx) {
        const std::int64_t result = read_file_impl(rt, arg(ctx, 0), arg(ctx, 1), arg(ctx, 2));
        if (io().trace) {
            std::cerr << "[io] read fd=" << arg(ctx, 0) << " dst=" << psprecomp::hex32(arg(ctx, 1))
                      << " len=" << arg(ctx, 2) << " -> " << result << "\n";
        }
        kernel().finish(ctx, static_cast<std::uint32_t>(result));
    });
    hle.add("IoFileMgrForUser", 0x42EC03ACu, "sceIoWrite", [](Runtime &rt, AllegrexContext &ctx) {
        const std::int64_t result = write_file_impl(rt, arg(ctx, 0), arg(ctx, 1), arg(ctx, 2));
        kernel().finish(ctx, static_cast<std::uint32_t>(result));
    });
    hle.add("IoFileMgrForUser", 0x27EB27B8u, "sceIoLseek", [](Runtime &, AllegrexContext &ctx) {
        // PSP EABI: (fd in a0, padding in a1, 64-bit offset in a2:a3, whence in t0)
        const std::int64_t offset = static_cast<std::int64_t>(arg64(ctx, 2));
        const std::int64_t result = lseek_file_impl(arg(ctx, 0), offset, arg(ctx, 4));
        kernel().finish64(ctx, static_cast<std::uint64_t>(result));
    });
    hle.add("IoFileMgrForUser", 0xACE946E8u, "sceIoGetstat", [](Runtime &rt, AllegrexContext &ctx) {
        const std::string full = read_cstring(rt.memory(), arg(ctx, 0), 256u);
        const std::uint32_t out = arg(ctx, 1);
        if ((out & 3u) != 0u || !rt.memory().contains(out, 88u)) {
            kernel().finish(ctx, io_error::kInvalidArgument);
            return;
        }
        const SplitPath split = split_path(full);
        std::uint32_t result = io_error::kFileNotFound;
        if (split.device == Device::Disc) {
            if (!io().disc) {
                result = io_error::kDeviceNotFound;
            } else if (const auto entry = io().disc->find(split.path)) {
                write_stat(rt.memory(), out, entry->directory, entry->size, entry->lba);
                result = 0u;
            }
        } else if (split.device == Device::MemoryStick) {
            const auto path = host_path(split.path);
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) {
                const bool is_dir = std::filesystem::is_directory(path, ec);
                const std::uint64_t size = is_dir ? 0u : std::filesystem::file_size(path, ec);
                write_stat(rt.memory(), out, is_dir, size, 0u);
                result = 0u;
            }
        } else {
            result = io_error::kDeviceNotFound;
        }
        if (io().trace) {
            std::cerr << "[io] getstat \"" << full << "\" -> " << psprecomp::hex32(result) << "\n";
        }
        kernel().delay_current(ctx, 100u, result);
    });

    // Directory enumeration
    hle.add("IoFileMgrForUser", 0xB29DDF9Cu, "sceIoDopen", [](Runtime &rt, AllegrexContext &ctx) {
        const std::string full = read_cstring(rt.memory(), arg(ctx, 0), 256u);
        const SplitPath split = split_path(full);
        OpenDir dir;
        if (split.device == Device::Disc) {
            if (!io().disc) {
                kernel().finish(ctx, io_error::kDeviceNotFound);
                return;
            }
            const auto entry = io().disc->find(split.path);
            if (!entry || !entry->directory) {
                kernel().finish(ctx, io_error::kFileNotFound);
                return;
            }
            for (const std::string &name : io().disc->list(split.path)) {
                const std::string child = split.path.empty() ? name : split.path + "/" + name;
                const auto info = io().disc->find(child);
                dir.entries.emplace_back(name, info ? info->directory : false);
                dir.sizes.push_back(info ? info->size : 0u);
                dir.lbas.push_back(info ? info->lba : 0u);
            }
        } else if (split.device == Device::MemoryStick) {
            const auto path = host_path(split.path);
            std::error_code ec;
            if (!std::filesystem::is_directory(path, ec)) {
                kernel().finish(ctx, io_error::kFileNotFound);
                return;
            }
            for (const auto &it : std::filesystem::directory_iterator(path, ec)) {
                const bool is_dir = it.is_directory(ec);
                dir.entries.emplace_back(it.path().filename().string(), is_dir);
                dir.sizes.push_back(is_dir ? 0u : it.file_size(ec));
                dir.lbas.push_back(0u);
            }
        } else {
            kernel().finish(ctx, io_error::kDeviceNotFound);
            return;
        }
        const std::uint32_t fd = io().next_fd++;
        io().dirs.emplace(fd, std::move(dir));
        kernel().finish(ctx, fd);
    });
    hle.add("IoFileMgrForUser", 0xE3EB004Cu, "sceIoDread", [](Runtime &rt, AllegrexContext &ctx) {
        auto found = io().dirs.find(arg(ctx, 0));
        if (found == io().dirs.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        OpenDir &dir = found->second;
        if (dir.index >= dir.entries.size()) {
            kernel().finish(ctx, 0u);
            return;
        }
        const std::uint32_t out = arg(ctx, 1);
        write_stat(rt.memory(), out, dir.entries[dir.index].second, dir.sizes[dir.index], dir.lbas[dir.index]);
        write_cstring(rt.memory(), out + 88u, dir.entries[dir.index].first, 256u);
        ++dir.index;
        kernel().finish(ctx, static_cast<std::uint32_t>(dir.entries.size() - dir.index + 1u));
    });
    hle.add("IoFileMgrForUser", 0xEB092469u, "sceIoDclose", [](Runtime &, AllegrexContext &ctx) {
        const bool erased = io().dirs.erase(arg(ctx, 0)) != 0u;
        kernel().finish(ctx, erased ? 0u : io_error::kBadFileDescriptor);
    });

    // Async IoFileMgrForUser (executes against real ISO/host backing and publishes async result)
    hle.add("IoFileMgrForUser", 0x89AA9906u, "sceIoOpenAsync", [](Runtime &rt, AllegrexContext &ctx) {
        const std::string path = read_cstring(rt.memory(), arg(ctx, 0), 256u);
        const std::int64_t fd = open_file_impl(path, arg(ctx, 1));
        if (fd >= 0) {
            OpenFile &file = io().files.at(static_cast<std::uint32_t>(fd));
            file.has_async_result = true;
            file.async_result = fd;
        }
        if (io().trace) {
            std::cerr << "[io] openAsync \"" << path << "\" -> "
                      << psprecomp::hex32(static_cast<std::uint32_t>(fd)) << "\n";
        }
        kernel().finish(ctx, static_cast<std::uint32_t>(fd));
    });
    hle.add("IoFileMgrForUser", 0xA0B5A7C2u, "sceIoReadAsync", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        const std::int64_t got = read_file_impl(rt, fd, arg(ctx, 1), arg(ctx, 2));
        found->second.has_async_result = true;
        found->second.async_result = got;
        if (io().trace) {
            std::cerr << "[io] readAsync fd=" << fd << " dst=" << psprecomp::hex32(arg(ctx, 1))
                      << " len=" << arg(ctx, 2) << " -> " << got << "\n";
        }
        kernel().finish(ctx, 0u);
    });
    hle.add("IoFileMgrForUser", 0x0FACAB19u, "sceIoWriteAsync", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        const std::int64_t wrote = write_file_impl(rt, fd, arg(ctx, 1), arg(ctx, 2));
        found->second.has_async_result = true;
        found->second.async_result = wrote;
        kernel().finish(ctx, 0u);
    });
    hle.add("IoFileMgrForUser", 0x71B19E77u, "sceIoLseekAsync", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        const std::int64_t offset = static_cast<std::int64_t>(arg64(ctx, 2));
        const std::int64_t pos = lseek_file_impl(fd, offset, arg(ctx, 4));
        found->second.has_async_result = true;
        found->second.async_result = pos;
        kernel().finish(ctx, 0u);
    });
    hle.add("IoFileMgrForUser", 0xFF5940B6u, "sceIoCloseAsync", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        found->second.has_async_result = true;
        found->second.async_result = 0;
        found->second.close_after_async = true;
        kernel().finish(ctx, 0u);
    });
    hle.add("IoFileMgrForUser", 0x3251EA56u, "sceIoPollAsync", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        const std::uint32_t res_ptr = arg(ctx, 1);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        if (!found->second.has_async_result) {
            kernel().finish(ctx, 1u); // still busy
            return;
        }
        if (res_ptr != 0u) store64(rt.memory(), res_ptr, static_cast<std::uint64_t>(found->second.async_result));
        found->second.has_async_result = false;
        if (found->second.close_after_async) io().files.erase(found);
        kernel().finish(ctx, 0u);
    });
    hle.add("IoFileMgrForUser", 0x35DBD746u, "sceIoWaitAsyncCB", [](Runtime &rt, AllegrexContext &ctx) {
        (void)kernel().deliver_callbacks();
        const std::uint32_t fd = arg(ctx, 0);
        const std::uint32_t res_ptr = arg(ctx, 1);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        if (res_ptr != 0u) store64(rt.memory(), res_ptr, static_cast<std::uint64_t>(found->second.async_result));
        found->second.has_async_result = false;
        if (found->second.close_after_async) io().files.erase(found);
        kernel().delay_current(ctx, 100u, 0u, true);
    });

    // sceIoDevctl: FF4's verified Memory Stick commands only; fail-closed on unknown commands.
    hle.add("IoFileMgrForUser", 0x54F5FB11u, "sceIoDevctl", [](Runtime &rt, AllegrexContext &ctx) {
        const std::string device = read_cstring(rt.memory(), arg(ctx, 0), 64u);
        const std::uint32_t cmd = arg(ctx, 1);
        const std::uint32_t in_addr = arg(ctx, 2);
        const std::uint32_t in_len = arg(ctx, 3);
        const std::uint32_t out_addr = arg(ctx, 4);
        const std::uint32_t out_len = arg(ctx, 5);
        const bool is_ms = (device == "ms0:" || device == "fatms0:");

        if (is_ms && cmd == 0x02415821u) {
            // Register Memory Stick insertion callback.
            if (in_len < 4u || (in_addr & 3u) != 0u || !rt.memory().contains(in_addr, 4u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            const SceUID cb_id = static_cast<SceUID>(rt.memory().load32(in_addr));
            if (!kernel().callbacks.contains(cb_id)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            io().ms_callbacks.push_back(cb_id);
            kernel().notify_callback(cb_id, 1u); // inserted + FAT ready
            kernel().finish(ctx, 0u);
            return;
        }
        if (is_ms && cmd == 0x02425818u) {
            // Memory Stick storage capacity query.
            if (in_len != 4u || (in_addr & 3u) != 0u || !rt.memory().contains(in_addr, 4u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            const std::uint32_t target = rt.memory().load32(in_addr);
            if ((target & 3u) != 0u || !rt.memory().contains(target, 20u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            constexpr std::uint32_t kSectorSize = 512u;
            constexpr std::uint32_t kSectorsPerCluster = 64u;
            constexpr std::uint64_t kClusterBytes =
                static_cast<std::uint64_t>(kSectorSize) * kSectorsPerCluster;
            std::error_code ec;
            const auto space = std::filesystem::space(io().memory_stick, ec);
            std::uint64_t avail_bytes = ec ? (256ull * 1024u * 1024u) : space.available;
            // Cap to 1 GiB (0x40000000) so signed 32-bit byte math in guest code never overflows.
            avail_bytes = std::min<std::uint64_t>(avail_bytes, 1024ull * 1024u * 1024u);
            const std::uint32_t free_clusters = static_cast<std::uint32_t>(avail_bytes / kClusterBytes);
            const std::uint32_t max_clusters = std::max<std::uint32_t>(free_clusters, 65536u);
            rt.memory().store32(target + 0u, max_clusters);
            rt.memory().store32(target + 4u, free_clusters);
            rt.memory().store32(target + 8u, free_clusters);
            rt.memory().store32(target + 12u, kSectorSize);
            rt.memory().store32(target + 16u, kSectorsPerCluster);
            kernel().finish(ctx, 0u);
            return;
        }
        if (is_ms && cmd == 0x02425824u) {
            // Memory Stick write-protection query (0 = writable).
            if (out_len < 4u || (out_addr & 3u) != 0u || !rt.memory().contains(out_addr, 4u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            rt.memory().store32(out_addr, 0u);
            kernel().finish(ctx, 0u);
            return;
        }
        rt.stop("Unsupported sceIoDevctl device=\"" + device + "\" cmd=" + psprecomp::hex32(cmd));
    });

    hle.add("IoFileMgrForUser", 0x63632449u, "sceIoIoctl", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t fd = arg(ctx, 0);
        const std::uint32_t cmd = arg(ctx, 1);
        const std::uint32_t in_addr = arg(ctx, 2);
        const std::uint32_t in_len = arg(ctx, 3);
        const std::uint32_t out_addr = arg(ctx, 4);
        const std::uint32_t out_len = arg(ctx, 5);
        auto found = io().files.find(fd);
        if (found == io().files.end()) {
            kernel().finish(ctx, io_error::kBadFileDescriptor);
            return;
        }
        OpenFile &file = found->second;
        if (cmd == 0x01020007u) {
            // Query 64-bit file size on disc0:/UMD.
            if (out_len < 8u || (out_addr & 3u) != 0u || !rt.memory().contains(out_addr, 8u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            store64(rt.memory(), out_addr, file.size);
            if (io().trace) {
                std::cerr << "[io] ioctl fd=" << fd << " cmd=0x01020007 (size) -> " << file.size << "\n";
            }
            kernel().finish(ctx, 0u);
            return;
        }
        if (cmd == 0x01020006u) {
            // Query starting LBA sector on disc0:/UMD.
            if (out_len < 4u || (out_addr & 3u) != 0u || !rt.memory().contains(out_addr, 4u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            rt.memory().store32(out_addr, static_cast<std::uint32_t>(file.disc_offset / 2048u));
            kernel().finish(ctx, 0u);
            return;
        }
        if (cmd == 0x01020004u) {
            // 64-bit seek via ioctl: {int64 offset; int32 unk; int32 whence;}
            if (in_len < 16u || (in_addr & 3u) != 0u || !rt.memory().contains(in_addr, 16u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            const auto offset = static_cast<std::int64_t>(load64(rt.memory(), in_addr));
            const std::uint32_t whence = rt.memory().load32(in_addr + 12u);
            const std::int64_t pos = lseek_file_impl(fd, offset, whence);
            kernel().finish(ctx, pos < 0 ? static_cast<std::uint32_t>(pos) : 0u);
            return;
        }
        if (cmd == 0x01020001u || cmd == 0x01D20001u) {
            // Query current 32-bit file position.
            if (out_len < 4u || (out_addr & 3u) != 0u || !rt.memory().contains(out_addr, 4u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            rt.memory().store32(out_addr, static_cast<std::uint32_t>(file.position));
            kernel().finish(ctx, 0u);
            return;
        }
        if (cmd == 0x01030008u) {
            // Read via ioctl: in={uint32 size}, out=buffer.
            if (in_len < 4u || (in_addr & 3u) != 0u || !rt.memory().contains(in_addr, 4u)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            const std::uint32_t req = rt.memory().load32(in_addr);
            if (req > out_len || !rt.memory().contains(out_addr, req)) {
                kernel().finish(ctx, io_error::kInvalidArgument);
                return;
            }
            const std::int64_t got = read_file_impl(rt, fd, out_addr, req);
            kernel().finish(ctx, static_cast<std::uint32_t>(got));
            return;
        }
        rt.stop("Unsupported sceIoIoctl fd=" + std::to_string(fd) + " cmd=" + psprecomp::hex32(cmd));
    });

    // sceUmdUser
    hle.add("sceUmdUser", 0x46EBB729u, "sceUmdCheckMedium", [](Runtime &, AllegrexContext &ctx) {
        kernel().finish(ctx, io().disc ? 1u : 0u);
    });
    hle.add("sceUmdUser", 0xAEE7404Du, "sceUmdRegisterUMDCallBack", [](Runtime &, AllegrexContext &ctx) {
        const SceUID cb = static_cast<SceUID>(arg(ctx, 0));
        if (!kernel().callbacks.contains(cb)) {
            kernel().finish(ctx, io_error::kInvalidArgument);
            return;
        }
        io().umd_callback = cb;
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUmdUser", 0xBD2BDE07u, "sceUmdUnRegisterUMDCallBack", [](Runtime &, AllegrexContext &ctx) {
        const SceUID cb = static_cast<SceUID>(arg(ctx, 0));
        if (io().umd_callback && *io().umd_callback == cb) io().umd_callback.reset();
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUmdUser", 0xC6183D47u, "sceUmdActivate", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t mode = arg(ctx, 0);
        const std::string name = read_cstring(rt.memory(), arg(ctx, 1), 32u);
        if (mode < 1u || mode > 2u || name != "disc0:") {
            kernel().finish(ctx, io_error::kInvalidArgument);
            return;
        }
        if (!io().disc) {
            rt.stop("sceUmdActivate called without a mounted ISO image");
            return;
        }
        const std::uint32_t notify_stat = system_state().sdk_version != 0u ? 0x32u : 0x22u;
        if (io().umd_callback) kernel().notify_callback(*io().umd_callback, notify_stat);
        if (!io().umd_activated) {
            kernel().schedule_event(kernel().now_us() + 4000u, [notify_stat]() {
                io().umd_activated = true;
                io().umd_drive_stat = notify_stat;
                kernel().release_umd_waiters(io().umd_drive_stat);
            });
        }
        kernel().finish(ctx, 0u);
    });
    hle.add("sceUmdUser", 0x8EF08FCEu, "sceUmdWaitDriveStat", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t stat = arg(ctx, 0);
        if ((io().umd_drive_stat & stat) != 0u) {
            kernel().finish(ctx, 0u);
            return;
        }
        WaitState wait{};
        wait.type = WaitType::UmdDrive;
        wait.value = stat;
        kernel().block(ctx, wait, 0u);
    });
    hle.add("sceUmdUser", 0x87533940u, "sceUmdReplaceProhibit", [](Runtime &, AllegrexContext &ctx) {
        io().umd_replace_prohibited = true;
        kernel().finish(ctx, 0u);
    });
}

} // namespace ff4_runner
