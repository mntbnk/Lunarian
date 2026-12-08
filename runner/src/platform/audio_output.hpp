// Host WinMM audio sink and continuous linear resampler for the standalone FF4 runner.
//
// Portions adapted from external/framework-1/profiles/vcs/host/audio_output.{hpp,cpp}
// and audio_resampler.hpp (MIT License).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ff4_runner::platform {

class StreamingLinearResampler {
public:
    static constexpr std::uint32_t kOutputRate = 44100u;

    void reset(std::uint32_t source_rate = kOutputRate, bool stereo = true) noexcept {
        source_rate_ = source_rate == 0u ? kOutputRate : source_rate;
        stereo_ = stereo;
        have_previous_ = false;
        previous_left_ = 0;
        previous_right_ = 0;
        source_index_ = 0u;
        next_output_position_ = 0u;
    }

    template <typename Emit>
    std::uint64_t process(std::span<const std::int16_t> pcm, std::uint32_t frames, bool stereo,
                          std::uint32_t source_rate, Emit &&emit) {
        if (frames == 0u) return 0u;
        if (source_rate == 0u) source_rate = kOutputRate;
        const std::size_t channels = stereo ? 2u : 1u;
        if (pcm.size() < static_cast<std::size_t>(frames) * channels) return 0u;

        if (source_rate_ != source_rate || stereo_ != stereo) {
            reset(source_rate, stereo);
        }

        std::uint64_t emitted = 0u;
        for (std::uint32_t frame = 0u; frame < frames; ++frame) {
            const std::size_t offset = static_cast<std::size_t>(frame) * channels;
            const std::int32_t current_left = pcm[offset];
            const std::int32_t current_right = stereo ? pcm[offset + 1u] : current_left;

            if (!have_previous_) {
                previous_left_ = current_left;
                previous_right_ = current_right;
                have_previous_ = true;
                source_index_ = 0u;
                next_output_position_ = 0u;
                emit(static_cast<std::int16_t>(previous_left_), static_cast<std::int16_t>(previous_right_));
                ++emitted;
                next_output_position_ += source_rate_;
                continue;
            }

            const std::uint64_t prev_pos = source_index_ * kOutputRate;
            const std::uint64_t curr_pos = (source_index_ + 1u) * kOutputRate;
            while (next_output_position_ <= curr_pos) {
                const std::uint64_t num = next_output_position_ - prev_pos;
                const std::int64_t left =
                    previous_left_ +
                    ((static_cast<std::int64_t>(current_left) - previous_left_) * static_cast<std::int64_t>(num)) /
                        static_cast<std::int64_t>(kOutputRate);
                const std::int64_t right =
                    previous_right_ +
                    ((static_cast<std::int64_t>(current_right) - previous_right_) * static_cast<std::int64_t>(num)) /
                        static_cast<std::int64_t>(kOutputRate);
                emit(static_cast<std::int16_t>(std::clamp<std::int64_t>(left, -32768, 32767)),
                     static_cast<std::int16_t>(std::clamp<std::int64_t>(right, -32768, 32767)));
                ++emitted;
                next_output_position_ += source_rate_;
            }

            previous_left_ = current_left;
            previous_right_ = current_right;
            ++source_index_;
        }
        return emitted;
    }

private:
    std::uint32_t source_rate_{kOutputRate};
    bool stereo_{true};
    bool have_previous_{false};
    std::int32_t previous_left_{};
    std::int32_t previous_right_{};
    std::uint64_t source_index_{};
    std::uint64_t next_output_position_{};
};

// Transparent C1 soft-limiter for the final host DAC mix and SAS Mix output:
// bit-exact passthrough within [-28672, +28672] (87.5% full scale), smoothly
// saturating peaks above that into [-32767, +32767] so concurrent BGM + loud
// SAS SFX never hard-clip crackle.
[[nodiscard]] inline std::int16_t soft_limit_s16(std::int64_t value) noexcept {
    constexpr std::int64_t kKnee = 28672;
    constexpr std::int64_t kHead = 4095;
    if (value >= -kKnee && value <= kKnee) return static_cast<std::int16_t>(value);
    if (value > kKnee) {
        const std::int64_t over = value - kKnee;
        return static_cast<std::int16_t>(kKnee + (over * kHead) / (over + kHead));
    }
    const std::int64_t over = -kKnee - value;
    return static_cast<std::int16_t>(-kKnee - (over * kHead) / (over + kHead));
}

// Q16 source-step rate for adaptive WinMM Dynamic Rate Control (DRC).
// Wide [3..8] unity deadband absorbs normal 16.68ms VBlank + WinMM callback jitter
// at bit-exact 1.0x (no unnecessary linear resampling), while gently steering true drift.
[[nodiscard]] inline constexpr std::uint32_t drc_step_q16(std::size_t outstanding_blocks,
                                                          bool playback_started) noexcept {
    if (!playback_started) return 65536u;
    if (outstanding_blocks <= 1u) return 64880u;
    if (outstanding_blocks == 2u) return 65208u;
    if (outstanding_blocks <= 8u) return 65536u;
    if (outstanding_blocks == 9u) return 65864u;
    return 66191u;
}

// Enable or disable real host WinMM audio playback (enabled when --window is active;
// silent/no-op when headless).
void audio_output_set_enabled(bool enabled);
[[nodiscard]] bool audio_output_enabled() noexcept;

// Live host master volume (0..100), mute, pause, and fast-forward controls (zero guest impact).
void audio_output_set_volume(std::int32_t percent) noexcept;
[[nodiscard]] std::int32_t audio_output_volume() noexcept;
void audio_output_set_muted(bool muted) noexcept;
[[nodiscard]] bool audio_output_muted() noexcept;
void audio_output_set_paused(bool paused);
void audio_output_set_fast_forward(bool fast_forward);
[[nodiscard]] bool audio_output_fast_forward() noexcept;

// Mix one guest PCM buffer on the virtual timeline (channels 0..7 = sceAudio, 8 = Output2/SRC).
// `write_time_us` places this channel's audio on the virtual timeline while `seal_time_us`
// (actual kernel().now_us()) controls global mixing/sealing so one channel queued ahead never
// seals the ring past other active channels.
void audio_output_submit(std::span<const std::int16_t> pcm, std::uint32_t frames, bool stereo,
                         std::uint32_t left_vol, std::uint32_t right_vol, std::uint32_t source_rate,
                         std::uint32_t channel, std::uint64_t write_time_us,
                         std::uint64_t seal_time_us);

// Seal and submit completed virtual-time blocks to the native audio device (called on vblank).
void audio_output_advance(std::uint64_t guest_time_us);

// Reset stream continuity when a guest channel is reserved or released.
void audio_output_reset_channel(std::uint32_t channel);

// Cleanly close the host audio device if opened.
void audio_output_shutdown();

} // namespace ff4_runner::platform
