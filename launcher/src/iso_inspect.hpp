// Read-only PSP ISO inspection (PARAM.SFO validation, PIC1.PNG & EBOOT.BIN extraction).
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace ff4_launcher {

inline constexpr const char *kExpectedDiscId = "ULUS10560";

struct SfoMetadata {
    bool valid{false};
    std::string disc_id;
    std::string title;
    std::string disc_version;
};

struct IsoInspectResult {
    bool valid{false};
    std::string disc_id;
    std::string title;
    std::string disc_version;
    bool has_eboot{false};
    bool has_pic1{false};
    std::string error;
};

[[nodiscard]] SfoMetadata parse_param_sfo(std::span<const std::uint8_t> bytes);
[[nodiscard]] IsoInspectResult inspect_ff4_iso(const std::filesystem::path &iso_path);
[[nodiscard]] bool extract_iso_file_bytes(const std::filesystem::path &iso_path,
                                          const std::string &psp_path,
                                          std::vector<std::uint8_t> &out,
                                          std::string *error_out = nullptr);
[[nodiscard]] bool extract_iso_file_to_disk(const std::filesystem::path &iso_path,
                                            const std::string &psp_path,
                                            const std::filesystem::path &dest_path,
                                            std::string *error_out = nullptr);

} // namespace ff4_launcher
