// Standalone Lunarian runtime CLI.
// Loads decrypted ULUS10560 main.elf, binds auto-generated AOT units and
// fail-closed HLE services, executes the game, and reports full diagnostics.
#include "kernel/kernel.hpp"
#include "platform/host_options.hpp"
#include "profile.hpp"
#include "qol/gameplay_boosts.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/runtime.hpp"
#include "psprecomp/sha256.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr const char *kExpectedMainElfSha256 =
    "005d936c35eb2390e4f18c0870252cbd70b07589d05473ffd87429629f17a19d";

struct CliOptions {
    std::filesystem::path elf_path{"local/decrypted/main.elf"};
    std::filesystem::path iso_path;
    std::filesystem::path ms0_path{"local/runner-ms0"};
    std::uint64_t max_dispatches{50'000'000u};
    bool max_dispatches_set{false};
    bool trace_hle{false};
    bool trace_kernel{false};
    bool trace_io{false};
    bool hle_histogram{false};
    ff4_runner::MediaOptions media{};
    std::optional<std::uint32_t> stop_at_pc;
    std::set<std::uint32_t> watch_pcs;
};

struct PcObserverState {
    std::optional<std::uint32_t> stop_at_pc;
    std::set<std::uint32_t> watch_pcs;
    std::set<std::uint32_t> hit_watch_pcs;
};

PcObserverState g_observer;

void observe_pc(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx, std::uint32_t pc) {
    if (g_observer.watch_pcs.contains(pc) && g_observer.hit_watch_pcs.insert(pc).second) {
        std::cout << "[watch] reached pc=" << psprecomp::hex32(pc)
                  << " ra=" << psprecomp::hex32(ctx.gpr[31])
                  << " sp=" << psprecomp::hex32(ctx.gpr[29])
                  << " a0=" << psprecomp::hex32(ctx.gpr[4])
                  << " a1=" << psprecomp::hex32(ctx.gpr[5])
                  << " thread=\"" << psprecomp::runtime_thread_name() << "\""
                  << " t=" << ff4_runner::kernel().now_us() << "us\n";
    }
    if (g_observer.stop_at_pc && pc == *g_observer.stop_at_pc) {
        rt.stop("Reached --stop-at-pc " + psprecomp::hex32(pc));
    }
}

void on_pre_dispatch(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx, std::uint32_t pc,
                     std::int32_t) {
    observe_pc(rt, ctx, pc);
}

void on_pre_chained(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx, std::uint32_t pc,
                    std::uint32_t) {
    observe_pc(rt, ctx, pc);
}

std::uint32_t parse_u32(const char *text, const char *flag) {
    char *end = nullptr;
    const unsigned long value = std::strtoul(text, &end, 0);
    if (end == text || *end != '\0')
        throw psprecomp::Error(std::string("Invalid integer for ") + flag + ": " + text);
    return static_cast<std::uint32_t>(value);
}

std::uint64_t parse_u64(const char *text, const char *flag) {
    char *end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (end == text || *end != '\0')
        throw psprecomp::Error(std::string("Invalid integer for ") + flag + ": " + text);
    return static_cast<std::uint64_t>(value);
}

std::uint32_t parse_button_mask(const std::string &spec) {
    std::uint32_t mask = 0u;
    std::size_t pos = 0u;
    while (pos < spec.size()) {
        std::size_t sep = spec.find_first_of(",+", pos);
        if (sep == std::string::npos) sep = spec.size();
        std::string tok = spec.substr(pos, sep - pos);
        for (char &c : tok) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (tok == "select") mask |= 0x000001u;
        else if (tok == "start") mask |= 0x000008u;
        else if (tok == "up") mask |= 0x000010u;
        else if (tok == "right") mask |= 0x000020u;
        else if (tok == "down") mask |= 0x000040u;
        else if (tok == "left") mask |= 0x000080u;
        else if (tok == "l" || tok == "ltrigger") mask |= 0x000100u;
        else if (tok == "r" || tok == "rtrigger") mask |= 0x000200u;
        else if (tok == "triangle") mask |= 0x001000u;
        else if (tok == "circle") mask |= 0x002000u;
        else if (tok == "cross") mask |= 0x004000u;
        else if (tok == "square") mask |= 0x008000u;
        else if (!tok.empty()) mask |= parse_u32(tok.c_str(), "--inject-input");
        pos = (sep < spec.size()) ? sep + 1u : spec.size();
    }
    return mask;
}

void append_input_injection(const char *text, std::vector<ff4_runner::InputInjection> &out) {
    const std::string s(text);
    std::vector<std::string> parts;
    std::size_t pos = 0u;
    while (pos <= s.size()) {
        const std::size_t sep = s.find(':', pos);
        if (sep == std::string::npos) {
            parts.push_back(s.substr(pos));
            break;
        }
        parts.push_back(s.substr(pos, sep - pos));
        pos = sep + 1u;
    }
    if (parts.size() != 3u && parts.size() != 5u) {
        throw psprecomp::Error(
            "Expected --inject-input <vblank>:<buttons>:<duration>[:<period>:<end>], got: " + s);
    }
    const std::uint64_t start = parse_u64(parts[0].c_str(), "--inject-input");
    const std::uint32_t buttons = parse_button_mask(parts[1]);
    const std::uint32_t duration = std::max<std::uint32_t>(1u, parse_u32(parts[2].c_str(), "--inject-input"));
    if (parts.size() == 3u) {
        out.push_back(ff4_runner::InputInjection{start, buttons, duration});
        return;
    }
    const std::uint64_t period = std::max<std::uint64_t>(1u, parse_u64(parts[3].c_str(), "--inject-input"));
    const std::uint64_t end = parse_u64(parts[4].c_str(), "--inject-input");
    for (std::uint64_t f = start; f <= end; f += period) {
        out.push_back(ff4_runner::InputInjection{f, buttons, duration});
    }
}

void print_usage() {
    std::cout
        << "Usage: lunarian_runtime [options]\n"
        << "  --elf <path>             Decrypted FF4 main.elf (default: local/decrypted/main.elf)\n"
        << "  --iso <path>             Read-only FF4 PSP ISO image (mounts disc0:)\n"
        << "  --ms0 <path>             Writable Memory Stick directory (default: local/runner-ms0)\n"
        << "  --max-dispatches <N>     Outer dispatch limit (default: 50000000 headless, unlimited with --window; 0 = unlimited)\n"
        << "  --max-frames <N>         Stop cleanly after presenting N display frames (0 = unlimited)\n"
        << "  --window                 Open native Win32 display window (default: headless)\n"
        << "  --scale <preset>         Window scale: 1..4 (1x..4x), 1440p, or 4k (default: 2 -> 960x544)\n"
        << "  --internal-scale <N>     D3D11 GE internal resolution: 1, 2, 3, 4, 5 (1440p), or 8 (4K) (default: 4 in --window)\n"
        << "  --filter <mode>          Window scaling filter: nearest, sharp, or linear (default: sharp)\n"
        << "  --volume <0..100>        Master host audio volume percent (default: 100)\n"
        << "  --no-encounters          Disable random encounters (scripted/boss battles remain active)\n"
        << "  --exp-mult <0|0.5|1|2|4> Post-battle EXP multiplier (default: 1)\n"
        << "  --gil-mult <0|0.5|1|2|4> Post-battle Gil multiplier (default: 1)\n"
        << "  --pace                   Pace VBlanks to real time 60000/1001 Hz (enabled automatically with --window)\n"
        << "  --dump-frame <dir>       Write headless PNG frames into directory\n"
        << "  --dump-every <N>         Dump every Nth presented frame (plus first non-black frame; default: 1)\n"
        << "  --dump-range <start:end> Restrict --dump-frame output to frames in [start, end]\n"
        << "  --dump-overlay-preview <png>  Write a headless PNG preview of the R3 overlay over a live frame\n"
        << "  --inject-input <spec>    Inject PSP buttons: <v:b:d> or repeating <v:b:d:period:end>\n"
        << "  --profile <start:end>    Print per-frame timing breakdown over frame range [start, end]\n"
        << "  --watch-pc <hex>         Log first entry to guest PC (repeatable)\n"
        << "  --stop-at-pc <hex>       Stop cleanly when entering guest PC\n"
        << "  --enable-ge-capture      Enable developer F9 60-frame GE trace capture hotkey\n"
        << "  --trace-hle              Log every HLE call\n"
        << "  --trace-kernel           Log kernel thread/alloc/callback transitions\n"
        << "  --trace-io               Log IoFileMgr operations\n"
        << "  --hle-histogram          Print HLE call histogram on stop (requires PSPRECOMP_HLE_HISTOGRAM=1)\n";
}

bool parse_args(int argc, char **argv, CliOptions &out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto need_value = [&](const char *flag) -> const char * {
            if (i + 1 >= argc) throw psprecomp::Error(std::string("Missing argument for ") + flag);
            return argv[++i];
        };
        if (arg == "-h" || arg == "--help") {
            print_usage();
            return false;
        } else if (arg == "--elf") {
            out.elf_path = need_value("--elf");
        } else if (arg == "--iso") {
            out.iso_path = need_value("--iso");
        } else if (arg == "--ms0") {
            out.ms0_path = need_value("--ms0");
        } else if (arg == "--max-dispatches") {
            out.max_dispatches = parse_u64(need_value("--max-dispatches"), "--max-dispatches");
            out.max_dispatches_set = true;
        } else if (arg == "--max-frames") {
            out.media.max_frames = parse_u64(need_value("--max-frames"), "--max-frames");
        } else if (arg == "--window") {
            out.media.windowed = true;
            out.media.pace_realtime = true;
        } else if (arg == "--scale") {
            const std::string val(need_value("--scale"));
            std::uint32_t sc = 2u;
            if (!ff4_runner::platform::parse_window_scale(val, sc)) {
                throw psprecomp::Error("Expected --scale 1..4|1440p|4k, got: " + val);
            }
            out.media.window_scale = sc;
            out.media.window_scale_set = true;
        } else if (arg == "--internal-scale") {
            const std::string val(need_value("--internal-scale"));
            std::uint32_t isc = 4u;
            if (!ff4_runner::platform::parse_internal_scale(val, isc)) {
                throw psprecomp::Error("Expected --internal-scale 1|2|3|4|5|8 (or 1440p/4k), got: " + val);
            }
            out.media.internal_scale = isc;
            out.media.internal_scale_set = true;
        } else if (arg == "--filter") {
            const std::string mode(need_value("--filter"));
            ff4_runner::platform::ScaleFilter f{};
            if (!ff4_runner::platform::parse_scale_filter(mode, f)) {
                throw psprecomp::Error("Expected --filter nearest|sharp|linear, got: " + mode);
            }
            out.media.filter = f;
            out.media.filter_set = true;
        } else if (arg == "--volume") {
            const std::uint32_t vol = parse_u32(need_value("--volume"), "--volume");
            if (vol > 100u) throw psprecomp::Error("Expected --volume 0..100, got: " + std::to_string(vol));
            out.media.volume = static_cast<std::int32_t>(vol);
            out.media.volume_set = true;
        } else if (arg == "--no-encounters") {
            out.media.no_encounters = true;
        } else if (arg == "--exp-mult") {
            const std::string val(need_value("--exp-mult"));
            ff4_runner::platform::RewardMultiplier mult{};
            if (!ff4_runner::platform::parse_reward_multiplier(val, mult)) {
                throw psprecomp::Error("Expected --exp-mult 0|0.5|1|2|4, got: " + val);
            }
            out.media.exp_mult = mult;
            out.media.exp_mult_set = true;
        } else if (arg == "--gil-mult") {
            const std::string val(need_value("--gil-mult"));
            ff4_runner::platform::RewardMultiplier mult{};
            if (!ff4_runner::platform::parse_reward_multiplier(val, mult)) {
                throw psprecomp::Error("Expected --gil-mult 0|0.5|1|2|4, got: " + val);
            }
            out.media.gil_mult = mult;
            out.media.gil_mult_set = true;
        } else if (arg == "--pace") {
            out.media.pace_realtime = true;
        } else if (arg == "--dump-frame") {
            out.media.dump_frame_dir = need_value("--dump-frame");
        } else if (arg == "--dump-every") {
            out.media.dump_every = parse_u32(need_value("--dump-every"), "--dump-every");
        } else if (arg == "--dump-range") {
            const std::string spec(need_value("--dump-range"));
            const std::size_t colon = spec.find(':');
            if (colon == std::string::npos)
                throw psprecomp::Error("Expected --dump-range <start>:<end>, got: " + spec);
            out.media.dump_start_frame = parse_u64(spec.substr(0u, colon).c_str(), "--dump-range");
            out.media.dump_end_frame = parse_u64(spec.substr(colon + 1u).c_str(), "--dump-range");
        } else if (arg == "--dump-overlay-preview") {
            out.media.dump_overlay_preview_path = need_value("--dump-overlay-preview");
        } else if (arg == "--inject-input") {
            append_input_injection(need_value("--inject-input"), out.media.injected_inputs);
        } else if (arg == "--profile") {
            const std::string spec(need_value("--profile"));
            const std::size_t colon = spec.find(':');
            if (colon == std::string::npos)
                throw psprecomp::Error("Expected --profile <start>:<end>, got: " + spec);
            out.media.profile_start_frame = parse_u64(spec.substr(0u, colon).c_str(), "--profile");
            out.media.profile_end_frame = parse_u64(spec.substr(colon + 1u).c_str(), "--profile");
        } else if (arg == "--watch-pc") {
            out.watch_pcs.insert(parse_u32(need_value("--watch-pc"), "--watch-pc"));
        } else if (arg == "--stop-at-pc") {
            out.stop_at_pc = parse_u32(need_value("--stop-at-pc"), "--stop-at-pc");
        } else if (arg == "--enable-ge-capture") {
            out.media.enable_ge_capture = true;
        } else if (arg == "--trace-hle") {
            out.trace_hle = true;
        } else if (arg == "--trace-kernel") {
            out.trace_kernel = true;
        } else if (arg == "--trace-io") {
            out.trace_io = true;
        } else if (arg == "--hle-histogram") {
            out.hle_histogram = true;
        } else {
            throw psprecomp::Error("Unknown argument: " + arg);
        }
    }
    return true;
}

bool is_expected_stop_reason(const std::string &reason) noexcept {
    return reason == "Display window closed by user" ||
           reason.starts_with("Reached --max-frames limit") ||
           reason.starts_with("Reached --stop-at-pc ");
}

void write_last_stop_log(const std::filesystem::path &ms0_path, const std::string &text) {
    if (ms0_path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(ms0_path, ec);
    const auto log_path = ms0_path / "lunarian_last_stop.txt";
    std::ofstream out(log_path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm_val{};
#if defined(_WIN32)
    localtime_s(&tm_val, &tt);
#else
    localtime_r(&tt, &tm_val);
#endif
    char stamp[64];
    std::snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:%02d",
                  tm_val.tm_year + 1900, tm_val.tm_mon + 1, tm_val.tm_mday,
                  tm_val.tm_hour, tm_val.tm_min, tm_val.tm_sec);
    out << "# Lunarian diagnostic stop log (" << stamp << ")\n" << text;
    out.flush();
    std::cerr << "[lunarian] wrote diagnostic stop log: " << log_path.string() << "\n";
}

} // namespace

int ff4_runner_main(int argc, char **argv) {
    CliOptions cli;
    bool args_parsed = false;
    try {
        if (!parse_args(argc, argv, cli)) return 0;
        args_parsed = true;

        const auto elf = psprecomp::Elf32Image::from_file(cli.elf_path);
        const std::string sha = psprecomp::sha256_file(cli.elf_path);
        std::cout << "[ff4_recomp] ELF: " << cli.elf_path.string() << "\n"
                  << "[ff4_recomp] SHA-256: " << sha << "\n";
        if (sha != kExpectedMainElfSha256) {
            std::cerr << "[ff4_recomp] warning: ELF SHA-256 differs from expected ULUS10560 v1.00 ("
                      << kExpectedMainElfSha256 << ")\n";
        }

        psprecomp::Runtime runtime;
        const auto reloc = elf.load_and_relocate(runtime.memory());
        if (reloc.invalid != 0u || reloc.unsupported != 0u) {
            throw psprecomp::Error("ELF relocation errors: invalid=" + std::to_string(reloc.invalid) +
                                   " unsupported=" + std::to_string(reloc.unsupported));
        }
        const auto module = elf.find_module_info(runtime.memory());
        if (!module) throw psprecomp::Error("Unable to locate PSP module_info in ELF");

        std::uint64_t image_end = psprecomp::kDefaultPspUserLoadBase;
        for (std::size_t i = 0; i < elf.segments().size(); ++i) {
            const auto &seg = elf.segments()[i];
            if (seg.type == 1u) {
                image_end = std::max(
                    image_end, static_cast<std::uint64_t>(elf.segment_runtime_address(i)) + seg.memory_size);
            }
        }
        if (image_end >= ff4_runner::kUserMemoryEnd)
            throw psprecomp::Error("ELF image exceeds 32 MiB PSP-1000 RAM");

        psprecomp::register_generated_functions(runtime);

        ff4_runner::ProfileOptions profile_opts;
        profile_opts.disc_image = cli.iso_path;
        profile_opts.memory_stick = cli.ms0_path;
        profile_opts.trace_hle = cli.trace_hle;
        profile_opts.trace_kernel = cli.trace_kernel;
        profile_opts.trace_io = cli.trace_io;
        profile_opts.media = cli.media;
        profile_opts.media.ms0_dir = cli.ms0_path;
        if (profile_opts.media.windowed && profile_opts.media.options_ini_path.empty()) {
            profile_opts.media.options_ini_path = cli.ms0_path / "lunarian.ini";
        }
        const std::size_t bound_count =
            ff4_runner::install_profile(runtime, module->gp, static_cast<std::uint32_t>(image_end), profile_opts);

        std::cout << "[ff4_recomp] module=\"" << module->name
                  << "\" entry=" << psprecomp::hex32(elf.runtime_entry())
                  << " gp=" << psprecomp::hex32(module->gp)
                  << " image_end=" << psprecomp::hex32(static_cast<std::uint32_t>(image_end))
                  << " registered_fns=" << runtime.function_count()
                  << " bound_hle=" << bound_count << "\n";

        g_observer = PcObserverState{};
        g_observer.stop_at_pc = cli.stop_at_pc;
        g_observer.watch_pcs = cli.watch_pcs;
        if (cli.stop_at_pc || !cli.watch_pcs.empty()) {
            psprecomp::set_runtime_pre_dispatch_hook(&on_pre_dispatch);
            psprecomp::set_runtime_pre_chained_call_hook(&on_pre_chained);
        }

        auto &cpu = runtime.cpu();
        cpu.set_gpr(4, 0u);
        cpu.set_gpr(5, 0u);
        ff4_runner::kernel().start_loader_thread(cpu, elf.runtime_entry());

        const std::uint64_t effective_max_dispatches =
            (!cli.max_dispatches_set && cli.media.windowed) || (cli.max_dispatches_set && cli.max_dispatches == 0u)
                ? std::numeric_limits<std::uint64_t>::max()
                : cli.max_dispatches;

        runtime.run(cpu.pc, effective_max_dispatches);

        psprecomp::set_runtime_pre_dispatch_hook(nullptr);
        psprecomp::set_runtime_pre_chained_call_hook(nullptr);

        std::ostringstream stop_summary;
        stop_summary << "[ff4_recomp] STOPPED: " << runtime.stop_reason() << "\n"
                     << "[ff4_recomp] thread=\"" << psprecomp::runtime_thread_name()
                     << "\" uid=" << psprecomp::hex32(static_cast<std::uint32_t>(psprecomp::runtime_thread_uid()))
                     << " pc=" << psprecomp::hex32(cpu.pc)
                     << " ra=" << psprecomp::hex32(cpu.gpr[31])
                     << " sp=" << psprecomp::hex32(cpu.gpr[29])
                     << " gp=" << psprecomp::hex32(cpu.gpr[28]) << "\n"
                     << "[ff4_recomp] a0=" << psprecomp::hex32(cpu.gpr[4])
                     << " a1=" << psprecomp::hex32(cpu.gpr[5])
                     << " a2=" << psprecomp::hex32(cpu.gpr[6])
                     << " a3=" << psprecomp::hex32(cpu.gpr[7])
                     << " v0=" << psprecomp::hex32(cpu.gpr[2]) << "\n"
                     << "[ff4_recomp] " << ff4_runner::kernel().describe_threads() << "\n";

        const auto ms = ff4_runner::media_summary();
        const auto as = ff4_runner::audio_summary();
        const auto ps = ff4_runner::psmf_summary();
        stop_summary << "[ff4_recomp] gpu: lists=" << ms.ge_lists
                     << " prims=" << ms.ge_primitives
                     << " sprites=" << ms.ge_sprites
                     << " tris=" << ms.ge_triangles
                     << " transfers=" << ms.ge_transfers
                     << " px_written=" << ms.ge_pixels_written << "\n"
                     << "[ff4_recomp] display: presented=" << ms.frames_presented
                     << " dumped=" << ms.frames_dumped
                     << " first_non_black_frame=" << ms.first_non_black_frame
                     << " (" << ms.first_non_black_pixels << " px)\n"
                     << "[ff4_recomp] audio: out2_bufs=" << as.output2_buffers
                     << " ch_bufs=" << as.audio_buffers
                     << " frames=" << as.audio_frames
                     << " sas_renders=" << as.sas_renders
                     << " sas_key_ons=" << as.sas_key_ons
                     << " atrac_tracks=" << as.atrac_tracks_opened
                     << " atrac_decodes=" << as.atrac_decodes << "\n"
                     << "[ff4_recomp] psmf: movies=" << ps.movies_opened
                     << " video_frames=" << ps.video_frames
                     << " audio_frames=" << ps.audio_frames << "\n";

        const auto boost_cfg = ff4_runner::qol::gameplay_boosts();
        const auto boost_st = ff4_runner::qol::gameplay_boost_stats();
        if (boost_cfg.any_active() || boost_st.suppressed_encounters > 0u || boost_st.scaled_battles > 0u) {
            stop_summary << "[ff4_recomp] boosts: random_encounters="
                         << (boost_cfg.random_encounters ? "on" : "off")
                         << " exp=" << ff4_runner::platform::reward_multiplier_label(boost_cfg.exp_multiplier)
                         << " gil=" << ff4_runner::platform::reward_multiplier_label(boost_cfg.gil_multiplier)
                         << " suppressed_encounters=" << boost_st.suppressed_encounters
                         << " scaled_battles=" << boost_st.scaled_battles << "\n";
        }

        const std::string stop_text = stop_summary.str();
        std::cout << "\n" << stop_text;
        if (!is_expected_stop_reason(runtime.stop_reason())) {
            write_last_stop_log(cli.ms0_path, stop_text);
        }

        if (!cli.watch_pcs.empty()) {
            std::cout << "[ff4_recomp] watched PCs hit: " << g_observer.hit_watch_pcs.size()
                      << " / " << cli.watch_pcs.size() << "\n";
        }
        if (cli.hle_histogram) runtime.report_hle_histogram(30u);
        ff4_runner::shutdown_profile();
        return 0;
    } catch (const std::exception &ex) {
        const std::string fatal_msg = std::string("[ff4_recomp] FATAL: ") + ex.what() + "\n";
        std::cerr << fatal_msg;
        if (args_parsed) {
            write_last_stop_log(cli.ms0_path, fatal_msg);
        }
        return 1;
    }
}
