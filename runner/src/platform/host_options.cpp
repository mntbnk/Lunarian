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
    return std::clamp(scale, kMinWindowScale, kMaxWindowScale);
}

WindowDimensions window_scale_dimensions(std::uint32_t scale) noexcept {
    switch (clamp_window_scale(scale)) {
    case 1u: return {480u, 272u};
    case 2u: return {960u, 544u};
    case 3u: return {1440u, 816u};
    case 4u: return {1920u, 1088u};
    case kWindowScale1440p: return {2560u, 1440u};
    case kWindowScale4K: return {3840u, 2160u};
    default: return {960u, 544u};
    }
}

const char *window_scale_label(std::uint32_t scale) noexcept {
    switch (clamp_window_scale(scale)) {
    case 1u: return "1x (480x272)";
    case 2u: return "2x (960x544)";
    case 3u: return "3x (1440x816)";
    case 4u: return "4x (1920x1088)";
    case kWindowScale1440p: return "1440p (2560x1440)";
    case kWindowScale4K: return "4K (3840x2160)";
    default: return "2x (960x544)";
    }
}

const char *window_scale_short_label(std::uint32_t scale) noexcept {
    switch (clamp_window_scale(scale)) {
    case 1u: return "1x";
    case 2u: return "2x";
    case 3u: return "3x";
    case 4u: return "4x";
    case kWindowScale1440p: return "1440p";
    case kWindowScale4K: return "4K";
    default: return "2x";
    }
}

const char *window_scale_ini_value(std::uint32_t scale) noexcept {
    switch (clamp_window_scale(scale)) {
    case 1u: return "1";
    case 2u: return "2";
    case 3u: return "3";
    case 4u: return "4";
    case kWindowScale1440p: return "1440p";
    case kWindowScale4K: return "4k";
    default: return "2";
    }
}

bool parse_window_scale(const std::string &text, std::uint32_t &out) noexcept {
    const std::string low = to_lower(trim(text));
    if (low == "1440p" || low == "2560x1440" || low == "qhd") {
        out = kWindowScale1440p;
        return true;
    }
    if (low == "4k" || low == "2160p" || low == "3840x2160" || low == "uhd") {
        out = kWindowScale4K;
        return true;
    }
    std::string num = low;
    if (!num.empty() && num.back() == 'x') num.pop_back();
    std::int32_t v = 0;
    if (!parse_int(num, v)) return false;
    out = clamp_window_scale(static_cast<std::uint32_t>(std::max(1, v)));
    return true;
}

std::uint32_t clamp_internal_scale(std::uint32_t scale) noexcept {
    switch (scale) {
    case 1u:
    case 2u:
    case 3u:
    case 4u:
    case 5u:
    case 8u:
        return scale;
    default:
        if (scale <= 1u) return 1u;
        if (scale == 6u) return 5u;
        if (scale >= 7u) return 8u;
        return 4u;
    }
}

std::uint32_t step_internal_scale(std::uint32_t current, int dir) noexcept {
    static constexpr std::uint32_t kOrder[6] = {1u, 2u, 3u, 4u, 5u, 8u};
    const std::uint32_t cur = clamp_internal_scale(current);
    int idx = 3;
    for (int i = 0; i < 6; ++i) {
        if (kOrder[i] == cur) {
            idx = i;
            break;
        }
    }
    idx = (idx + (dir < 0 ? -1 : 1) + 6) % 6;
    return kOrder[idx];
}

const char *internal_scale_label(std::uint32_t scale) noexcept {
    switch (clamp_internal_scale(scale)) {
    case 1u: return "1x (PSP 480x272)";
    case 2u: return "2x (960x544)";
    case 3u: return "3x (1440x816)";
    case 4u: return "4x (1920x1088)";
    case 5u: return "5x (1440p)";
    case 8u: return "8x (4K)";
    default: return "4x (1920x1088)";
    }
}

const char *internal_scale_short_label(std::uint32_t scale) noexcept {
    switch (clamp_internal_scale(scale)) {
    case 1u: return "1x";
    case 2u: return "2x";
    case 3u: return "3x";
    case 4u: return "4x";
    case 5u: return "5x (1440p)";
    case 8u: return "8x (4K)";
    default: return "4x";
    }
}

bool parse_internal_scale(const std::string &text, std::uint32_t &out) noexcept {
    const std::string low = to_lower(trim(text));
    if (low == "native" || low == "psp" || low == "480x272") {
        out = 1u;
        return true;
    }
    if (low == "1080p" || low == "1920x1088") {
        out = 4u;
        return true;
    }
    if (low == "1440p" || low == "2400x1360" || low == "qhd") {
        out = 5u;
        return true;
    }
    if (low == "4k" || low == "2160p" || low == "3840x2176" || low == "uhd") {
        out = 8u;
        return true;
    }
    std::string num = low;
    if (!num.empty() && num.back() == 'x') num.pop_back();
    std::int32_t v = 0;
    if (!parse_int(num, v)) return false;
    if (v != 1 && v != 2 && v != 3 && v != 4 && v != 5 && v != 8) return false;
    out = static_cast<std::uint32_t>(v);
    return true;
}

std::int32_t clamp_volume(std::int32_t volume) noexcept {
    return std::clamp(volume, 0, 100);
}

const char *scale_filter_name(ScaleFilter filter) noexcept {
    switch (filter) {
    case ScaleFilter::Nearest: return "nearest";
    case ScaleFilter::Linear: return "linear";
    case ScaleFilter::SharpBilinear: return "sharp";
    }
    return "sharp";
}

const char *scale_filter_label(ScaleFilter filter) noexcept {
    switch (filter) {
    case ScaleFilter::Nearest: return "Nearest";
    case ScaleFilter::Linear: return "Linear";
    case ScaleFilter::SharpBilinear: return "Sharp AA";
    }
    return "Sharp AA";
}

bool parse_scale_filter(const std::string &text, ScaleFilter &out) noexcept {
    const std::string low = to_lower(trim(text));
    if (low == "nearest" || low == "point") {
        out = ScaleFilter::Nearest;
        return true;
    }
    if (low == "linear" || low == "bilinear") {
        out = ScaleFilter::Linear;
        return true;
    }
    if (low == "sharp" || low == "sharp_bilinear" || low == "sharp-bilinear" || low == "sharpbilinear" ||
        low == "sharpaa" || low == "sharp aa" || low == "aa") {
        out = ScaleFilter::SharpBilinear;
        return true;
    }
    return false;
}

ScaleFilter step_scale_filter(ScaleFilter current, int dir) noexcept {
    static constexpr ScaleFilter kOrder[3] = {
        ScaleFilter::Nearest,
        ScaleFilter::SharpBilinear,
        ScaleFilter::Linear,
    };
    int idx = 1;
    for (int i = 0; i < 3; ++i) {
        if (kOrder[i] == current) {
            idx = i;
            break;
        }
    }
    idx = (idx + (dir < 0 ? -1 : 1) + 3) % 3;
    return kOrder[idx];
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

const char *emulation_speed_ini_value(EmulationSpeed speed) noexcept {
    switch (speed) {
    case EmulationSpeed::Normal: return "off";
    case EmulationSpeed::Fast2x: return "2x";
    case EmulationSpeed::Fast4x: return "4x";
    case EmulationSpeed::Uncapped: return "uncapped";
    }
    return "off";
}

EmulationSpeed cycle_emulation_speed(EmulationSpeed current) noexcept {
    switch (current) {
    case EmulationSpeed::Normal: return EmulationSpeed::Fast2x;
    case EmulationSpeed::Fast2x: return EmulationSpeed::Fast4x;
    case EmulationSpeed::Fast4x: return EmulationSpeed::Normal;
    case EmulationSpeed::Uncapped: return EmulationSpeed::Normal;
    }
    return EmulationSpeed::Normal;
}

bool parse_emulation_speed(const std::string &text, EmulationSpeed &out) noexcept {
    const std::string low = to_lower(trim(text));
    if (low == "off" || low == "1" || low == "1x" || low == "normal") {
        out = EmulationSpeed::Normal;
        return true;
    }
    if (low == "2" || low == "2x" || low == "fast2x") {
        out = EmulationSpeed::Fast2x;
        return true;
    }
    if (low == "4" || low == "4x" || low == "fast4x") {
        out = EmulationSpeed::Fast4x;
        return true;
    }
    if (low == "uncapped" || low == "max" || low == "unlimited") {
        out = EmulationSpeed::Uncapped;
        return true;
    }
    return false;
}

const char *reward_multiplier_label(RewardMultiplier mult) noexcept {
    switch (mult) {
    case RewardMultiplier::Zero: return "0x";
    case RewardMultiplier::Half: return "0.5x";
    case RewardMultiplier::Normal: return "1x";
    case RewardMultiplier::Double: return "2x";
    case RewardMultiplier::Quad: return "4x";
    }
    return "1x";
}

const char *reward_multiplier_ini_value(RewardMultiplier mult) noexcept {
    switch (mult) {
    case RewardMultiplier::Zero: return "0";
    case RewardMultiplier::Half: return "0.5";
    case RewardMultiplier::Normal: return "1";
    case RewardMultiplier::Double: return "2";
    case RewardMultiplier::Quad: return "4";
    }
    return "1";
}

bool parse_reward_multiplier(const std::string &text, RewardMultiplier &out) noexcept {
    std::string low = to_lower(trim(text));
    if (!low.empty() && low.back() == 'x') low.pop_back();
    if (low == "0" || low == "0.0") { out = RewardMultiplier::Zero; return true; }
    if (low == "0.5" || low == ".5" || low == "half") { out = RewardMultiplier::Half; return true; }
    if (low == "1" || low == "1.0" || low == "normal") { out = RewardMultiplier::Normal; return true; }
    if (low == "2" || low == "2.0" || low == "double") { out = RewardMultiplier::Double; return true; }
    if (low == "4" || low == "4.0" || low == "quad") { out = RewardMultiplier::Quad; return true; }
    return false;
}

std::uint32_t apply_reward_multiplier(std::uint32_t base_value, RewardMultiplier mult,
                                      std::uint32_t max_value) noexcept {
    std::uint64_t scaled = base_value;
    switch (mult) {
    case RewardMultiplier::Zero: scaled = 0u; break;
    case RewardMultiplier::Half:
        scaled = base_value == 0u ? 0u : std::max<std::uint64_t>(1u, static_cast<std::uint64_t>(base_value) / 2u);
        break;
    case RewardMultiplier::Normal: scaled = base_value; break;
    case RewardMultiplier::Double: scaled = static_cast<std::uint64_t>(base_value) * 2u; break;
    case RewardMultiplier::Quad: scaled = static_cast<std::uint64_t>(base_value) * 4u; break;
    }
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(scaled, max_value));
}

void HostOptions::sanitize() noexcept {
    scale = clamp_window_scale(scale);
    internal_scale = clamp_internal_scale(internal_scale);
    volume = clamp_volume(volume);
    if (filter != ScaleFilter::Nearest && filter != ScaleFilter::Linear &&
        filter != ScaleFilter::SharpBilinear) {
        filter = ScaleFilter::SharpBilinear;
    }
    if (static_cast<std::uint8_t>(exp_multiplier) > static_cast<std::uint8_t>(RewardMultiplier::Quad)) {
        exp_multiplier = RewardMultiplier::Normal;
    }
    if (static_cast<std::uint8_t>(gil_multiplier) > static_cast<std::uint8_t>(RewardMultiplier::Quad)) {
        gil_multiplier = RewardMultiplier::Normal;
    }
    if (static_cast<std::uint8_t>(speed) > static_cast<std::uint8_t>(EmulationSpeed::Uncapped)) {
        speed = EmulationSpeed::Normal;
    }
    if (last_fast_speed == EmulationSpeed::Normal ||
        static_cast<std::uint8_t>(last_fast_speed) > static_cast<std::uint8_t>(EmulationSpeed::Uncapped)) {
        last_fast_speed = EmulationSpeed::Fast2x;
    }
}

void HostOptions::reset_authentic_defaults() noexcept {
    const std::string keep_iso = iso_path;
    *this = HostOptions{};
    iso_path = keep_iso;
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
                std::uint32_t s = out.scale;
                if (parse_window_scale(val, s)) out.scale = s;
            } else if (key == "internal_scale") {
                std::uint32_t isc = out.internal_scale;
                if (parse_internal_scale(val, isc)) out.internal_scale = isc;
            } else if (key == "fullscreen") {
                out.fullscreen = parse_bool(val, out.fullscreen);
            } else if (key == "filter") {
                ScaleFilter f = out.filter;
                if (parse_scale_filter(val, f)) out.filter = f;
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
        } else if (section == "boosts") {
            if (key == "random_encounters") {
                out.random_encounters = parse_bool(val, out.random_encounters);
            } else if (key == "exp_multiplier") {
                RewardMultiplier m = out.exp_multiplier;
                if (parse_reward_multiplier(val, m)) out.exp_multiplier = m;
            } else if (key == "gil_multiplier") {
                RewardMultiplier m = out.gil_multiplier;
                if (parse_reward_multiplier(val, m)) out.gil_multiplier = m;
            } else if (key == "fast_forward") {
                EmulationSpeed sp = out.speed;
                if (parse_emulation_speed(val, sp)) {
                    out.speed = sp;
                    if (sp != EmulationSpeed::Normal) out.last_fast_speed = sp;
                }
            }
        } else if (section == "paths") {
            if (key == "iso_path") {
                out.iso_path = val;
            }
        }
    }
    out.sanitize();
}

std::string format_host_options_ini(const HostOptions &opts) {
    HostOptions clean = opts;
    clean.sanitize();
    std::ostringstream out;
    out << "# Lunarian configuration (shared by launcher and windowed runtime; CLI flags override per session)\n"
        << "[Display]\n"
        << "scale=" << window_scale_ini_value(clean.scale) << "\n"
        << "internal_scale=" << clean.internal_scale << "\n"
        << "fullscreen=" << (clean.fullscreen ? 1 : 0) << "\n"
        << "filter=" << scale_filter_name(clean.filter) << "\n"
        << "show_fps=" << (clean.show_fps ? 1 : 0) << "\n"
        << "\n"
        << "[Audio]\n"
        << "muted=" << (clean.muted ? 1 : 0) << "\n"
        << "volume=" << clean.volume << "\n"
        << "\n"
        << "[Boosts]\n"
        << "fast_forward=" << emulation_speed_ini_value(clean.speed) << "\n"
        << "random_encounters=" << (clean.random_encounters ? 1 : 0) << "\n"
        << "exp_multiplier=" << reward_multiplier_ini_value(clean.exp_multiplier) << "\n"
        << "gil_multiplier=" << reward_multiplier_ini_value(clean.gil_multiplier) << "\n";
    if (!clean.iso_path.empty()) {
        out << "\n[Paths]\n"
            << "iso_path=" << clean.iso_path << "\n";
    }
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

bool load_host_options_with_fallback(const std::filesystem::path &path, HostOptions &out) {
    if (path.empty()) return false;
    if (load_host_options_file(path, out)) return true;
    const auto legacy = path.parent_path() / "ff4_recomp.ini";
    if (legacy != path) {
        return load_host_options_file(legacy, out);
    }
    return false;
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
