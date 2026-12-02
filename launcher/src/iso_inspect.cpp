// Read-only PSP ISO inspection and file extraction via IsoImage.
#include "iso_inspect.hpp"

#include "kernel/iso_image.hpp"

#include <cstring>
#include <fstream>

namespace ff4_launcher {
namespace {

std::uint16_t rd16(const std::uint8_t *p) noexcept {
    return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8u));
}

std::uint32_t rd32(const std::uint8_t *p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) | (static_cast<std::uint32_t>(p[3]) << 24u);
}

std::string read_cstr(std::span<const std::uint8_t> data, std::size_t off, std::size_t max_len) {
    if (off >= data.size()) return {};
    const std::size_t limit = std::min(data.size() - off, max_len);
    std::size_t len = 0u;
    while (len < limit && data[off + len] != 0u) ++len;
    return std::string(reinterpret_cast<const char *>(data.data() + off), len);
}

} // namespace

SfoMetadata parse_param_sfo(std::span<const std::uint8_t> bytes) {
    SfoMetadata meta{};
    if (bytes.size() < 20u) return meta;
    if (bytes[0] != 0x00u || bytes[1] != 0x50u || bytes[2] != 0x53u || bytes[3] != 0x46u) {
        return meta;
    }
    const std::uint32_t key_table_off = rd32(bytes.data() + 8u);
    const std::uint32_t data_table_off = rd32(bytes.data() + 12u);
    const std::uint32_t entry_count = rd32(bytes.data() + 16u);
    if (key_table_off > bytes.size() || data_table_off > bytes.size()) return meta;
    if (entry_count > 1024u || 20u + static_cast<std::size_t>(entry_count) * 16u > bytes.size()) {
        return meta;
    }

    for (std::uint32_t i = 0u; i < entry_count; ++i) {
        const std::size_t e = 20u + static_cast<std::size_t>(i) * 16u;
        const std::uint16_t key_rel = rd16(bytes.data() + e + 0u);
        const std::uint16_t fmt = rd16(bytes.data() + e + 2u);
        const std::uint32_t len = rd32(bytes.data() + e + 4u);
        const std::uint32_t data_rel = rd32(bytes.data() + e + 12u);

        const std::size_t key_off = static_cast<std::size_t>(key_table_off) + key_rel;
        const std::size_t val_off = static_cast<std::size_t>(data_table_off) + data_rel;
        if (key_off >= bytes.size() || val_off >= bytes.size()) continue;

        const std::string key = read_cstr(bytes, key_off, bytes.size() - key_off);
        if (fmt == 0x0204u || fmt == 0x0004u) {
            const std::string val = read_cstr(bytes, val_off, len);
            if (key == "DISC_ID") meta.disc_id = val;
            else if (key == "TITLE") meta.title = val;
            else if (key == "DISC_VERSION") meta.disc_version = val;
        }
    }
    meta.valid = !meta.disc_id.empty();
    return meta;
}

bool extract_iso_file_bytes(const std::filesystem::path &iso_path, const std::string &psp_path,
                            std::vector<std::uint8_t> &out, std::string *error_out) {
    out.clear();
    try {
        ff4_runner::IsoImage iso(iso_path);
        const auto entry = iso.find(psp_path);
        if (!entry || entry->directory) {
            if (error_out) *error_out = "Missing file in ISO: " + psp_path;
            return false;
        }
        out.resize(entry->size);
        const std::uint64_t off =
            static_cast<std::uint64_t>(entry->lba) * ff4_runner::IsoImage::kSectorSize;
        const std::size_t got = iso.read(off, out);
        if (got != entry->size) {
            out.clear();
            if (error_out) *error_out = "Truncated read from ISO for " + psp_path;
            return false;
        }
        return true;
    } catch (const std::exception &ex) {
        if (error_out) *error_out = ex.what();
        return false;
    }
}

bool extract_iso_file_to_disk(const std::filesystem::path &iso_path, const std::string &psp_path,
                              const std::filesystem::path &dest_path, std::string *error_out) {
    std::vector<std::uint8_t> bytes;
    if (!extract_iso_file_bytes(iso_path, psp_path, bytes, error_out)) return false;
    std::error_code ec;
    if (dest_path.has_parent_path()) {
        std::filesystem::create_directories(dest_path.parent_path(), ec);
    }
    std::ofstream out(dest_path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error_out) *error_out = "Unable to write extracted file: " + dest_path.string();
        return false;
    }
    out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out.good()) {
        if (error_out) *error_out = "Write error while extracting: " + dest_path.string();
        return false;
    }
    return true;
}

IsoInspectResult inspect_ff4_iso(const std::filesystem::path &iso_path) {
    IsoInspectResult res{};
    std::error_code ec;
    if (iso_path.empty() || !std::filesystem::exists(iso_path, ec)) {
        res.error = "ISO file not found.";
        return res;
    }
    try {
        ff4_runner::IsoImage iso(iso_path);
        const auto sfo_entry = iso.find("PSP_GAME/PARAM.SFO");
        if (!sfo_entry || sfo_entry->directory) {
            res.error = "Not a valid PSP UMD ISO (missing PSP_GAME/PARAM.SFO).";
            return res;
        }
        std::vector<std::uint8_t> sfo_bytes(sfo_entry->size);
        const std::uint64_t off =
            static_cast<std::uint64_t>(sfo_entry->lba) * ff4_runner::IsoImage::kSectorSize;
        if (iso.read(off, sfo_bytes) != sfo_entry->size) {
            res.error = "Failed to read PSP_GAME/PARAM.SFO from ISO.";
            return res;
        }
        const SfoMetadata meta = parse_param_sfo(sfo_bytes);
        if (!meta.valid) {
            res.error = "Unable to parse PSP_GAME/PARAM.SFO.";
            return res;
        }
        res.disc_id = meta.disc_id;
        res.title = meta.title;
        res.disc_version = meta.disc_version;

        const auto eboot = iso.find("PSP_GAME/SYSDIR/EBOOT.BIN");
        const auto pic1 = iso.find("PSP_GAME/PIC1.PNG");
        res.has_eboot = eboot.has_value() && !eboot->directory;
        res.has_pic1 = pic1.has_value() && !pic1->directory;

        if (res.disc_id != kExpectedDiscId) {
            res.error = "Expected FF4 Complete Collection USA (ULUS10560), found " + res.disc_id +
                        (res.title.empty() ? "" : (" (" + res.title + ")"));
            return res;
        }
        if (!res.has_eboot) {
            res.error = "ISO is missing PSP_GAME/SYSDIR/EBOOT.BIN.";
            return res;
        }
        res.valid = true;
        return res;
    } catch (const std::exception &ex) {
        res.error = std::string("Unable to read ISO: ") + ex.what();
        return res;
    }
}

} // namespace ff4_launcher
