// Host WinMM audio sink implementation for the standalone FF4 runner.
// Low-latency queue with separate channel write vs global seal timelines and
// glitch-free underrun recovery (no waveOutPause silent refill stalls).
//
// Portions adapted from external/framework-1/profiles/vcs/host/audio_output.cpp (MIT License).
#include "platform/audio_output.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <mutex>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace ff4_runner::platform {
namespace {

std::atomic<bool> g_enabled{false};
std::atomic<bool> g_muted{false};
std::atomic<bool> g_fast_forward{false};
std::atomic<std::int32_t> g_volume{100};

#if defined(_WIN32)

constexpr std::uint32_t kSampleRate = StreamingLinearResampler::kOutputRate;
constexpr std::uint32_t kOutputChannels = 2u;
constexpr std::size_t kBlockFrames = 512u;            // ~11.61 ms per WinMM block
constexpr std::size_t kBlockCount = 24u;              // WinMM WAVEHDR pool size
constexpr std::size_t kPrebufferBlocks = 5u;          // ~58.0 ms initial/recovery prebuffer
constexpr std::size_t kMaxQueuedBlocks = 12u;         // ~139.3 ms cap on WinMM queue latency
constexpr std::uint64_t kMixSafetyFrames = 512u;      // ~11.61 ms (> FF4's 448-frame SAS chunk) so VBlank never seals ahead of audio threads
constexpr std::uint64_t kDrcMaxConsumedMargin = 20u;  // Covers max DRC consumed (518 frames) + 1 lookahead frame safely
constexpr std::uint32_t kFadeInFrames = 64u;          // ~1.45 ms click-free fade-in ramp after underrun or skip
constexpr std::size_t kRingFrames = kSampleRate * 2u;
constexpr std::size_t kGuestChannels = 9u;
constexpr std::uint64_t kDiscontinuityFrames = 1024u; // ~23.2 ms tolerance for cooperative scheduling/FMV jitter

struct Block {
    WAVEHDR header{};
    std::vector<std::int16_t> samples;
};

struct ChannelStream {
    StreamingLinearResampler resampler;
    std::uint64_t cursor{};
    std::uint32_t source_rate{kSampleRate};
    bool stereo{true};
    bool active{false};
};

struct AudioState {
    std::mutex mutex;
    HWAVEOUT device{nullptr};
    std::vector<Block> blocks;
    std::size_t next_block{};
    std::vector<std::int32_t> ring;
    std::uint64_t output_frame{};
    std::uint32_t output_frac{0u};
    std::uint32_t fade_in_remaining{0u};
    std::uint64_t guest_anchor_us{};
    bool timeline_anchored{false};
    std::array<ChannelStream, kGuestChannels> channels{};
    bool playback_started{false};
    bool opened{false};
    bool failed{false};
};

AudioState &audio_state() {
    static AudioState state;
    return state;
}

std::size_t outstanding_blocks(const AudioState &state) {
    return static_cast<std::size_t>(std::count_if(state.blocks.begin(), state.blocks.end(), [](const Block &b) {
        return (b.header.dwFlags & WHDR_PREPARED) != 0u && (b.header.dwFlags & WHDR_DONE) == 0u;
    }));
}

bool ensure_device(AudioState &state) {
    if (state.opened) return true;
    if (state.failed) return false;

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = static_cast<WORD>(kOutputChannels);
    format.nSamplesPerSec = kSampleRate;
    format.wBitsPerSample = 16u;
    format.nBlockAlign = static_cast<WORD>(kOutputChannels * sizeof(std::int16_t));
    format.nAvgBytesPerSec = kSampleRate * format.nBlockAlign;

    if (waveOutOpen(&state.device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        state.failed = true;
        state.device = nullptr;
        return false;
    }

    (void)waveOutPause(state.device);
    state.blocks.resize(kBlockCount);
    state.ring.assign(kRingFrames * kOutputChannels, 0);
    state.next_block = 0u;
    state.output_frame = 0u;
    state.output_frac = 0u;
    state.fade_in_remaining = 0u;
    state.playback_started = false;
    state.opened = true;
    return true;
}

std::uint64_t guest_frame_for(const AudioState &state, std::uint64_t guest_time_us) {
    if (!state.timeline_anchored || guest_time_us <= state.guest_anchor_us) return 0u;
    const std::uint64_t delta = guest_time_us - state.guest_anchor_us;
    return (delta * kSampleRate + 500000u) / 1000000u;
}

void clear_ring_frames(AudioState &state, std::uint64_t start_frame, std::uint64_t count) {
    const std::uint64_t clamped = std::min<std::uint64_t>(count, kRingFrames);
    for (std::uint64_t i = 0u; i < clamped; ++i) {
        const std::size_t slot = static_cast<std::size_t>((start_frame + i) % kRingFrames) * kOutputChannels;
        state.ring[slot] = 0;
        state.ring[slot + 1u] = 0;
    }
}

bool queue_one_block(AudioState &state) {
    const std::size_t queued = outstanding_blocks(state);
    if (queued >= kMaxQueuedBlocks) return false;

    if (state.playback_started && queued == 0u) {
        // True hardware underrun: pause WinMM, cleanly re-prebuffer 5 blocks, and fade in click-free.
        (void)waveOutPause(state.device);
        state.playback_started = false;
        state.fade_in_remaining = kFadeInFrames;
    }

    const std::uint32_t step_q16 = drc_step_q16(queued, state.playback_started);

    Block &block = state.blocks[state.next_block];
    if ((block.header.dwFlags & WHDR_PREPARED) != 0u) {
        if ((block.header.dwFlags & WHDR_DONE) == 0u) return false;
        (void)waveOutUnprepareHeader(state.device, &block.header, sizeof(WAVEHDR));
    }

    block.samples.resize(kBlockFrames * kOutputChannels);
    const std::int32_t master_vol =
        g_muted.load(std::memory_order_relaxed) ? 0 : std::clamp(g_volume.load(std::memory_order_relaxed), 0, 100);
    std::uint64_t offset_q16 = state.output_frac;
    std::uint32_t fade_rem = state.fade_in_remaining;
    for (std::size_t frame = 0u; frame < kBlockFrames; ++frame) {
        const std::uint64_t idx = state.output_frame + (offset_q16 >> 16u);
        const std::uint32_t frac = static_cast<std::uint32_t>(offset_q16 & 0xFFFFu);
        const std::size_t s0 = static_cast<std::size_t>(idx % kRingFrames) * kOutputChannels;
        const std::size_t s1 = static_cast<std::size_t>((idx + 1u) % kRingFrames) * kOutputChannels;
        const std::uint32_t fade_step = fade_rem > 0u ? (kFadeInFrames - fade_rem) : 0u;
        const bool do_fade = fade_rem > 0u;
        if (do_fade) --fade_rem;

        for (std::size_t ch = 0u; ch < kOutputChannels; ++ch) {
            std::int64_t raw = 0;
            if (frac == 0u) {
                raw = state.ring[s0 + ch];
            } else {
                const std::int32_t a = state.ring[s0 + ch];
                const std::int32_t b = state.ring[s1 + ch];
                raw = static_cast<std::int64_t>(a) +
                      (((static_cast<std::int64_t>(b) - a) * static_cast<std::int64_t>(frac)) >> 16);
            }
            std::int32_t mixed = soft_limit_s16(raw);
            if (do_fade) {
                mixed = static_cast<std::int32_t>(
                    (static_cast<std::int64_t>(mixed) * static_cast<std::int64_t>(fade_step)) /
                    static_cast<std::int64_t>(kFadeInFrames));
            }
            const std::int32_t scaled = (master_vol == 100) ? mixed : (mixed * master_vol) / 100;
            block.samples[frame * kOutputChannels + ch] = static_cast<std::int16_t>(scaled);
        }
        offset_q16 += step_q16;
    }

    block.header = WAVEHDR{};
    block.header.lpData = reinterpret_cast<LPSTR>(block.samples.data());
    block.header.dwBufferLength = static_cast<DWORD>(block.samples.size() * sizeof(std::int16_t));
    if (waveOutPrepareHeader(state.device, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        return false;
    }
    if (waveOutWrite(state.device, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        (void)waveOutUnprepareHeader(state.device, &block.header, sizeof(WAVEHDR));
        return false;
    }

    const std::uint64_t consumed = offset_q16 >> 16u;
    clear_ring_frames(state, state.output_frame, consumed);
    state.output_frame += consumed;
    state.output_frac = static_cast<std::uint32_t>(offset_q16 & 0xFFFFu);
    state.fade_in_remaining = fade_rem;
    state.next_block = (state.next_block + 1u) % state.blocks.size();

    if (!state.playback_started && outstanding_blocks(state) >= kPrebufferBlocks) {
        if (waveOutRestart(state.device) == MMSYSERR_NOERROR) {
            state.playback_started = true;
        }
    }
    return true;
}

void advance_locked(AudioState &state, std::uint64_t seal_time_us) {
    if (!state.timeline_anchored || !state.opened) return;
    const std::uint64_t guest_frame = guest_frame_for(state, seal_time_us);
    // Always preserve kMixSafetyFrames (> FF4's 448-frame SAS chunk) so VBlank never seals
    // and ships ring blocks before concurrently scheduled audio channels write their slice.
    const std::uint64_t sealed = guest_frame > kMixSafetyFrames ? guest_frame - kMixSafetyFrames : 0u;

    // If virtual time jumped way past output_frame (e.g. unpaced burst or long scene load),
    // drop stale frames cleanly rather than piling up hundreds of milliseconds of latency.
    const std::uint64_t max_backlog_frames = static_cast<std::uint64_t>(kMaxQueuedBlocks) * kBlockFrames;
    if (sealed > state.output_frame + max_backlog_frames) {
        const std::uint64_t skip = sealed - max_backlog_frames - state.output_frame;
        clear_ring_frames(state, state.output_frame, skip);
        state.output_frame += skip;
        state.output_frac = 0u;
        state.fade_in_remaining = kFadeInFrames;
    }

    while (sealed >= state.output_frame + kBlockFrames + kDrcMaxConsumedMargin) {
        if (!queue_one_block(state)) break;
    }
}

#endif

} // namespace

void audio_output_set_enabled(bool enabled) { g_enabled.store(enabled, std::memory_order_relaxed); }

bool audio_output_enabled() noexcept { return g_enabled.load(std::memory_order_relaxed); }

void audio_output_set_volume(std::int32_t percent) noexcept {
    g_volume.store(std::clamp(percent, 0, 100), std::memory_order_relaxed);
}

std::int32_t audio_output_volume() noexcept { return g_volume.load(std::memory_order_relaxed); }

void audio_output_set_muted(bool muted) noexcept { g_muted.store(muted, std::memory_order_relaxed); }

bool audio_output_muted() noexcept { return g_muted.load(std::memory_order_relaxed); }

void audio_output_set_paused(bool paused) {
#if defined(_WIN32)
    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (!state.opened || state.device == nullptr || !state.playback_started) return;
    if (paused) {
        (void)waveOutPause(state.device);
    } else {
        (void)waveOutRestart(state.device);
    }
#else
    (void)paused;
#endif
}

void audio_output_set_fast_forward(bool fast_forward) {
    const bool prev = g_fast_forward.exchange(fast_forward, std::memory_order_acq_rel);
    if (prev == fast_forward) return;
#if defined(_WIN32)
    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (state.opened && state.device != nullptr) {
        if (!state.playback_started) (void)waveOutRestart(state.device);
        (void)waveOutReset(state.device);
        for (Block &block : state.blocks) {
            if ((block.header.dwFlags & WHDR_PREPARED) != 0u) {
                (void)waveOutUnprepareHeader(state.device, &block.header, sizeof(WAVEHDR));
            }
        }
        (void)waveOutPause(state.device);
    }
    std::fill(state.ring.begin(), state.ring.end(), 0);
    state.timeline_anchored = false;
    state.playback_started = false;
    state.output_frame = 0u;
    state.output_frac = 0u;
    state.fade_in_remaining = 0u;
    state.next_block = 0u;
    for (auto &ch : state.channels) ch = ChannelStream{};
#endif
}

bool audio_output_fast_forward() noexcept { return g_fast_forward.load(std::memory_order_acquire); }

void audio_output_submit(std::span<const std::int16_t> pcm, std::uint32_t frames, bool stereo,
                         std::uint32_t left_vol, std::uint32_t right_vol, std::uint32_t source_rate,
                         std::uint32_t channel, std::uint64_t write_time_us,
                         std::uint64_t seal_time_us) {
#if defined(_WIN32)
    if (!audio_output_enabled() || g_fast_forward.load(std::memory_order_acquire) || frames == 0u ||
        channel >= kGuestChannels) {
        return;
    }
    if (source_rate == 0u) source_rate = kSampleRate;
    const std::size_t needed = static_cast<std::size_t>(frames) * (stereo ? 2u : 1u);
    if (pcm.size() < needed) return;

    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (!ensure_device(state)) return;

    if (!state.timeline_anchored) {
        state.guest_anchor_us = std::min(seal_time_us, write_time_us);
        state.timeline_anchored = true;
        state.output_frame = 0u;
    }

    // Seal ONLY up to the real virtual clock (seal_time_us), never a channel's future write_time_us.
    advance_locked(state, seal_time_us);

    ChannelStream &stream = state.channels[channel];
    const std::uint64_t scheduled = guest_frame_for(state, write_time_us);
    const std::uint64_t dist = stream.cursor > scheduled ? stream.cursor - scheduled : scheduled - stream.cursor;
    const bool format_changed = stream.active && (stream.source_rate != source_rate || stream.stereo != stereo);
    if (!stream.active || format_changed || dist > kDiscontinuityFrames) {
        stream = ChannelStream{};
        stream.active = true;
        stream.source_rate = source_rate;
        stream.stereo = stereo;
        stream.resampler.reset(source_rate, stereo);
        stream.cursor = std::max(scheduled, state.output_frame);
    }

    if (stream.cursor < state.output_frame) {
        stream.cursor = state.output_frame;
        stream.resampler.reset(source_rate, stereo);
    }

    const std::int64_t l_gain = static_cast<std::int64_t>(std::min<std::uint32_t>(left_vol, 0xFFFFFu));
    const std::int64_t r_gain = static_cast<std::int64_t>(std::min<std::uint32_t>(right_vol, 0xFFFFFu));
    const std::uint64_t ring_limit = state.output_frame + kRingFrames - kBlockFrames - kDrcMaxConsumedMargin;

    stream.resampler.process(pcm, frames, stereo, source_rate, [&](std::int16_t sl, std::int16_t sr) {
        if (stream.cursor >= ring_limit) {
            ++stream.cursor;
            return;
        }
        const std::size_t slot = static_cast<std::size_t>(stream.cursor % kRingFrames) * kOutputChannels;
        const std::int64_t ml = (static_cast<std::int64_t>(sl) * l_gain) >> 15;
        const std::int64_t mr = (static_cast<std::int64_t>(sr) * r_gain) >> 15;
        state.ring[slot] += static_cast<std::int32_t>(
            std::clamp<std::int64_t>(ml, std::numeric_limits<std::int32_t>::min(),
                                     std::numeric_limits<std::int32_t>::max()));
        state.ring[slot + 1u] += static_cast<std::int32_t>(
            std::clamp<std::int64_t>(mr, std::numeric_limits<std::int32_t>::min(),
                                     std::numeric_limits<std::int32_t>::max()));
        ++stream.cursor;
    });

    advance_locked(state, seal_time_us);
#else
    (void)pcm;
    (void)frames;
    (void)stereo;
    (void)left_vol;
    (void)right_vol;
    (void)source_rate;
    (void)channel;
    (void)write_time_us;
    (void)seal_time_us;
#endif
}

void audio_output_advance(std::uint64_t guest_time_us) {
#if defined(_WIN32)
    if (!audio_output_enabled() || g_fast_forward.load(std::memory_order_acquire)) return;
    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (!state.opened) return;
    advance_locked(state, guest_time_us);
#else
    (void)guest_time_us;
#endif
}

void audio_output_reset_channel(std::uint32_t channel) {
#if defined(_WIN32)
    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (channel < state.channels.size()) state.channels[channel] = ChannelStream{};
#else
    (void)channel;
#endif
}

void audio_output_shutdown() {
#if defined(_WIN32)
    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (!state.opened || state.device == nullptr) return;
    if (!state.playback_started) (void)waveOutRestart(state.device);
    (void)waveOutReset(state.device);
    for (Block &block : state.blocks) {
        if ((block.header.dwFlags & WHDR_PREPARED) != 0u) {
            (void)waveOutUnprepareHeader(state.device, &block.header, sizeof(WAVEHDR));
        }
    }
    (void)waveOutClose(state.device);
    state.device = nullptr;
    state.opened = false;
    state.failed = false;
    state.blocks.clear();
    state.ring.clear();
    state.timeline_anchored = false;
    state.playback_started = false;
    state.output_frame = 0u;
    state.output_frac = 0u;
    state.fade_in_remaining = 0u;
    for (auto &ch : state.channels) ch = ChannelStream{};
#endif
}

} // namespace ff4_runner::platform
