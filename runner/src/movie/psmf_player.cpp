// PSP scePsmfPlayer media engine implementation.
#include "movie/psmf_player.hpp"

#include "at3_decoders.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ff4_runner::movie {
namespace {

[[nodiscard]] std::int16_t clamp_float_s16(float sample) noexcept {
    if (!std::isfinite(sample)) return 0;
    if (sample >= 1.0f) return 32767;
    if (sample <= -1.0f) return -32767;
    return static_cast<std::int16_t>(sample * 32767.0f);
}

} // namespace

PsmfPlayer::PsmfPlayer() = default;
PsmfPlayer::~PsmfPlayer() { destroy(); }

void PsmfPlayer::free_audio_decoder() noexcept {
    if (at3p_ != nullptr) {
        atrac3p_free(at3p_);
        at3p_ = nullptr;
    }
    at3p_block_align_ = 0;
}

void PsmfPlayer::create() {
    destroy();
    status_ = psmf_status::kInit;
}

void PsmfPlayer::destroy() {
    release_psmf();
    status_ = psmf_status::kNone;
}

bool PsmfPlayer::configure(std::uint32_t mode, std::uint32_t attr) noexcept {
    if (mode == 0u) {
        loop_mode_ = attr;
        return true;
    }
    if (mode == 1u) {
        if (attr > 3u) return false;
        pixel_mode_ = attr;
        return true;
    }
    return false;
}

bool PsmfPlayer::set_psmf(ReadFn reader, std::uint64_t total_size) {
    if (!reader || total_size < 0x80u) return false;
    std::array<std::uint8_t, 0x800u> hdr_buf{};
    const std::size_t to_read = static_cast<std::size_t>(std::min<std::uint64_t>(hdr_buf.size(), total_size));
    const std::size_t got = reader(0u, std::span<std::uint8_t>(hdr_buf.data(), to_read));
    PsmfHeader parsed{};
    if (got < 0x60u || !parse_psmf_header(std::span<const std::uint8_t>(hdr_buf.data(), got), parsed)) {
        return false;
    }
    reader_ = std::move(reader);
    file_size_ = total_size;
    header_ = parsed;
    reset_stream_state();
    status_ = psmf_status::kStandby;
    return true;
}

void PsmfPlayer::release_psmf() {
    h264_.close();
    free_audio_decoder();
    demuxer_.reset();
    video_queue_.clear();
    audio_queue_.clear();
    reader_ = nullptr;
    file_size_ = 0u;
    header_ = PsmfHeader{};
    if (status_ != psmf_status::kNone) status_ = psmf_status::kInit;
}

void PsmfPlayer::reset_stream_state() {
    demuxer_.reset();
    h264_.close();
    free_audio_decoder();
    video_queue_.clear();
    audio_queue_.clear();

    stream_pos_ = header_.stream_offset;
    stream_end_ = std::min<std::uint64_t>(file_size_, static_cast<std::uint64_t>(header_.stream_offset) +
                                                          header_.stream_size);
    eof_reached_ = (stream_pos_ >= stream_end_);
    drained_ = false;
    play_base_pts_ = header_.first_pts;
    current_pts_ = header_.first_pts;
    synthetic_video_pts_ = header_.first_pts;
    video_frames_delivered_ = 0u;
    audio_frames_delivered_ = 0u;
}

bool PsmfPlayer::start(std::uint64_t now_us, std::uint32_t init_pts) {
    if (status_ != psmf_status::kStandby && status_ != psmf_status::kPlayingFinished) return false;
    reset_stream_state();
    (void)h264_.open();
    play_start_us_ = now_us;
    play_base_pts_ = header_.first_pts + static_cast<std::int64_t>(init_pts);
    current_pts_ = play_base_pts_;
    synthetic_video_pts_ = play_base_pts_;
    status_ = psmf_status::kPlaying;
    pump_demux_and_decode();
    return true;
}

void PsmfPlayer::stop() {
    if (status_ == psmf_status::kPlaying || status_ == psmf_status::kPlayingFinished) {
        reset_stream_state();
        status_ = psmf_status::kStandby;
    }
}

void PsmfPlayer::decode_audio_unit(const AccessUnit &au) {
    if (au.data.empty()) return;
    const int align = static_cast<int>(au.data.size());
    if (at3p_ == nullptr || at3p_block_align_ != align) {
        free_audio_decoder();
        int req_align = align;
        at3p_ = atrac3p_alloc(2, &req_align);
        at3p_block_align_ = align;
    }

    DecodedAudio out{};
    out.pts = au.pts >= 0 ? au.pts : current_pts_;
    if (at3p_ != nullptr) {
        float *planes[2] = {at3p_left_.data(), at3p_right_.data()};
        int nb_samples = 0;
        const int consumed = atrac3p_decode_frame(at3p_, planes, &nb_samples, au.data.data(), align);
        if (consumed >= 0 && nb_samples > 0) {
            const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(nb_samples), kAtracFrameSamples);
            for (std::size_t i = 0u; i < n; ++i) {
                out.pcm[i * 2u + 0u] = clamp_float_s16(at3p_left_[i]);
                out.pcm[i * 2u + 1u] = clamp_float_s16(at3p_right_[i]);
            }
        }
    }
    audio_queue_.push_back(std::move(out));
}

void PsmfPlayer::pump_demux_and_decode() {
    if (!reader_) return;

    std::array<std::uint8_t, kPackSize> pack{};
    std::vector<DecodedPicture> freshly_decoded;

    // Keep bounded decoded queues ahead of playback without slurping the entire file at once.
    // Never stop demuxing while audio_queue_ is starving just because video_queue_ is full
    // (dense H.264 I-frame bursts can pack several video frames ahead of the next ATRAC3+ pack).
    int max_packs = 256;
    while (!eof_reached_ && max_packs-- > 0 &&
           ((video_queue_.size() < 4u && audio_queue_.size() < 12u) ||
            (audio_queue_.size() < 6u && video_queue_.size() < 48u))) {
        const std::size_t to_read =
            static_cast<std::size_t>(std::min<std::uint64_t>(kPackSize, stream_end_ - stream_pos_));
        if (to_read < 14u) {
            eof_reached_ = true;
            demuxer_.end_of_stream();
            break;
        }
        const std::size_t got = reader_(stream_pos_, std::span<std::uint8_t>(pack.data(), to_read));
        if (got < 14u) {
            eof_reached_ = true;
            demuxer_.end_of_stream();
            break;
        }
        stream_pos_ += got;
        if (stream_pos_ >= stream_end_) {
            eof_reached_ = true;
        }
        (void)demuxer_.push_pack(std::span<const std::uint8_t>(pack.data(), got));
        if (eof_reached_) demuxer_.end_of_stream();

        while (auto vau = demuxer_.pop_video()) {
            const std::int64_t pts = vau->pts >= 0 ? vau->pts : synthetic_video_pts_;
            synthetic_video_pts_ = pts + kVideoFrameTicks;
            if (h264_.available()) {
                freshly_decoded.clear();
                h264_.decode_access_unit(vau->data, pts, freshly_decoded);
                for (auto &pic : freshly_decoded) {
                    if (pic.pts <= 0) pic.pts = pts;
                    video_queue_.push_back(std::move(pic));
                }
            } else {
                // Headless/non-MF fallback: preserve accurate PTS cadence with black NV12 frame.
                DecodedPicture black{};
                black.pts = pts;
                black.width = 480u;
                black.height = 272u;
                black.stride = 480u;
                black.nv12.assign(480u * 272u * 3u / 2u, 128u);
                std::fill_n(black.nv12.begin(), 480u * 272u, std::uint8_t{16u});
                video_queue_.push_back(std::move(black));
            }
        }
        while (auto aau = demuxer_.pop_audio()) {
            decode_audio_unit(*aau);
        }
    }

    if (eof_reached_ && !drained_) {
        drained_ = true;
        if (h264_.available()) {
            freshly_decoded.clear();
            h264_.drain(freshly_decoded);
            for (auto &pic : freshly_decoded) video_queue_.push_back(std::move(pic));
        }
    }
}

void PsmfPlayer::update(std::uint64_t now_us) {
    if (status_ != psmf_status::kPlaying) return;

    const std::uint64_t elapsed_us = now_us >= play_start_us_ ? now_us - play_start_us_ : 0u;
    current_pts_ = play_base_pts_ + static_cast<std::int64_t>((elapsed_us * 90000ull) / 1000000ull);

    pump_demux_and_decode();

    const bool past_last_pts = (header_.last_pts > header_.first_pts) &&
                               (current_pts_ > header_.last_pts + kVideoFrameTicks * 2);
    const bool finished = (eof_reached_ && drained_ && video_queue_.empty()) || past_last_pts;
    if (finished) {
        if (looping()) {
            start(now_us, 0u);
        } else {
            status_ = psmf_status::kPlayingFinished;
        }
    }
}

bool PsmfPlayer::get_video_data(std::uint8_t *dst, std::uint32_t dst_stride_px, std::uint32_t &out_pts) {
    if (status_ != psmf_status::kPlaying) return false;
    pump_demux_and_decode();
    if (video_queue_.empty()) return false;

    const auto &front = video_queue_.front();
    // Deliver when current_pts reaches the frame's PTS (or immediately for the very first frame).
    if (video_frames_delivered_ > 0u && front.pts > current_pts_) return false;

    const std::uint32_t stride = dst_stride_px != 0u ? dst_stride_px : 512u;
    if (dst != nullptr) {
        (void)convert_nv12_to_psp(front, dst, stride, 272u, pixel_mode_);
    }
    out_pts = static_cast<std::uint32_t>(front.pts);
    video_queue_.pop_front();
    ++video_frames_delivered_;
    return true;
}

bool PsmfPlayer::get_audio_data(std::int16_t *dst_pcm) {
    if (status_ != psmf_status::kPlaying) return false;
    pump_demux_and_decode();
    static const bool audio_diag = []() noexcept {
        const char *e = std::getenv("LUNARIAN_AUDIO_DIAG");
        return e != nullptr && e[0] != '\0' && e[0] != '0';
    }();
    if (audio_queue_.empty()) {
        if (audio_diag) {
            std::fprintf(stderr, "[psmf-diag] get_audio_data EMPTY vq=%zu aq=0 eof=%d pts=%lld\n",
                         video_queue_.size(), eof_reached_ ? 1 : 0, static_cast<long long>(current_pts_));
        }
        return false;
    }

    const auto &front = audio_queue_.front();
    // Allow 200ms (18,000 ticks) audio prefetch so guest audio DMA stays fed.
    if (audio_frames_delivered_ > 0u && front.pts > current_pts_ + 18000) {
        if (audio_diag) {
            static int throttle = 0;
            if (++throttle <= 10) {
                std::fprintf(stderr, "[psmf-diag] get_audio_data AHEAD front_pts=%lld cur_pts=%lld (diff=%lld) aq=%zu\n",
                             static_cast<long long>(front.pts), static_cast<long long>(current_pts_),
                             static_cast<long long>(front.pts - current_pts_), audio_queue_.size());
            }
        }
        return false;
    }

    if (dst_pcm != nullptr) {
        std::memcpy(dst_pcm, front.pcm.data(), front.pcm.size() * sizeof(std::int16_t));
    }
    audio_queue_.pop_front();
    ++audio_frames_delivered_;
    return true;
}

} // namespace ff4_runner::movie
