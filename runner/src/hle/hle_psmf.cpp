// scePsmfPlayer (13 imports) and sceMpeg (2 imports) HLE bindings for the standalone FF4 runner.
#include "hle_common.hpp"
#include "movie/psmf_player.hpp"

#include "psprecomp/common.hpp"

#include <bit>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>

namespace ff4_runner {
namespace {

struct PsmfHleState {
    std::map<std::uint32_t, std::unique_ptr<movie::PsmfPlayer>> players;
    std::uint32_t next_handle{0x09000001u};
    PsmfSummary summary{};
};

PsmfHleState &psmf_state() {
    static PsmfHleState state;
    return state;
}

movie::PsmfPlayer *find_player(std::uint32_t handle_ptr) {
    const std::uint32_t key = psprecomp::GuestMemory::canonical(handle_ptr);
    const auto it = psmf_state().players.find(key);
    return it == psmf_state().players.end() ? nullptr : it->second.get();
}

} // namespace

PsmfSummary psmf_summary() noexcept { return psmf_state().summary; }

void shutdown_psmf() { psmf_state().players.clear(); }

void register_psmf(HleRegistrar &hle) {
    shutdown_psmf();
    psmf_state() = PsmfHleState{};

    // sceMpegInit / sceMpegFinish
    hle.add("sceMpeg", 0x682A619Bu, "sceMpegInit", [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 0u); });
    hle.add("sceMpeg", 0x874624D6u, "sceMpegFinish", [](Runtime &, AllegrexContext &ctx) { kernel().finish(ctx, 0u); });

    // scePsmfPlayerCreate(SceUID *psmf, ScePsmfPlayerCreateData *data)
    hle.add("scePsmfPlayer", 0x235D8787u, "scePsmfPlayerCreate", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t handle_ptr = arg(ctx, 0);
        if (handle_ptr == 0u || !rt.memory().contains(handle_ptr, 4u)) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        auto player = std::make_unique<movie::PsmfPlayer>();
        player->create();
        const std::uint32_t key = psprecomp::GuestMemory::canonical(handle_ptr);
        psmf_state().players[key] = std::move(player);
        rt.memory().store32(handle_ptr, psmf_state().next_handle++);
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerDelete(SceUID *psmf)
    hle.add("scePsmfPlayer", 0x9B71A274u, "scePsmfPlayerDelete", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t handle_ptr = arg(ctx, 0);
        const std::uint32_t key = psprecomp::GuestMemory::canonical(handle_ptr);
        psmf_state().players.erase(key);
        if (handle_ptr != 0u && rt.memory().contains(handle_ptr, 4u)) rt.memory().store32(handle_ptr, 0u);
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerConfigPlayer(SceUID *psmf, int configMode, int configAttr)
    hle.add("scePsmfPlayer", 0x1E57A8E7u, "scePsmfPlayerConfigPlayer", [](Runtime &, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        if (player == nullptr) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        const bool ok = player->configure(arg(ctx, 1), arg(ctx, 2));
        kernel().finish(ctx, ok ? 0u : movie::psmf_error::kInvalidParam);
    });

    // scePsmfPlayerSetPsmf(SceUID *psmf, const char *filename)
    hle.add("scePsmfPlayer", 0x3D6D25A9u, "scePsmfPlayerSetPsmf", [](Runtime &rt, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        const std::string filename = read_cstring(rt.memory(), arg(ctx, 1), 256u);
        if (player == nullptr || filename.empty()) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        const auto slice = resolve_guest_file_slice(filename);
        if (!slice.valid) {
            std::cerr << "[psmf] unable to open \"" << filename << "\"\n";
            kernel().finish(ctx, 0x80010002u);
            return;
        }

        movie::PsmfPlayer::ReadFn reader;
        if (slice.is_disc) {
            const std::uint64_t base = slice.disc_offset;
            const std::uint64_t len = slice.size;
            reader = [base, len](std::uint64_t off, std::span<std::uint8_t> out) -> std::size_t {
                if (off >= len) return 0u;
                const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), len - off));
                return read_disc_slice(base + off, out.first(n));
            };
        } else {
            auto host_file = std::make_shared<std::ifstream>(slice.host_path, std::ios::binary);
            if (!*host_file) {
                kernel().finish(ctx, 0x80010002u);
                return;
            }
            const std::uint64_t len = slice.size;
            reader = [host_file, len](std::uint64_t off, std::span<std::uint8_t> out) -> std::size_t {
                if (off >= len) return 0u;
                const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), len - off));
                host_file->clear();
                host_file->seekg(static_cast<std::streamoff>(off));
                host_file->read(reinterpret_cast<char *>(out.data()), static_cast<std::streamsize>(n));
                return static_cast<std::size_t>(host_file->gcount());
            };
        }

        if (!player->set_psmf(std::move(reader), slice.size)) {
            std::cerr << "[psmf] invalid PSMF header in \"" << filename << "\"\n";
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        ++psmf_state().summary.movies_opened;
        const auto &h = player->header();
        std::cout << "[psmf] opened \"" << filename << "\" size=" << slice.size
                  << " stream_off=" << psprecomp::hex32(h.stream_offset)
                  << " stream_size=" << h.stream_size
                  << " pts=" << h.first_pts << ".." << h.last_pts << "\n";
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerReleasePsmf(SceUID *psmf)
    hle.add("scePsmfPlayer", 0xE792CD94u, "scePsmfPlayerReleasePsmf", [](Runtime &, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        if (player == nullptr) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        player->release_psmf();
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerGetPsmfInfo(SceUID *psmf, ScePsmfPlayerInfo *info)
    hle.add("scePsmfPlayer", 0xDF089680u, "scePsmfPlayerGetPsmfInfo", [](Runtime &rt, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        const std::uint32_t info_ptr = arg(ctx, 1);
        if (player == nullptr || info_ptr == 0u || !rt.memory().contains(info_ptr, 20u)) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        const auto &h = player->header();
        rt.memory().store32(info_ptr + 0u, static_cast<std::uint32_t>(h.last_pts));
        rt.memory().store32(info_ptr + 4u, 1u); // avcStreamNum
        rt.memory().store32(info_ptr + 8u, 1u); // atracStreamNum
        rt.memory().store32(info_ptr + 12u, 0u); // pcmStreamNum
        rt.memory().store32(info_ptr + 16u, h.version);
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerStart(SceUID *psmf, ScePsmfPlayerData *initPlayInfo, int initPts)
    hle.add("scePsmfPlayer", 0x95A84EE5u, "scePsmfPlayerStart", [](Runtime &, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        if (player == nullptr) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        const bool ok = player->start(kernel().now_us(), arg(ctx, 2));
        kernel().finish(ctx, ok ? 0u : movie::psmf_error::kInvalidParam);
    });

    // scePsmfPlayerStop(SceUID *psmf)
    hle.add("scePsmfPlayer", 0x1078C008u, "scePsmfPlayerStop", [](Runtime &, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        if (player == nullptr) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        player->stop();
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerUpdate(SceUID *psmf)
    hle.add("scePsmfPlayer", 0xA0B8CA55u, "scePsmfPlayerUpdate", [](Runtime &, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        if (player == nullptr) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        player->update(kernel().now_us());
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerGetCurrentStatus(SceUID *psmf)
    hle.add("scePsmfPlayer", 0xF8EF08A6u, "scePsmfPlayerGetCurrentStatus", [](Runtime &, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        kernel().finish(ctx, player != nullptr ? player->status() : movie::psmf_status::kNone);
    });

    // scePsmfPlayerGetCurrentPts(SceUID *psmf, u32 *pts)
    // Verified from FF4 callsite (0x08914B74): 32-bit output pointer on stack!
    hle.add("scePsmfPlayer", 0x3ED62233u, "scePsmfPlayerGetCurrentPts", [](Runtime &rt, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        const std::uint32_t pts_ptr = arg(ctx, 1);
        if (player == nullptr || pts_ptr == 0u || !rt.memory().contains(pts_ptr, 4u)) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        rt.memory().store32(pts_ptr, player->current_pts());
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerGetVideoData(SceUID *psmf, ScePsmfVideoData *videoData)
    // ScePsmfVideoData: +0 frameWidth, +4 displaybuf, +8 displaypts
    hle.add("scePsmfPlayer", 0x46F61F8Bu, "scePsmfPlayerGetVideoData", [](Runtime &rt, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        const std::uint32_t vd_ptr = arg(ctx, 1);
        if (player == nullptr || vd_ptr == 0u || !rt.memory().contains(vd_ptr, 12u)) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        const std::uint32_t frame_w = rt.memory().load32(vd_ptr + 0u);
        const std::uint32_t disp_buf = rt.memory().load32(vd_ptr + 4u);
        const std::uint32_t stride = frame_w != 0u ? frame_w : 512u;
        const std::uint32_t bpp = (player->pixel_mode() == 3u) ? 4u : 2u;
        const std::size_t buf_bytes = static_cast<std::size_t>(stride) * 272u * bpp;

        std::uint8_t *raw_dst = (disp_buf != 0u) ? rt.memory().raw_pointer(disp_buf, buf_bytes) : nullptr;
        std::vector<std::uint8_t> staging;
        std::uint8_t *target = raw_dst;
        if (target == nullptr && disp_buf != 0u && rt.memory().contains(disp_buf, buf_bytes)) {
            staging.resize(buf_bytes, 0u);
            target = staging.data();
        }

        std::uint32_t pts = 0u;
        if (!player->get_video_data(target, stride, pts)) {
            kernel().finish(ctx, movie::psmf_error::kNoMoreData);
            return;
        }
        if (!staging.empty()) rt.memory().copy_in(disp_buf, staging);
        if (disp_buf != 0u) notify_ge_cpu_vram_write(disp_buf);
        rt.memory().store32(vd_ptr + 8u, pts);
        ++psmf_state().summary.video_frames;
        kernel().finish(ctx, 0u);
    });

    // scePsmfPlayerGetAudioData(SceUID *psmf, void *audioData) -> 2048 stereo s16 frames (8192 bytes)
    hle.add("scePsmfPlayer", 0xB9848A74u, "scePsmfPlayerGetAudioData", [](Runtime &rt, AllegrexContext &ctx) {
        auto *player = find_player(arg(ctx, 0));
        const std::uint32_t dst_addr = arg(ctx, 1);
        constexpr std::size_t kBytes = movie::kAtracFrameSamples * 2u * sizeof(std::int16_t);
        if (player == nullptr || dst_addr == 0u || !rt.memory().contains(dst_addr, kBytes)) {
            kernel().finish(ctx, movie::psmf_error::kInvalidParam);
            return;
        }
        std::array<std::int16_t, movie::kAtracFrameSamples * 2u> pcm{};
        if (!player->get_audio_data(pcm.data())) {
            kernel().finish(ctx, movie::psmf_error::kNoMoreData);
            return;
        }
        for (std::size_t i = 0u; i < pcm.size(); ++i) {
            rt.memory().store16(dst_addr + static_cast<std::uint32_t>(i * 2u),
                                std::bit_cast<std::uint16_t>(pcm[i]));
        }
        ++psmf_state().summary.audio_frames;
        kernel().finish(ctx, 0u);
    });
}

} // namespace ff4_runner
