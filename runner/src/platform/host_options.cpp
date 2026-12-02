// Live host-side options and INI persistence for FF4-Recomp (--window mode).
#include "host_options.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace ff4_runner::platform {
namespace {

std::string trim(std::string_view s) {
    std::size_t a = 0u;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a])) != 0) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1u])) != 0) --b;
    return std::string(s.substr(a, b - a));
}

std::string to_lower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool parse_bool(const std::string &val, bool fallback) noexcept {
    const std::string low = to_lower(val);
    if (low == "1" || low == "true" || low == "yes" || low == "on") return true;
    if (low == "0" || low == "false" || low == "no" || low == "off") return false;
    return fallback;
}

bool parse_int(const std::string &val, std::int32_t &out) noexcept {
    if (val.empty()) return false;
    char *end = nullptr;
    const long v = std::strtol(val.c_str(), &end, 10);
    if (end == val.c_str() || *end != '\0') return false;
    out = static_cast<std::int32_t>(v);
    return true;
}

} // namespace

std::uint32_t clamp_window_scale(std::uint32_t scale) noexcept {
    return std::clamp(scale, 1u, 4u);
}

std::int32_t clamp_volume(std::int32_t volume) noexcept {
    return std::clamp(volume, 0, 100);
}

const char *scale_filter_name(ScaleFilter filter) noexcept {
    return filter == ScaleFilter::Linear ? "linear" : "nearest";
}

const char *emulation_speed_label(EmulationSpeed speed) noexcept {
    switch (speed) {
    case EmulationSpeed::Normal: return "1x";
    case EmulationSpeed::Fast2x: return "2x";
    case EmulationSpeed::Fast4x: return "4x";
    case EmulationSpeed::Uncapped: return "Uncapped";
    }
    return "1x";
}

void HostOptions::sanitize() noexcept {
    scale = clamp_window_scale(scale);
    volume = clamp_volume(volume);
    if (filter != ScaleFilter::Nearest && filter != ScaleFilter::Linear) {
        filter = ScaleFilter::Nearest;
    }
    if (static_cast<std::uint8_t>(speed) > static_cast<std::uint8_t>(EmulationSpeed::Uncapped)) {
        speed = EmulationSpeed::Normal;
    }
    if (last_fast_speed == EmulationSpeed::Normal ||
        static_cast<std::uint8_t>(last_fast_speed) > static_cast<std::uint8_t>(EmulationSpeed::Uncapped)) {
        last_fast_speed = EmulationSpeed::Fast2x;
    }
}

void parse_host_options_ini(const std::string &text, HostOptions &out) {
    std::istringstream in(text);
    std::string line;
    std::string section;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = to_lower(trim(std::string_view(t).substr(1u, t.size() - 2u)));
            continue;
        }
        const std::size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = to_lower(trim(std::string_view(t).substr(0u, eq)));
        const std::string val = trim(std::string_view(t).substr(eq + 1u));

        if (section == "display") {
            if (key == "scale") {
                std::int32_t v = 0;
                if (parse_int(val, v)) out.scale = clamp_window_scale(static_cast<std::uint32_t>(std::max(1, v)));
            } else if (key == "fullscreen") {
                out.fullscreen = parse_bool(val, out.fullscreen);
            } else if (key == "filter") {
                const std::string low = to_lower(val);
                if (low == "linear") out.filter = ScaleFilter::Linear;
                else if (low == "nearest") out.filter = ScaleFilter::Nearest;
            } else if (key == "show_fps") {
                out.show_fps = parse_bool(val, out.show_fps);
            }
        } else if (section == "audio") {
            if (key == "muted") {
                out.muted = parse_bool(val, out.muted);
            } else if (key == "volume") {
                std::int32_t v = 100;
                if (parse_int(val, v)) out.volume = clamp_volume(v);
            }
        }
    }
    out.sanitize();
}

std::string format_host_options_ini(const HostOptions &opts) {
    HostOptions clean = opts;
    clean.sanitize();
    std::ostringstream out;
    out << "# FF4-Recomp host options (windowed mode only; CLI flags override per session)\n"
        << "[Display]\n"
        << "scale=" << clean.scale << "\n"
        << "fullscreen=" << (clean.fullscreen ? 1 : 0) << "\n"
        << "filter=" << scale_filter_name(clean.filter) << "\n"
        << "show_fps=" << (clean.show_fps ? 1 : 0) << "\n"
        << "\n"
        << "[Audio]\n"
        << "muted=" << (clean.muted ? 1 : 0) << "\n"
        << "volume=" << clean.volume << "\n";
    return out.str();
}

bool load_host_options_file(const std::filesystem::path &path, HostOptions &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buf;
    buf << in.rdbuf();
    parse_host_options_ini(buf.str(), out);
    return true;
}

bool save_host_options_file(const std::filesystem::path &path, const HostOptions &opts) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    const std::string text = format_host_options_ini(opts);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

} // namespace ff4_runner::platform
