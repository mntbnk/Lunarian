// Host WinMM audio sink implementation for the standalone FF4 runner.
// Low-latency queue with separate channel write vs global seal timelines and
// glitch-free underrun recovery (no waveOutPause silent refill stalls).
//
// Portions adapted from external/framework-1/profiles/vcs/host/audio_output.cpp (MIT License).
#include "platform/audio_output.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <mutex>
#include <string>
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
constexpr std::size_t kMaxQueuedBlocks = 14u;         // ~162.5 ms cap on WinMM queue latency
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

struct AudioDiagState {
    bool enabled{false};
    std::string wav_path;
    std::vector<std::int16_t> wav_pcm;

    std::uint64_t blocks_written{0u};
    std::uint64_t underruns{0u};
    std::uint64_t drc_slow_blocks{0u};
    std::uint64_t drc_fast_blocks{0u};
    std::uint64_t ring_skips{0u};
    std::uint64_t late_cursor_clamps{0u};
    std::uint64_t discontinuity_resets{0u};
    std::uint64_t ring_limit_drops{0u};
    std::uint64_t limiter_hits{0u};
    std::int64_t peak_raw{0};
    std::size_t min_queued{999u};
    std::size_t max_queued{0u};

    std::array<std::uint64_t, kGuestChannels> ch_submits{};
    std::array<std::uint64_t, kGuestChannels> ch_frames{};
    std::array<std::uint64_t, kGuestChannels> ch_disconts{};
    std::array<std::uint64_t, kGuestChannels> ch_late_clamps{};

    // Waveform discontinuity & zero-gap dropout tracker
    std::uint64_t total_out_frames{0u};
    std::int16_t prev_l{0};
    std::int16_t prev_r{0};
    bool have_prev{false};
    std::uint64_t hard_jumps_12k{0u};
    std::uint64_t hard_jumps_18k{0u};
    std::uint32_t logged_jumps{0u};

    std::uint32_t zero_run{0u};
    std::int32_t pre_zero_peak{0};
    std::uint64_t zero_dropouts{0u};
    std::uint32_t logged_dropouts{0u};
    std::uint32_t logged_events{0u};

    void init_from_env() {
        *this = AudioDiagState{};
        const char *diag_env = std::getenv("LUNARIAN_AUDIO_DIAG");
        const char *wav_env = std::getenv("LUNARIAN_DUMP_WAV");
        enabled = (diag_env != nullptr && diag_env[0] != '\0' && diag_env[0] != '0') ||
                  (wav_env != nullptr && wav_env[0] != '\0');
        if (wav_env != nullptr && wav_env[0] != '\0') {
            wav_path = wav_env;
        }
    }

    void observe_output_frame(std::int16_t l, std::int16_t r) {
        if (!enabled) return;
        if (!wav_path.empty()) {
            wav_pcm.push_back(l);
            wav_pcm.push_back(r);
        }
        const std::int32_t al = std::abs(static_cast<std::int32_t>(l));
        const std::int32_t ar = std::abs(static_cast<std::int32_t>(r));
        const std::int32_t amp = std::max(al, ar);

        if (have_prev) {
            const std::int32_t dl = std::abs(static_cast<std::int32_t>(l) - static_cast<std::int32_t>(prev_l));
            const std::int32_t dr = std::abs(static_cast<std::int32_t>(r) - static_cast<std::int32_t>(prev_r));
            const std::int32_t d = std::max(dl, dr);
            if (d > 12000) {
                ++hard_jumps_12k;
                if (d > 18000) ++hard_jumps_18k;
                if (logged_jumps < 25u) {
                    ++logged_jumps;
                    std::fprintf(stderr,
                                 "[audio-diag] JUMP t=%.3fs frame=%llu L:%d->%d R:%d->%d (max_d=%d)\n",
                                 static_cast<double>(total_out_frames) / kSampleRate,
                                 static_cast<unsigned long long>(total_out_frames),
                                 static_cast<int>(prev_l), static_cast<int>(l),
                                 static_cast<int>(prev_r), static_cast<int>(r), d);
                }
            }
        }
        if (l == 0 && r == 0) {
            ++zero_run;
        } else {
            if (zero_run >= 16u && pre_zero_peak >= 1500 && amp >= 1500) {
                ++zero_dropouts;
                if (logged_dropouts < 25u) {
                    ++logged_dropouts;
                    std::fprintf(stderr,
                                 "[audio-diag] DROPOUT t=%.3fs..%.3fs (%u frames = %.2f ms, pre_peak=%d post=%d)\n",
                                 static_cast<double>(total_out_frames - zero_run) / kSampleRate,
                                 static_cast<double>(total_out_frames) / kSampleRate,
                                 static_cast<unsigned>(zero_run),
                                 static_cast<double>(zero_run) * 1000.0 / kSampleRate,
                                 pre_zero_peak, amp);
                }
            }
            zero_run = 0u;
            pre_zero_peak = std::max(amp, (pre_zero_peak * 15) / 16);
        }
        prev_l = l;
        prev_r = r;
        have_prev = true;
        ++total_out_frames;
    }

    void flush_report_and_wav() {
        if (!enabled) return;
        std::fprintf(stderr,
                     "\n[audio-diag] SUMMARY: blocks=%llu out_frames=%llu (%.2fs) underruns=%llu "
                     "queued=[%zu..%zu] drc_slow=%llu drc_fast=%llu ring_skips=%llu "
                     "discont_resets=%llu late_clamps=%llu ring_drops=%llu "
                     "limiter_hits=%llu peak_raw=%lld jumps>12k=%llu jumps>18k=%llu zero_dropouts=%llu\n",
                     static_cast<unsigned long long>(blocks_written),
                     static_cast<unsigned long long>(total_out_frames),
                     static_cast<double>(total_out_frames) / kSampleRate,
                     static_cast<unsigned long long>(underruns),
                     min_queued == 999u ? 0u : min_queued, max_queued,
                     static_cast<unsigned long long>(drc_slow_blocks),
                     static_cast<unsigned long long>(drc_fast_blocks),
                     static_cast<unsigned long long>(ring_skips),
                     static_cast<unsigned long long>(discontinuity_resets),
                     static_cast<unsigned long long>(late_cursor_clamps),
                     static_cast<unsigned long long>(ring_limit_drops),
                     static_cast<unsigned long long>(limiter_hits),
                     static_cast<long long>(peak_raw),
                     static_cast<unsigned long long>(hard_jumps_12k),
                     static_cast<unsigned long long>(hard_jumps_18k),
                     static_cast<unsigned long long>(zero_dropouts));
        for (std::size_t ch = 0u; ch < kGuestChannels; ++ch) {
            if (ch_submits[ch] > 0u) {
                std::fprintf(stderr,
                             "[audio-diag]   ch%zu: submits=%llu frames=%llu disconts=%llu late_clamps=%llu\n",
                             ch, static_cast<unsigned long long>(ch_submits[ch]),
                             static_cast<unsigned long long>(ch_frames[ch]),
                             static_cast<unsigned long long>(ch_disconts[ch]),
                             static_cast<unsigned long long>(ch_late_clamps[ch]));
            }
        }
        std::fflush(stderr);

        if (!wav_path.empty() && !wav_pcm.empty()) {
            std::ofstream out(wav_path, std::ios::binary | std::ios::trunc);
            if (out) {
                const std::uint32_t data_bytes = static_cast<std::uint32_t>(wav_pcm.size() * sizeof(std::int16_t));
                const std::uint32_t riff_size = 36u + data_bytes;
                const std::uint16_t fmt_tag = 1u;
                const std::uint16_t chans = 2u;
                const std::uint32_t rate = kSampleRate;
                const std::uint32_t byte_rate = rate * 4u;
                const std::uint16_t block_align = 4u;
                const std::uint16_t bits = 16u;
                const std::uint32_t fmt_size = 16u;
                out.write("RIFF", 4);
                out.write(reinterpret_cast<const char *>(&riff_size), 4);
                out.write("WAVEfmt ", 8);
                out.write(reinterpret_cast<const char *>(&fmt_size), 4);
                out.write(reinterpret_cast<const char *>(&fmt_tag), 2);
                out.write(reinterpret_cast<const char *>(&chans), 2);
                out.write(reinterpret_cast<const char *>(&rate), 4);
                out.write(reinterpret_cast<const char *>(&byte_rate), 4);
                out.write(reinterpret_cast<const char *>(&block_align), 2);
                out.write(reinterpret_cast<const char *>(&bits), 2);
                out.write("data", 4);
                out.write(reinterpret_cast<const char *>(&data_bytes), 4);
                out.write(reinterpret_cast<const char *>(wav_pcm.data()),
                          static_cast<std::streamsize>(data_bytes));
                std::fprintf(stderr, "[audio-diag] wrote WAV: %s (%.2fs)\n", wav_path.c_str(),
                             static_cast<double>(total_out_frames) / kSampleRate);
            }
        }
    }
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
    bool headless_capture{false};
    bool failed{false};
    AudioDiagState diag{};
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

    state.diag.init_from_env();
    const bool want_hw = audio_output_enabled();
    if (!want_hw) {
        if (!state.diag.enabled) return false;
        state.ring.assign(kRingFrames * kOutputChannels, 0);
        state.output_frame = 0u;
        state.output_frac = 0u;
        state.fade_in_remaining = 0u;
        state.playback_started = true;
        state.headless_capture = true;
        state.opened = true;
        return true;
    }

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
    state.headless_capture = false;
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
    if (state.headless_capture) {
        const std::int32_t master_vol =
            g_muted.load(std::memory_order_relaxed) ? 0 : std::clamp(g_volume.load(std::memory_order_relaxed), 0, 100);
        std::uint32_t fade_rem = state.fade_in_remaining;
        for (std::size_t frame = 0u; frame < kBlockFrames; ++frame) {
            const std::uint64_t idx = state.output_frame + frame;
            const std::size_t s0 = static_cast<std::size_t>(idx % kRingFrames) * kOutputChannels;
            const std::uint32_t fade_step = fade_rem > 0u ? (kFadeInFrames - fade_rem) : 0u;
            const bool do_fade = fade_rem > 0u;
            if (do_fade) --fade_rem;
            std::int16_t lr[2]{0, 0};
            for (std::size_t ch = 0u; ch < kOutputChannels; ++ch) {
                const std::int64_t raw = state.ring[s0 + ch];
                if (std::abs(raw) > state.diag.peak_raw) state.diag.peak_raw = std::abs(raw);
                if (std::abs(raw) > 28672) ++state.diag.limiter_hits;
                std::int32_t mixed = soft_limit_s16(raw);
                if (do_fade) {
                    mixed = static_cast<std::int32_t>(
                        (static_cast<std::int64_t>(mixed) * static_cast<std::int64_t>(fade_step)) /
                        static_cast<std::int64_t>(kFadeInFrames));
                }
                lr[ch] = static_cast<std::int16_t>((master_vol == 100) ? mixed : (mixed * master_vol) / 100);
            }
            state.diag.observe_output_frame(lr[0], lr[1]);
        }
        clear_ring_frames(state, state.output_frame, kBlockFrames);
        state.output_frame += kBlockFrames;
        state.fade_in_remaining = fade_rem;
        ++state.diag.blocks_written;
        return true;
    }

    const std::size_t queued = outstanding_blocks(state);
    if (queued >= kMaxQueuedBlocks) return false;

    if (state.diag.enabled && state.playback_started) {
        state.diag.min_queued = std::min(state.diag.min_queued, queued);
        state.diag.max_queued = std::max(state.diag.max_queued, queued);
    }

    if (state.playback_started && queued == 0u) {
        ++state.diag.underruns;
        if (state.diag.enabled && state.diag.logged_events < 25u) {
            ++state.diag.logged_events;
            std::fprintf(stderr, "[audio-diag] UNDERRUN at out_t=%.3fs (blocks=%llu)\n",
                         static_cast<double>(state.diag.total_out_frames) / kSampleRate,
                         static_cast<unsigned long long>(state.diag.blocks_written));
        }
        // True hardware underrun: pause WinMM, cleanly re-prebuffer 5 blocks, and fade in click-free.
        (void)waveOutPause(state.device);
        state.playback_started = false;
        state.fade_in_remaining = kFadeInFrames;
    }

    std::uint32_t step_q16 = drc_step_q16(queued, state.playback_started);
    bool snap_frac_zero = false;
    if (step_q16 == 65536u && state.output_frac != 0u) {
        // Smoothly relax any residual fractional DRC phase back to exact 0 over this 11.6ms block
        // so normal playback never stays stuck in permanent 2-tap linear interpolation.
        if (state.output_frac < 0x8000u) {
            const std::uint32_t delta = std::max<std::uint32_t>(1u, state.output_frac / kBlockFrames);
            step_q16 = 65536u - delta;
        } else {
            const std::uint32_t rem = 65536u - state.output_frac;
            const std::uint32_t delta = std::max<std::uint32_t>(1u, rem / kBlockFrames);
            step_q16 = 65536u + delta;
        }
        snap_frac_zero = true;
    }
    if (state.diag.enabled && !snap_frac_zero) {
        if (step_q16 < 65536u) ++state.diag.drc_slow_blocks;
        else if (step_q16 > 65536u) ++state.diag.drc_fast_blocks;
    }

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
            if (state.diag.enabled) {
                if (std::abs(raw) > state.diag.peak_raw) state.diag.peak_raw = std::abs(raw);
                if (std::abs(raw) > 28672) ++state.diag.limiter_hits;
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
        if (state.diag.enabled) {
            state.diag.observe_output_frame(block.samples[frame * kOutputChannels + 0u],
                                            block.samples[frame * kOutputChannels + 1u]);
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

    std::uint64_t consumed = offset_q16 >> 16u;
    std::uint32_t next_frac = static_cast<std::uint32_t>(offset_q16 & 0xFFFFu);
    if (snap_frac_zero) {
        if (next_frac >= 0x8000u) ++consumed;
        next_frac = 0u;
    }
    clear_ring_frames(state, state.output_frame, consumed);
    state.output_frame += consumed;
    state.output_frac = next_frac;
    state.fade_in_remaining = fade_rem;
    state.next_block = (state.next_block + 1u) % state.blocks.size();
    ++state.diag.blocks_written;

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
    if (!state.headless_capture && sealed > state.output_frame + max_backlog_frames) {
        const std::uint64_t skip = sealed - max_backlog_frames - state.output_frame;
        ++state.diag.ring_skips;
        if (state.diag.enabled && state.diag.logged_events < 25u) {
            ++state.diag.logged_events;
            std::fprintf(stderr, "[audio-diag] RING_SKIP %llu frames (%.1f ms) at t=%.3fs\n",
                         static_cast<unsigned long long>(skip),
                         static_cast<double>(skip) * 1000.0 / kSampleRate,
                         static_cast<double>(state.diag.total_out_frames) / kSampleRate);
        }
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
    static const bool diag_env_active = []() noexcept {
        const char *d = std::getenv("LUNARIAN_AUDIO_DIAG");
        const char *w = std::getenv("LUNARIAN_DUMP_WAV");
        return (d != nullptr && d[0] != '\0' && d[0] != '0') || (w != nullptr && w[0] != '\0');
    }();
    if ((!audio_output_enabled() && !diag_env_active) || g_fast_forward.load(std::memory_order_acquire) ||
        frames == 0u || channel >= kGuestChannels) {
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

    ++state.diag.ch_submits[channel];
    state.diag.ch_frames[channel] += frames;

    ChannelStream &stream = state.channels[channel];
    const std::uint64_t scheduled = guest_frame_for(state, write_time_us);
    const std::uint64_t dist = stream.cursor > scheduled ? stream.cursor - scheduled : scheduled - stream.cursor;
    const bool format_changed = stream.active && (stream.source_rate != source_rate || stream.stereo != stereo);
    if (!stream.active || format_changed || dist > kDiscontinuityFrames) {
        if (stream.active && dist > kDiscontinuityFrames) {
            ++state.diag.discontinuity_resets;
            ++state.diag.ch_disconts[channel];
            if (state.diag.enabled && state.diag.logged_events < 25u) {
                ++state.diag.logged_events;
                std::fprintf(stderr,
                             "[audio-diag] DISCONT ch%u cursor=%llu sched=%llu dist=%llu (%.1f ms) out=%llu\n",
                             channel, static_cast<unsigned long long>(stream.cursor),
                             static_cast<unsigned long long>(scheduled),
                             static_cast<unsigned long long>(dist),
                             static_cast<double>(dist) * 1000.0 / kSampleRate,
                             static_cast<unsigned long long>(state.output_frame));
            }
        }
        stream = ChannelStream{};
        stream.active = true;
        stream.source_rate = source_rate;
        stream.stereo = stereo;
        stream.resampler.reset(source_rate, stereo);
        stream.cursor = std::max(scheduled, state.output_frame);
    }

    if (stream.cursor < state.output_frame) {
        ++state.diag.late_cursor_clamps;
        ++state.diag.ch_late_clamps[channel];
        if (state.diag.enabled && state.diag.logged_events < 25u) {
            ++state.diag.logged_events;
            std::fprintf(stderr, "[audio-diag] LATE_CLAMP ch%u cursor=%llu -> out=%llu (behind %llu frames)\n",
                         channel, static_cast<unsigned long long>(stream.cursor),
                         static_cast<unsigned long long>(state.output_frame),
                         static_cast<unsigned long long>(state.output_frame - stream.cursor));
        }
        stream.cursor = state.output_frame;
        stream.resampler.reset(source_rate, stereo);
    }

    const std::int64_t l_gain = static_cast<std::int64_t>(std::min<std::uint32_t>(left_vol, 0xFFFFFu));
    const std::int64_t r_gain = static_cast<std::int64_t>(std::min<std::uint32_t>(right_vol, 0xFFFFFu));
    const std::uint64_t ring_limit = state.output_frame + kRingFrames - kBlockFrames - kDrcMaxConsumedMargin;

    stream.resampler.process(pcm, frames, stereo, source_rate, [&](std::int16_t sl, std::int16_t sr) {
        if (stream.cursor >= ring_limit) {
            ++state.diag.ring_limit_drops;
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
    if (g_fast_forward.load(std::memory_order_acquire)) return;
    AudioState &state = audio_state();
    std::lock_guard<std::mutex> guard(state.mutex);
    if (!state.opened) return;
    if (!audio_output_enabled() && !state.headless_capture) return;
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
    if (!state.opened) return;
    state.diag.flush_report_and_wav();
    if (state.device != nullptr) {
        if (!state.playback_started) (void)waveOutRestart(state.device);
        (void)waveOutReset(state.device);
        for (Block &block : state.blocks) {
            if ((block.header.dwFlags & WHDR_PREPARED) != 0u) {
                (void)waveOutUnprepareHeader(state.device, &block.header, sizeof(WAVEHDR));
            }
        }
        (void)waveOutClose(state.device);
        state.device = nullptr;
    }
    state.opened = false;
    state.headless_capture = false;
    state.failed = false;
    state.blocks.clear();
    state.ring.clear();
    state.timeline_anchored = false;
    state.playback_started = false;
    state.output_frame = 0u;
    state.output_frac = 0u;
    state.fade_in_remaining = 0u;
    state.diag = AudioDiagState{};
    for (auto &ch : state.channels) ch = ChannelStream{};
#endif
}

} // namespace ff4_runner::platform
