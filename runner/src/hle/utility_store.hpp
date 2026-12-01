// Shared PSP sceUtility dialog lifecycle helper and savedata store for the standalone FF4 runner.
//
// Portions adapted from external/yakumo/profiles/mhp3rd/host/hle/utility_dialog.hpp (MIT License).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ff4_runner::utility {

namespace status {
inline constexpr std::uint32_t kNone = 0u;
inline constexpr std::uint32_t kInit = 1u;
inline constexpr std::uint32_t kVisible = 2u;
inline constexpr std::uint32_t kQuit = 3u;
inline constexpr std::uint32_t kFinished = 4u;
} // namespace status

namespace common {
inline constexpr std::uint32_t kSizeOffset = 0x00u;
inline constexpr std::uint32_t kResultOffset = 0x1Cu;
} // namespace common

inline constexpr std::uint32_t kErrorInvalidStatus = 0x80110001u;

class DialogLifecycle {
public:
    [[nodiscard]] bool active() const noexcept { return status_ != status::kNone; }
    [[nodiscard]] std::uint32_t status() const noexcept { return status_; }

    void start() noexcept { status_ = status::kInit; }

    std::uint32_t poll() noexcept {
        const std::uint32_t reported = status_;
        if (status_ == status::kInit)
            status_ = status::kVisible;
        else if (status_ == status::kVisible)
            status_ = status::kQuit;
        else if (status_ == status::kFinished)
            status_ = status::kNone;
        return reported;
    }

    bool shutdown() noexcept {
        const bool was_quit = (status_ == status::kQuit);
        if (status_ != status::kNone) status_ = status::kFinished;
        return was_quit;
    }

    void abort() noexcept {
        if (status_ != status::kNone) status_ = status::kQuit;
    }

    void reset() noexcept { status_ = status::kNone; }

private:
    std::uint32_t status_{status::kNone};
};

struct SaveMeta {
    std::string title;
    std::string savedata_title;
    std::string detail;
    std::uint8_t parental_level{};
};

struct SaveRecord {
    std::vector<std::uint8_t> data;
    SaveMeta meta;
};

[[nodiscard]] std::filesystem::path save_folder(const std::filesystem::path &ms0_root,
                                                const std::string &game_name,
                                                const std::string &save_name);
[[nodiscard]] bool save_exists(const std::filesystem::path &ms0_root, const std::string &game_name,
                               const std::string &save_name, const std::string &file_name);
[[nodiscard]] std::uint64_t save_folder_bytes(const std::filesystem::path &ms0_root,
                                              const std::string &game_name,
                                              const std::string &save_name);
[[nodiscard]] bool write_save_record(const std::filesystem::path &ms0_root, const std::string &game_name,
                                     const std::string &save_name, const std::string &file_name,
                                     const SaveRecord &record);
[[nodiscard]] bool read_save_record(const std::filesystem::path &ms0_root, const std::string &game_name,
                                    const std::string &save_name, const std::string &file_name,
                                    SaveRecord &out);
[[nodiscard]] bool delete_save_folder(const std::filesystem::path &ms0_root, const std::string &game_name,
                                      const std::string &save_name);

} // namespace ff4_runner::utility
