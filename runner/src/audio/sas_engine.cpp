// Software PSP SAS 32-voice mixer implementation.
#include "audio/sas_engine.hpp"
#include "platform/audio_output.hpp"

#include <algorithm>
#include <bit>
#include <vector>

namespace ff4_runner::audio {
namespace {

constexpr std::int32_t kVagPredA[5] = {0, 60, 115, 98, 122};
constexpr std::int32_t kVagPredB[5] = {0, 0, -52, -55, -60};
constexpr std::uint32_t kDeclickFrames = 32u; // ~0.72 ms click-free tail on abrupt voice cut/restart

void arm_voice_declick(SasEngine::Voice &v) noexcept {
    if (v.playing && (v.last_dry_l != 0 || v.last_dry_r != 0)) {
        v.declick_l = v.last_dry_l;
        v.declick_r = v.last_dry_r;
        v.declick_rem = kDeclickFrames;
        v.last_dry_l = 0;
        v.last_dry_r = 0;
    }
}

[[nodiscard]] std::int16_t clamp16(std::int64_t value) noexcept {
    return static_cast<std::int16_t>(std::clamp<std::int64_t>(value, -32768, 32767));
}

} // namespace

SasEngine::SasEngine() {
    const auto def = default_envelope_params();
    for (auto &v : voices_) {
        v.envelope.configure(def);
    }
}

ff4::SasEnvelope::Parameters SasEngine::default_envelope_params() noexcept {
    using Curve = ff4::SasEnvelope::Curve;
    // Instant full-scale sustain default matching hardware until explicit ADSR is programmed.
    return {
        {Curve::increase, ff4::SasEnvelope::maximum},
        {Curve::decrease, 0u},
        {Curve::increase, 0u},
        {Curve::decrease, ff4::SasEnvelope::maximum},
        ff4::SasEnvelope::maximum,
    };
}

std::uint32_t SasEngine::init(std::uint32_t grain, std::uint32_t max_voices, std::uint32_t output_mode,
                              std::uint32_t sample_rate) {
    if (grain < 64u || grain > 2048u || (grain & 31u) != 0u) return sas_error::kInvalidGrain;
    if (max_voices == 0u || max_voices > kSasMaxVoices) return sas_error::kInvalidMaxVoices;
    if (output_mode > 1u) return sas_error::kInvalidOutputMode;
    if (sample_rate != 44100u) return sas_error::kInvalidSampleRate;

    grain_ = grain;
    max_voices_ = max_voices;
    output_mode_ = output_mode;
    reverb_ = ReverbState{};
    const auto def = default_envelope_params();
    for (auto &v : voices_) {
        v = Voice{};
        v.envelope.configure(def);
    }
    return 0u;
}

std::uint32_t SasEngine::set_grain(std::uint32_t grain) noexcept {
    if (grain < 64u || grain > 2048u || (grain & 31u) != 0u) return sas_error::kInvalidGrain;
    grain_ = grain;
    return 0u;
}

std::uint32_t SasEngine::set_output_mode(std::uint32_t mode) noexcept {
    if (mode > 1u) return sas_error::kInvalidOutputMode;
    output_mode_ = mode;
    return 0u;
}

std::uint32_t SasEngine::set_voice_vag(std::uint32_t voice, std::uint32_t addr, std::uint32_t bytes, bool loop) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    if (addr != 0u && (bytes == 0u || (bytes & 15u) != 0u)) return sas_error::kInvalidParam;
    Voice &v = voices_[voice];
    if (addr == 0u || bytes < 16u) {
        arm_voice_declick(v);
        v.kind = SourceKind::None;
        v.address = 0u;
        v.size = 0u;
        finish_voice(v);
        return 0u;
    }
    if (v.kind == SourceKind::Vag && v.address == addr && v.size == bytes && v.vag_loop == loop) {
        return 0u;
    }
    arm_voice_declick(v);
    v.kind = SourceKind::Vag;
    v.address = addr;
    v.size = bytes;
    v.vag_loop = loop;
    v.block_offset = 0u;
    v.loop_offset = 0u;
    v.vag_index = 28;
    v.vag_hist1 = 0;
    v.vag_hist2 = 0;
    v.vag_pending_loop = false;
    v.vag_end_after_block = false;
    v.source_ended = false;
    v.next_ended = false;
    v.phase = 0u;
    v.prev_sample = 0;
    v.curr_sample = 0;
    v.primed = false;
    return 0u;
}

std::uint32_t SasEngine::set_voice_pcm(std::uint32_t voice, std::uint32_t addr, std::uint32_t samples,
                                       std::int32_t loop_start) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    if (addr != 0u && (samples == 0u || samples > 0x1000000u)) return sas_error::kInvalidPcmSize;
    if (loop_start >= static_cast<std::int32_t>(samples)) return sas_error::kInvalidLoop;
    Voice &v = voices_[voice];
    if (addr == 0u || samples == 0u) {
        arm_voice_declick(v);
        v.kind = SourceKind::None;
        v.address = 0u;
        v.size = 0u;
        finish_voice(v);
        return 0u;
    }
    if (v.kind == SourceKind::Pcm && v.address == addr && v.size == samples && v.loop_start == loop_start) {
        return 0u;
    }
    arm_voice_declick(v);
    v.kind = SourceKind::Pcm;
    v.address = addr;
    v.size = samples;
    v.loop_start = loop_start;
    v.pcm_cursor = 0u;
    v.source_ended = false;
    v.next_ended = false;
    v.phase = 0u;
    v.prev_sample = 0;
    v.curr_sample = 0;
    v.primed = false;
    return 0u;
}

std::uint32_t SasEngine::set_voice_noise(std::uint32_t voice, std::uint32_t clock) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    if (clock >= 64u) return sas_error::kInvalidNoiseClock;
    Voice &v = voices_[voice];
    v.kind = SourceKind::Noise;
    v.noise_clock = clock;
    v.noise_timer = 0;
    v.source_ended = false;
    v.next_ended = false;
    v.primed = false;
    return 0u;
}

std::uint32_t SasEngine::set_pitch(std::uint32_t voice, std::uint32_t pitch) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    if (pitch == 0u || pitch > kSasPitchMax) return sas_error::kInvalidPitch;
    voices_[voice].pitch = pitch;
    return 0u;
}

std::uint32_t SasEngine::set_volume(std::uint32_t voice, std::int32_t l, std::int32_t r, std::int32_t sl,
                                    std::int32_t sr) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    for (const auto g : {l, r, sl, sr}) {
        if (g < -4096 || g > 4096) return sas_error::kInvalidVolume;
    }
    Voice &v = voices_[voice];
    v.vol_left = l;
    v.vol_right = r;
    v.send_left = sl;
    v.send_right = sr;
    return 0u;
}

std::uint32_t SasEngine::set_simple_adsr(std::uint32_t voice, std::uint32_t adsr1, std::uint32_t adsr2) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    try {
        voices_[voice].envelope.simple(adsr1 & 0xFFFFu, adsr2 & 0xDFFFu);
        voices_[voice].envelope_explicit = true;
    } catch (const std::runtime_error &) {
        return sas_error::kInvalidAdsrMode;
    }
    return 0u;
}

std::uint32_t SasEngine::set_adsr_rates(std::uint32_t voice, std::uint32_t flags, std::uint32_t a,
                                        std::uint32_t d, std::uint32_t s, std::uint32_t r) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    if ((flags & 0xFu) == 0u) return 0u;
    try {
        voices_[voice].envelope.rates(flags & 0xFu, {a, d, s, r});
        voices_[voice].envelope_explicit = true;
    } catch (const std::runtime_error &) {
        return sas_error::kInvalidAdsrRate;
    }
    return 0u;
}

std::uint32_t SasEngine::set_adsr_modes(std::uint32_t voice, std::uint32_t flags, std::uint32_t a,
                                        std::uint32_t d, std::uint32_t s, std::uint32_t r) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    if ((flags & 0xFu) == 0u) return 0u;
    try {
        voices_[voice].envelope.modes(flags & 0xFu, {a, d, s, r});
        voices_[voice].envelope_explicit = true;
    } catch (const std::runtime_error &) {
        return sas_error::kInvalidAdsrMode;
    }
    return 0u;
}

std::uint32_t SasEngine::set_sustain_level(std::uint32_t voice, std::uint32_t level) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    const std::uint32_t clamped = std::min<std::uint32_t>(level, ff4::SasEnvelope::maximum);
    try {
        voices_[voice].envelope.sustain_level(clamped);
        voices_[voice].envelope_explicit = true;
    } catch (const std::runtime_error &) {
        return sas_error::kInvalidParam;
    }
    return 0u;
}

std::uint32_t SasEngine::key_on(std::uint32_t voice) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    Voice &v = voices_[voice];
    if (v.paused || v.keyed) return sas_error::kInvalidKeyState;
    if (v.kind == SourceKind::None) return 0u;
    arm_voice_declick(v);

    v.block_offset = 0u;
    v.loop_offset = 0u;
    v.pcm_cursor = 0u;
    v.vag_index = 28;
    v.vag_hist1 = 0;
    v.vag_hist2 = 0;
    v.vag_pending_loop = false;
    v.vag_end_after_block = false;
    v.source_ended = false;
    v.next_ended = false;
    v.noise_timer = 0;
    v.phase = 0u;
    v.prev_sample = 0;
    v.curr_sample = 0;
    v.primed = false;

    v.envelope.end();
    v.envelope.key_on();
    v.playing = true;
    v.keyed = true;
    return 0u;
}

std::uint32_t SasEngine::key_off(std::uint32_t voice) {
    if (voice >= kSasMaxVoices) return sas_error::kInvalidVoice;
    Voice &v = voices_[voice];
    if (v.paused || !v.keyed) return sas_error::kInvalidKeyState;
    v.keyed = false;
    if (v.playing) {
        if (v.envelope_explicit && v.envelope.status().phase != ff4::SasEnvelope::Phase::off) {
            v.envelope.key_off();
        } else {
            arm_voice_declick(v);
            finish_voice(v);
        }
    }
    return 0u;
}

std::uint32_t SasEngine::set_pause(std::uint32_t voice_bits, bool pause) {
    for (std::uint32_t i = 0u; i < kSasMaxVoices; ++i) {
        if ((voice_bits & (1u << i)) != 0u) voices_[i].paused = pause;
    }
    return 0u;
}

std::uint32_t SasEngine::end_flag() const noexcept {
    std::uint32_t flags = 0u;
    for (std::uint32_t i = 0u; i < kSasMaxVoices; ++i) {
        if (!voices_[i].playing) flags |= (1u << i);
    }
    return flags;
}

std::uint32_t SasEngine::pause_flag() const noexcept {
    std::uint32_t flags = 0u;
    for (std::uint32_t i = 0u; i < kSasMaxVoices; ++i) {
        if (voices_[i].paused) flags |= (1u << i);
    }
    return flags;
}

std::uint32_t SasEngine::envelope_height(std::uint32_t voice) const noexcept {
    if (voice >= kSasMaxVoices) return 0u;
    return voices_[voice].envelope.height();
}

void SasEngine::finish_voice(Voice &v) noexcept {
    v.playing = false;
    v.keyed = false;
    v.last_dry_l = 0;
    v.last_dry_r = 0;
    v.envelope.end();
}

void SasEngine::decode_vag_block(const psprecomp::GuestMemory &memory, Voice &v) {
    if (v.vag_end_after_block) {
        v.source_ended = true;
        return;
    }
    if (v.vag_pending_loop) {
        v.block_offset = v.loop_offset;
        v.vag_pending_loop = false;
    }
    if (v.block_offset + 16u > v.size) {
        v.source_ended = true;
        return;
    }
    const std::uint8_t *blk = memory.raw_pointer(v.address + v.block_offset, 16u);
    if (blk == nullptr) {
        v.source_ended = true;
        return;
    }
    const std::uint8_t flags = blk[1];
    if (flags == 7u) {
        v.source_ended = true;
        return;
    }
    if ((flags & 4u) != 0u) v.loop_offset = v.block_offset;

    std::int32_t shift = blk[0] & 0x0Fu;
    std::int32_t pred = blk[0] >> 4u;
    if (pred > 4) pred = 0;
    if (shift > 12) shift = 9;

    for (std::int32_t i = 0; i < 28; ++i) {
        const std::uint8_t packed = blk[2 + i / 2];
        const std::int32_t nibble = (i & 1) != 0 ? (packed >> 4) : (packed & 0x0F);
        std::int32_t sample = static_cast<std::int16_t>(nibble << 12) >> shift;
        sample += (v.vag_hist1 * kVagPredA[pred] + v.vag_hist2 * kVagPredB[pred]) >> 6;
        sample = std::clamp(sample, -32768, 32767);
        v.vag_decoded[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(sample);
        v.vag_hist2 = v.vag_hist1;
        v.vag_hist1 = sample;
    }

    v.vag_index = 0;
    v.block_offset += 16u;
    if ((flags & 1u) != 0u) {
        if (((flags & 2u) != 0u) && v.vag_loop) {
            v.vag_pending_loop = true;
        } else {
            v.vag_end_after_block = true;
        }
    }
}

std::int16_t SasEngine::step_noise_sample(Voice &v) noexcept {
    // Authentic PS1/PSP SPU 44.1 kHz noise generator (nocash PSXSPX):
    // 6-bit noise_clock -> shift = clock >> 2 (0..15), step = 4 + (clock & 3) (4..7).
    const std::int32_t step = 4 + static_cast<std::int32_t>(v.noise_clock & 3u);
    const std::int32_t reload = 0x20000 >> (v.noise_clock >> 2u);
    v.noise_timer -= step;
    if (v.noise_timer < 0) {
        const std::uint32_t lvl = v.noise_lfsr;
        const std::uint32_t parity = ((lvl >> 15u) ^ (lvl >> 12u) ^ (lvl >> 11u) ^ (lvl >> 10u) ^ 1u) & 1u;
        v.noise_lfsr = ((lvl << 1u) | parity) & 0xFFFFu;
        if (v.noise_lfsr == 0xFFFFu) v.noise_lfsr = 0x0001u;
        v.noise_timer += reload;
        if (v.noise_timer < 0) v.noise_timer += reload;
    }
    return static_cast<std::int16_t>(v.noise_lfsr);
}

bool SasEngine::fetch_next_source_sample(const psprecomp::GuestMemory &memory, Voice &v, std::int16_t &out) {
    switch (v.kind) {
    case SourceKind::None:
    case SourceKind::Noise:
        out = 0;
        return false;
    case SourceKind::Pcm: {
        if (v.pcm_cursor >= v.size) {
            if (v.loop_start >= 0 && static_cast<std::uint32_t>(v.loop_start) < v.size) {
                v.pcm_cursor = static_cast<std::uint32_t>(v.loop_start);
            } else {
                out = 0;
                return false;
            }
        }
        const std::uint32_t addr = v.address + v.pcm_cursor * 2u;
        if (!memory.contains(addr, 2u)) {
            out = 0;
            return false;
        }
        out = std::bit_cast<std::int16_t>(memory.load16(addr));
        ++v.pcm_cursor;
        return true;
    }
    case SourceKind::Vag: {
        if (v.vag_index >= 28) {
            decode_vag_block(memory, v);
            if (v.source_ended) {
                out = 0;
                return false;
            }
        }
        out = v.vag_decoded[static_cast<std::size_t>(v.vag_index++)];
        return true;
    }
    }
    out = 0;
    return false;
}

std::uint32_t SasEngine::render(psprecomp::GuestMemory &memory, std::uint32_t out_addr, bool mix_input,
                                std::int32_t in_lvol, std::int32_t in_rvol) {
    const std::uint32_t frames = grain_;
    const std::uint32_t out_bytes = frames * (output_mode_ == 0u ? 4u : 8u);
    if ((out_addr & 1u) != 0u || !memory.contains(out_addr, out_bytes)) {
        return sas_error::kBadAddress;
    }

    std::array<std::vector<std::int64_t>, 4> buses;
    for (auto &b : buses) b.assign(frames, 0);

    for (std::uint32_t vi = 0u; vi < max_voices_; ++vi) {
        Voice &v = voices_[vi];
        if (v.declick_rem > 0u && !v.paused) {
            const std::uint32_t n = std::min<std::uint32_t>(frames, v.declick_rem);
            for (std::uint32_t f = 0u; f < n; ++f) {
                const std::int64_t rem = static_cast<std::int64_t>(v.declick_rem);
                buses[0][f] += (static_cast<std::int64_t>(v.declick_l) * rem) / kDeclickFrames;
                buses[1][f] += (static_cast<std::int64_t>(v.declick_r) * rem) / kDeclickFrames;
                --v.declick_rem;
            }
        }
        if (!v.playing || v.paused) continue;

        for (std::uint32_t f = 0u; f < frames; ++f) {
            if (!v.playing) break;

            // Advance envelope; note SasEnvelope::Phase::key_on provides hardware startup delay.
            const auto env_status = v.envelope.status();
            if (env_status.phase == ff4::SasEnvelope::Phase::key_on) {
                v.envelope.advance();
                continue;
            }
            if (env_status.phase == ff4::SasEnvelope::Phase::off) {
                finish_voice(v);
                break;
            }

            std::int32_t sample = 0;
            if (v.kind == SourceKind::Noise) {
                // Hardware PSP SAS noise advances at native 44.1 kHz, independent of v.pitch.
                sample = step_noise_sample(v);
            } else {
                if (!v.primed) {
                    if (!fetch_next_source_sample(memory, v, v.prev_sample)) {
                        v.source_ended = true;
                        finish_voice(v);
                        break;
                    }
                    if (!fetch_next_source_sample(memory, v, v.curr_sample)) {
                        v.curr_sample = v.prev_sample;
                        v.next_ended = true;
                    }
                    v.primed = true;
                }
                const std::int32_t frac = static_cast<std::int32_t>(v.phase & 0xFFFu);
                sample = (frac == 0) ? v.prev_sample
                                     : (v.prev_sample + (((v.curr_sample - v.prev_sample) * frac) >> 12));
            }

            // Exact FF4-verified Q30 -> Q15 envelope rounding and Q12 bus scaling.
            const std::uint32_t height = v.envelope.height();
            const std::int64_t env_q15 = (static_cast<std::int64_t>(height) + 0x4000) >> 15;
            const std::int64_t enveloped = (static_cast<std::int64_t>(sample) * env_q15 + 0x4000) >> 15;

            const std::int64_t dry_l = (enveloped * v.vol_left) >> 12;
            const std::int64_t dry_r = (enveloped * v.vol_right) >> 12;
            v.last_dry_l = static_cast<std::int32_t>(std::clamp<std::int64_t>(dry_l, -65536, 65536));
            v.last_dry_r = static_cast<std::int32_t>(std::clamp<std::int64_t>(dry_r, -65536, 65536));
            buses[0][f] += dry_l;
            buses[1][f] += dry_r;
            buses[2][f] += enveloped * v.send_left;
            buses[3][f] += enveloped * v.send_right;

            v.envelope.advance();
            if (v.envelope.status().phase == ff4::SasEnvelope::Phase::off) {
                finish_voice(v);
                break;
            }

            if (v.kind != SourceKind::Noise) {
                v.phase += v.pitch;
                const std::uint32_t steps = v.phase >> 12u;
                v.phase &= 0xFFFu;
                for (std::uint32_t s = 0u; s < steps; ++s) {
                    if (v.next_ended) {
                        v.source_ended = true;
                        finish_voice(v);
                        break;
                    }
                    v.prev_sample = v.curr_sample;
                    if (!fetch_next_source_sample(memory, v, v.curr_sample)) {
                        v.curr_sample = v.prev_sample;
                        v.next_ended = true;
                    }
                }
            }
        }
    }

    if (output_mode_ == 0u) {
        const std::int64_t cl = std::clamp<std::int32_t>(in_lvol, -4096, 4096);
        const std::int64_t cr = std::clamp<std::int32_t>(in_rvol, -4096, 4096);
        for (std::uint32_t f = 0u; f < frames; ++f) {
            std::int64_t l = reverb_.dry_on ? buses[0][f] : 0;
            std::int64_t r = reverb_.dry_on ? buses[1][f] : 0;
            if (mix_input) {
                const auto in_l = std::bit_cast<std::int16_t>(memory.load16(out_addr + f * 4u + 0u));
                const auto in_r = std::bit_cast<std::int16_t>(memory.load16(out_addr + f * 4u + 2u));
                l += (static_cast<std::int64_t>(in_l) * cl) >> 12;
                r += (static_cast<std::int64_t>(in_r) * cr) >> 12;
            }
            memory.store16(out_addr + f * 4u + 0u, std::bit_cast<std::uint16_t>(platform::soft_limit_s16(l)));
            memory.store16(out_addr + f * 4u + 2u, std::bit_cast<std::uint16_t>(platform::soft_limit_s16(r)));
        }
    } else {
        for (std::uint32_t f = 0u; f < frames; ++f) {
            memory.store16(out_addr + (0u * frames + f) * 2u, std::bit_cast<std::uint16_t>(clamp16(buses[0][f])));
            memory.store16(out_addr + (1u * frames + f) * 2u, std::bit_cast<std::uint16_t>(clamp16(buses[1][f])));
            memory.store16(out_addr + (2u * frames + f) * 2u,
                           std::bit_cast<std::uint16_t>(clamp16(buses[2][f] >> 12)));
            memory.store16(out_addr + (3u * frames + f) * 2u,
                           std::bit_cast<std::uint16_t>(clamp16(buses[3][f] >> 12)));
        }
    }
    return 0u;
}

} // namespace ff4_runner::audio
