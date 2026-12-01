// Host-backed PSP/SAVEDATA storage helper for sceUtilitySavedata.
#include "hle/utility_store.hpp"

#include <fstream>

namespace ff4_runner::utility {
namespace {

std::string sanitize_component(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            continue;
        if (static_cast<unsigned char>(c) < 0x20u) continue;
        out.push_back(c);
    }
    return out;
}

void write_u32_le(std::ostream &os, std::uint32_t v) {
    const char bytes[4] = {
        static_cast<char>(v & 0xFFu),
        static_cast<char>((v >> 8u) & 0xFFu),
        static_cast<char>((v >> 16u) & 0xFFu),
        static_cast<char>((v >> 24u) & 0xFFu),
    };
    os.write(bytes, 4);
}

bool read_u32_le(std::istream &is, std::uint32_t &out) {
    unsigned char bytes[4]{};
    if (!is.read(reinterpret_cast<char *>(bytes), 4)) return false;
    out = static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8u) |
          (static_cast<std::uint32_t>(bytes[2]) << 16u) | (static_cast<std::uint32_t>(bytes[3]) << 24u);
    return true;
}

void write_string(std::ostream &os, const std::string &s) {
    write_u32_le(os, static_cast<std::uint32_t>(s.size()));
    if (!s.empty()) os.write(s.data(), static_cast<std::streamsize>(s.size()));
}

bool read_string(std::istream &is, std::string &out) {
    std::uint32_t len = 0u;
    if (!read_u32_le(is, len) || len > 4096u) return false;
    out.resize(len);
    return len == 0u || static_cast<bool>(is.read(out.data(), static_cast<std::streamsize>(len)));
}

} // namespace

std::filesystem::path save_folder(const std::filesystem::path &ms0_root, const std::string &game_name,
                                  const std::string &save_name) {
    const std::string dir = sanitize_component(game_name) + sanitize_component(save_name);
    return ms0_root / "PSP" / "SAVEDATA" / dir;
}

bool save_exists(const std::filesystem::path &ms0_root, const std::string &game_name,
                 const std::string &save_name, const std::string &file_name) {
    if (game_name.empty()) return false;
    const auto folder = save_folder(ms0_root, game_name, save_name);
    std::error_code ec;
    if (file_name.empty()) return std::filesystem::is_directory(folder, ec);
    return std::filesystem::is_regular_file(folder / sanitize_component(file_name), ec);
}

std::uint64_t save_folder_bytes(const std::filesystem::path &ms0_root, const std::string &game_name,
                                const std::string &save_name) {
    if (game_name.empty()) return 0u;
    const auto folder = save_folder(ms0_root, game_name, save_name);
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) return 0u;
    std::uint64_t total = 0u;
    for (const auto &entry : std::filesystem::directory_iterator(folder, ec)) {
        if (entry.is_regular_file(ec)) total += entry.file_size(ec);
    }
    return total;
}

bool write_save_record(const std::filesystem::path &ms0_root, const std::string &game_name,
                       const std::string &save_name, const std::string &file_name,
                       const SaveRecord &record) {
    if (game_name.empty() || file_name.empty()) return false;
    const auto folder = save_folder(ms0_root, game_name, save_name);
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) return false;

    const auto data_path = folder / sanitize_component(file_name);
    {
        std::ofstream out(data_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        if (!record.data.empty()) {
            out.write(reinterpret_cast<const char *>(record.data.data()),
                      static_cast<std::streamsize>(record.data.size()));
        }
        if (!out) return false;
    }

    const auto meta_path = folder / "FF4_META.BIN";
    {
        std::ofstream meta(meta_path, std::ios::binary | std::ios::trunc);
        if (meta) {
            write_u32_le(meta, 0x314D4646u); // "FFM1"
            write_string(meta, record.meta.title);
            write_string(meta, record.meta.savedata_title);
            write_string(meta, record.meta.detail);
            meta.put(static_cast<char>(record.meta.parental_level));
        }
    }
    return true;
}

bool read_save_record(const std::filesystem::path &ms0_root, const std::string &game_name,
                      const std::string &save_name, const std::string &file_name, SaveRecord &out) {
    out = SaveRecord{};
    if (game_name.empty() || file_name.empty()) return false;
    const auto folder = save_folder(ms0_root, game_name, save_name);
    const auto data_path = folder / sanitize_component(file_name);
    std::ifstream in(data_path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto sz = in.tellg();
    if (sz < 0) return false;
    in.seekg(0, std::ios::beg);
    out.data.resize(static_cast<std::size_t>(sz));
    if (sz > 0 && !in.read(reinterpret_cast<char *>(out.data.data()), sz)) return false;

    const auto meta_path = folder / "FF4_META.BIN";
    std::ifstream meta(meta_path, std::ios::binary);
    if (meta) {
        std::uint32_t magic = 0u;
        if (read_u32_le(meta, magic) && magic == 0x314D4646u) {
            (void)read_string(meta, out.meta.title);
            (void)read_string(meta, out.meta.savedata_title);
            (void)read_string(meta, out.meta.detail);
            char pl = 0;
            if (meta.get(pl)) out.meta.parental_level = static_cast<std::uint8_t>(pl);
        }
    }
    return true;
}

bool delete_save_folder(const std::filesystem::path &ms0_root, const std::string &game_name,
                        const std::string &save_name) {
    if (game_name.empty()) return false;
    const auto folder = save_folder(ms0_root, game_name, save_name);
    std::error_code ec;
    if (!std::filesystem::exists(folder, ec)) return false;
    return std::filesystem::remove_all(folder, ec) > 0u;
}

} // namespace ff4_runner::utility
