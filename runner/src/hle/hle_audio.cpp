// sceAudio, sceSasCore, and sceAtrac3plus HLE bindings for the standalone FF4 runner.
#include "hle_common.hpp"
#include "audio/atrac_engine.hpp"
#include "audio/sas_engine.hpp"
#include "platform/audio_output.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <map>
#include <memory>
#include <vector>

namespace ff4_runner {
namespace {

constexpr std::uint32_t kAudioSampleRate = 44100u;
constexpr std::uint32_t kOutput2ChannelSlot = 8u;

namespace audio_error {
inline constexpr std::uint32_t kInvalidCh = 0x80260003u;
inline constexpr std::uint32_t kNoFreeCh = 0x80260004u;
inline constexpr std::uint32_t kBusy = 0x80260002u;
inline constexpr std::uint32_t kNotReserved = 0x80260008u;
inline constexpr std::uint32_t kInvalidVolume = 0x8026000Bu;
inline constexpr std::uint32_t kOutput2AlreadyReserved = 0x80268002u;
inline constexpr std::uint32_t kInvalidSize = 0x80000104u;
} // namespace audio_error

struct AudioChannelState {
    bool reserved{false};
    std::uint32_t samples{};
    std::uint32_t format{0u}; // 0x00 = stereo, 0x10 = mono
    std::uint32_t left_vol{0x8000u};
    std::uint32_t right_vol{0x8000u};
    std::uint64_t queued_until_us{};
};

struct AudioHleState {
    std::array<AudioChannelState, 8> channels{};
    AudioChannelState output2{};
    std::map<std::uint32_t, audio::SasEngine> sas_cores;
    std::array<std::unique_ptr<audio::AtracSlot>, audio::kMaxAtracSlots> atrac_slots{};
    AudioSummary summary{};
};

AudioHleState &audio_state() {
    static AudioHleState state;
    return state;
}

std::uint64_t frames_to_us(std::uint32_t frames, std::uint32_t rate = kAudioSampleRate) noexcept {
    return (static_cast<std::uint64_t>(frames) * 1'000'000ull + rate / 2u) / rate;
}

bool stage_pcm_from_guest(const psprecomp::GuestMemory &mem, std::uint32_t addr, std::uint32_t frames, bool mono,
                          std::vector<std::int16_t> &out) {
    const std::size_t scalars = static_cast<std::size_t>(frames) * (mono ? 1u : 2u);
    const std::size_t bytes = scalars * sizeof(std::int16_t);
    if (!mem.contains(addr, bytes)) return false;
    out.resize(scalars);
    const std::uint8_t *raw = mem.raw_pointer(addr, bytes);
    if (raw != nullptr) {
        for (std::size_t i = 0u; i < scalars; ++i) {
            const std::uint16_t bits =
                static_cast<std::uint16_t>(raw[i * 2u] | (static_cast<std::uint16_t>(raw[i * 2u + 1u]) << 8u));
            out[i] = std::bit_cast<std::int16_t>(bits);
        }
    } else {
        for (std::size_t i = 0u; i < scalars; ++i) {
            out[i] = std::bit_cast<std::int16_t>(mem.load16(addr + static_cast<std::uint32_t>(i * 2u)));
        }
    }
    return true;
}

void submit_channel_pcm(Runtime &rt, AllegrexContext &ctx, std::uint32_t ch_idx, std::uint32_t lvol,
                        std::uint32_t rvol, std::uint32_t buf_addr, bool blocking) {
    if (ch_idx >= audio_state().channels.size()) {
        kernel().finish(ctx, audio_error::kInvalidCh);
        return;
    }
    AudioChannelState &ch = audio_state().channels[ch_idx];
    if (!ch.reserved) {
        kernel().finish(ctx, audio_error::kNotReserved);
        return;
    }
    if (lvol != 0xFFFFFFFFu && lvol > 0xFFFFFu) {
        kernel().finish(ctx, audio_error::kInvalidVolume);
        return;
    }
    if (rvol != 0xFFFFFFFFu && rvol > 0xFFFFFu) {
        kernel().finish(ctx, audio_error::kInvalidVolume);
        return;
    }
    if (lvol != 0xFFFFFFFFu) ch.left_vol = lvol;
    if (rvol != 0xFFFFFFFFu) ch.right_vol = rvol;

    const std::uint32_t frames = ch.samples;
    const bool mono = (ch.format & 0x10u) != 0u;
    const std::uint64_t now = kernel().now_us();
    const std::uint64_t dur_us = frames_to_us(frames);

    if (!blocking && ch.queued_until_us > now + dur_us) {
        kernel().finish(ctx, audio_error::kBusy);
        return;
    }

    if (ch.queued_until_us < now) ch.queued_until_us = now;
    const std::uint64_t start_us = ch.queued_until_us;

    if (buf_addr != 0u && frames != 0u) {
        static std::vector<std::int16_t> staging;
        if (stage_pcm_from_guest(rt.memory(), buf_addr, frames, mono, staging)) {
            platform::audio_output_submit(staging, frames, !mono, ch.left_vol, ch.right_vol, kAudioSampleRate,
                                          ch_idx, start_us, now);
        }
        ch.queued_until_us += dur_us;
        ++audio_state().summary.audio_buffers;
        audio_state().summary.audio_frames += frames;
    }

    if (blocking && start_us > now) {
        kernel().delay_current(ctx, start_us - now, frames);
    } else {
        kernel().finish(ctx, frames);
    }
}

audio::SasEngine *find_sas_core(const psprecomp::GuestMemory &mem, std::uint32_t addr, std::uint32_t &err) {
    constexpr std::uint32_t kSasCoreBytes = 3616u;
    if ((addr & 63u) != 0u || !mem.contains(addr, kSasCoreBytes)) {
        err = audio::sas_error::kBadAddress;
        return nullptr;
    }
    const std::uint32_t key = psprecomp::GuestMemory::canonical(addr);
    const auto it = audio_state().sas_cores.find(key);
    if (it == audio_state().sas_cores.end()) {
        err = audio::sas_error::kNotInit;
        return nullptr;
    }
    err = 0u;
    return &it->second;
}

audio::AtracSlot *find_atrac_slot(std::uint32_t id, std::uint32_t &err) {
    if (id >= audio::kMaxAtracSlots) {
        err = audio::atrac_error::kBadAtracId;
        return nullptr;
    }
    auto *slot = audio_state().atrac_slots[id].get();
    if (slot == nullptr) {
        err = audio::atrac_error::kBadAtracId;
        return nullptr;
    }
    err = 0u;
    return slot;
}

void write_u32_opt(psprecomp::GuestMemory &mem, std::uint32_t addr, std::uint32_t value) {
    if (addr != 0u && mem.contains(addr, 4u)) mem.store32(addr, value);
}

void register_sce_audio(HleRegistrar &hle) {
    // sceAudioOutput2Reserve(samplecount) - takes ONE argument (a0).
    hle.add("sceAudio", 0x01562BA3u, "sceAudioOutput2Reserve", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t samples = arg(ctx, 0) & 0x7FFFFFFFu;
        if (samples < 17u || samples > 4111u) {
            kernel().finish(ctx, audio_error::kInvalidSize);
            return;
        }
        auto &out2 = audio_state().output2;
        if (out2.reserved) {
            kernel().finish(ctx, audio_error::kOutput2AlreadyReserved);
            return;
        }
        platform::audio_output_reset_channel(kOutput2ChannelSlot);
        out2 = AudioChannelState{};
        out2.reserved = true;
        out2.samples = samples;
        out2.format = 0u; // Stereo 44.1 kHz
        kernel().finish(ctx, 0u);
    });

    // sceAudioOutput2OutputBlocking(vol, buf)
    hle.add("sceAudio", 0x2D53F36Eu, "sceAudioOutput2OutputBlocking", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t vol = arg(ctx, 0);
        const std::uint32_t buf = arg(ctx, 1);
        if (vol > 0xFFFFFu) {
            kernel().finish(ctx, audio_error::kInvalidVolume);
            return;
        }
        auto &out2 = audio_state().output2;
        if (!out2.reserved) {
            kernel().finish(ctx, audio_error::kNotReserved);
            return;
        }
        const std::uint32_t frames = out2.samples;
        const std::uint64_t now = kernel().now_us();
        if (out2.queued_until_us < now) out2.queued_until_us = now;
        const std::uint64_t start_us = out2.queued_until_us;

        std::uint32_t ret = 0u;
        if (buf != 0u) {
            static std::vector<std::int16_t> staging;
            if (!stage_pcm_from_guest(rt.memory(), buf, frames, false, staging)) {
                kernel().finish(ctx, error::kIllegalAddr);
                return;
            }
            out2.left_vol = vol;
            out2.right_vol = vol;
            platform::audio_output_submit(staging, frames, true, vol, vol, kAudioSampleRate, kOutput2ChannelSlot,
                                          start_us, now);
            out2.queued_until_us += frames_to_us(frames);
            ++audio_state().summary.output2_buffers;
            audio_state().summary.audio_frames += frames;
            ret = frames;
        }

        if (start_us > now) {
            kernel().delay_current(ctx, start_us - now, ret);
        } else {
            kernel().finish(ctx, ret);
        }
    });

    // sceAudioChReserve(channel, samplecount, format)
    hle.add("sceAudio", 0x5EC81C55u, "sceAudioChReserve", [](Runtime &, AllegrexContext &ctx) {
        auto ch = static_cast<std::int32_t>(arg(ctx, 0));
        const std::uint32_t samples = arg(ctx, 1);
        const std::uint32_t format = arg(ctx, 2);
        if (samples < 64u || samples > 65472u || (samples & 63u) != 0u) {
            kernel().finish(ctx, audio_error::kInvalidSize);
            return;
        }
        auto &channels = audio_state().channels;
        if (ch < 0) {
            ch = -1;
            for (std::size_t i = 0u; i < channels.size(); ++i) {
                if (!channels[i].reserved) {
                    ch = static_cast<std::int32_t>(i);
                    break;
                }
            }
            if (ch < 0) {
                kernel().finish(ctx, audio_error::kNoFreeCh);
                return;
            }
        }
        if (static_cast<std::size_t>(ch) >= channels.size()) {
            kernel().finish(ctx, audio_error::kInvalidCh);
            return;
        }
        auto &slot = channels[static_cast<std::size_t>(ch)];
        if (slot.reserved) {
            kernel().finish(ctx, audio_error::kBusy);
            return;
        }
        platform::audio_output_reset_channel(static_cast<std::uint32_t>(ch));
        slot = AudioChannelState{};
        slot.reserved = true;
        slot.samples = samples;
        slot.format = format;
        kernel().finish(ctx, static_cast<std::uint32_t>(ch));
    });

    hle.add("sceAudio", 0x6FC46853u, "sceAudioChRelease", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t ch = arg(ctx, 0);
        if (ch >= audio_state().channels.size()) {
            kernel().finish(ctx, audio_error::kInvalidCh);
            return;
        }
        audio_state().channels[ch] = AudioChannelState{};
        platform::audio_output_reset_channel(ch);
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAudio", 0xCB2E439Eu, "sceAudioSetChannelDataLen", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t ch = arg(ctx, 0);
        const std::uint32_t samples = arg(ctx, 1);
        if (ch >= audio_state().channels.size() || !audio_state().channels[ch].reserved) {
            kernel().finish(ctx, audio_error::kInvalidCh);
            return;
        }
        if (samples < 64u || samples > 65472u || (samples & 63u) != 0u) {
            kernel().finish(ctx, audio_error::kInvalidSize);
            return;
        }
        audio_state().channels[ch].samples = samples;
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAudio", 0x95FD0C2Du, "sceAudioChangeChannelConfig", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t ch = arg(ctx, 0);
        if (ch >= audio_state().channels.size() || !audio_state().channels[ch].reserved) {
            kernel().finish(ctx, audio_error::kInvalidCh);
            return;
        }
        audio_state().channels[ch].format = arg(ctx, 1);
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAudio", 0xB7E1D8E7u, "sceAudioChangeChannelVolume", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t ch = arg(ctx, 0);
        const std::uint32_t lvol = arg(ctx, 1);
        const std::uint32_t rvol = arg(ctx, 2);
        if (ch >= audio_state().channels.size() || !audio_state().channels[ch].reserved) {
            kernel().finish(ctx, audio_error::kInvalidCh);
            return;
        }
        if (lvol != 0xFFFFFFFFu) audio_state().channels[ch].left_vol = lvol;
        if (rvol != 0xFFFFFFFFu) audio_state().channels[ch].right_vol = rvol;
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAudio", 0xB011922Fu, "sceAudioGetChannelRestLength", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t ch = arg(ctx, 0);
        if (ch >= audio_state().channels.size() || !audio_state().channels[ch].reserved) {
            kernel().finish(ctx, audio_error::kInvalidCh);
            return;
        }
        const std::uint64_t now = kernel().now_us();
        const auto &slot = audio_state().channels[ch];
        const std::uint64_t rem_us = slot.queued_until_us > now ? slot.queued_until_us - now : 0u;
        const std::uint32_t rem_samples = static_cast<std::uint32_t>((rem_us * kAudioSampleRate) / 1'000'000ull);
        kernel().finish(ctx, rem_samples);
    });

    hle.add("sceAudio", 0x136CAF51u, "sceAudioOutputBlocking", [](Runtime &rt, AllegrexContext &ctx) {
        submit_channel_pcm(rt, ctx, arg(ctx, 0), arg(ctx, 1), arg(ctx, 1), arg(ctx, 2), true);
    });
    hle.add("sceAudio", 0x13F592BCu, "sceAudioOutputPannedBlocking", [](Runtime &rt, AllegrexContext &ctx) {
        submit_channel_pcm(rt, ctx, arg(ctx, 0), arg(ctx, 1), arg(ctx, 2), arg(ctx, 3), true);
    });
    hle.add("sceAudio", 0xE2D56B2Du, "sceAudioOutputPanned", [](Runtime &rt, AllegrexContext &ctx) {
        submit_channel_pcm(rt, ctx, arg(ctx, 0), arg(ctx, 1), arg(ctx, 2), arg(ctx, 3), false);
    });
}

void register_sce_sas(HleRegistrar &hle) {
    hle.add("sceSasCore", 0x42778A9Fu, "__sceSasInit", [](Runtime &rt, AllegrexContext &ctx) {
        const std::uint32_t core_addr = arg(ctx, 0);
        constexpr std::uint32_t kSasCoreBytes = 3616u;
        if ((core_addr & 63u) != 0u || !rt.memory().contains(core_addr, kSasCoreBytes)) {
            kernel().finish(ctx, audio::sas_error::kBadAddress);
            return;
        }
        audio::SasEngine engine;
        const std::uint32_t res = engine.init(arg(ctx, 1), arg(ctx, 2), arg(ctx, 3), arg(ctx, 4));
        if (res == 0u) {
            rt.memory().zero(core_addr, kSasCoreBytes);
            audio_state().sas_cores[psprecomp::GuestMemory::canonical(core_addr)] = std::move(engine);
        }
        kernel().finish(ctx, res);
    });

    hle.add("sceSasCore", 0xBD11B7C2u, "__sceSasGetGrain", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->grain() : err);
    });
    hle.add("sceSasCore", 0xD1E0A01Eu, "__sceSasSetGrain", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_grain(arg(ctx, 1)) : err);
    });
    hle.add("sceSasCore", 0xE175EF66u, "__sceSasGetOutputmode", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->output_mode() : err);
    });
    hle.add("sceSasCore", 0xE855BF76u, "__sceSasSetOutputmode", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_output_mode(arg(ctx, 1)) : err);
    });

    hle.add("sceSasCore", 0x99944089u, "__sceSasSetVoice", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        const std::uint32_t loop = arg(ctx, 4);
        if (loop > 1u) { kernel().finish(ctx, audio::sas_error::kInvalidLoop); return; }
        kernel().finish(ctx, sas->set_voice_vag(arg(ctx, 1), arg(ctx, 2), arg(ctx, 3), loop != 0u));
    });
    hle.add("sceSasCore", 0xE1CD9561u, "__sceSasSetVoicePCM", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        kernel().finish(ctx, sas->set_voice_pcm(arg(ctx, 1), arg(ctx, 2), arg(ctx, 3),
                                                static_cast<std::int32_t>(arg(ctx, 4))));
    });
    hle.add("sceSasCore", 0xB7660A23u, "__sceSasSetNoise", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_voice_noise(arg(ctx, 1), arg(ctx, 2)) : err);
    });

    hle.add("sceSasCore", 0xAD84D37Fu, "__sceSasSetPitch", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_pitch(arg(ctx, 1), arg(ctx, 2)) : err);
    });
    hle.add("sceSasCore", 0x440CA7D8u, "__sceSasSetVolume", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        kernel().finish(ctx, sas->set_volume(arg(ctx, 1), static_cast<std::int32_t>(arg(ctx, 2)),
                                             static_cast<std::int32_t>(arg(ctx, 3)),
                                             static_cast<std::int32_t>(arg(ctx, 4)),
                                             static_cast<std::int32_t>(arg(ctx, 5))));
    });
    hle.add("sceSasCore", 0xCBCD4F79u, "__sceSasSetSimpleADSR", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_simple_adsr(arg(ctx, 1), arg(ctx, 2), arg(ctx, 3)) : err);
    });
    hle.add("sceSasCore", 0x019B25EBu, "__sceSasSetADSR", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_adsr_rates(arg(ctx, 1), arg(ctx, 2), arg(ctx, 3), arg(ctx, 4),
                                                       arg(ctx, 5), arg(ctx, 6))
                                 : err);
    });
    hle.add("sceSasCore", 0x9EC3676Au, "__sceSasSetADSRmode", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_adsr_modes(arg(ctx, 1), arg(ctx, 2), arg(ctx, 3), arg(ctx, 4),
                                                       arg(ctx, 5), arg(ctx, 6))
                                 : err);
    });
    hle.add("sceSasCore", 0x5F9529F6u, "__sceSasSetSL", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_sustain_level(arg(ctx, 1), arg(ctx, 2)) : err);
    });

    hle.add("sceSasCore", 0x76F01ACAu, "__sceSasSetKeyOn", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        const std::uint32_t res = sas ? sas->key_on(arg(ctx, 1)) : err;
        if (res == 0u) ++audio_state().summary.sas_key_ons;
        kernel().finish(ctx, res);
    });
    hle.add("sceSasCore", 0xA0CF2FA4u, "__sceSasSetKeyOff", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->key_off(arg(ctx, 1)) : err);
    });
    hle.add("sceSasCore", 0x787D04D5u, "__sceSasSetPause", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->set_pause(arg(ctx, 1), arg(ctx, 2) != 0u) : err);
    });
    hle.add("sceSasCore", 0x68A46B95u, "__sceSasGetEndFlag", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->end_flag() : err);
    });
    hle.add("sceSasCore", 0x2C8E6AB3u, "__sceSasGetPauseFlag", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        kernel().finish(ctx, sas ? sas->pause_flag() : err);
    });
    hle.add("sceSasCore", 0x74AE582Au, "__sceSasGetEnvelopeHeight", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        const std::uint32_t voice = arg(ctx, 1);
        if (voice >= audio::kSasMaxVoices) { kernel().finish(ctx, audio::sas_error::kInvalidVoice); return; }
        kernel().finish(ctx, sas->envelope_height(voice));
    });
    hle.add("sceSasCore", 0x07F58C24u, "__sceSasGetAllEnvelopeHeights", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        const std::uint32_t out = arg(ctx, 1);
        if ((out & 3u) != 0u || !rt.memory().contains(out, 128u)) {
            kernel().finish(ctx, audio::sas_error::kInvalidParam);
            return;
        }
        for (std::uint32_t i = 0u; i < audio::kSasMaxVoices; ++i) {
            rt.memory().store32(out + i * 4u, sas->envelope_height(i));
        }
        kernel().finish(ctx, 0u);
    });

    hle.add("sceSasCore", 0x33D4AB37u, "__sceSasRevType", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (sas) sas->set_reverb_type(static_cast<std::int32_t>(arg(ctx, 1)));
        kernel().finish(ctx, err);
    });
    hle.add("sceSasCore", 0x267A6DD2u, "__sceSasRevParam", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (sas) sas->set_reverb_param(arg(ctx, 1), arg(ctx, 2));
        kernel().finish(ctx, err);
    });
    hle.add("sceSasCore", 0xD5A229C9u, "__sceSasRevEVOL", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (sas) sas->set_reverb_evol(static_cast<std::int32_t>(arg(ctx, 1)), static_cast<std::int32_t>(arg(ctx, 2)));
        kernel().finish(ctx, err);
    });
    hle.add("sceSasCore", 0xF983B186u, "__sceSasRevVON", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (sas) sas->set_reverb_von(arg(ctx, 1) != 0u, arg(ctx, 2) != 0u);
        kernel().finish(ctx, err);
    });

    hle.add("sceSasCore", 0xA3589D81u, "__sceSasCore", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        const std::uint32_t res = sas->render(rt.memory(), arg(ctx, 1), false, 0, 0);
        if (res == 0u) ++audio_state().summary.sas_renders;
        kernel().finish(ctx, res);
    });
    hle.add("sceSasCore", 0x50A14DFCu, "__sceSasCoreWithMix", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *sas = find_sas_core(rt.memory(), arg(ctx, 0), err);
        if (!sas) { kernel().finish(ctx, err); return; }
        const std::uint32_t res = sas->render(rt.memory(), arg(ctx, 1), true,
                                              static_cast<std::int32_t>(arg(ctx, 2)),
                                              static_cast<std::int32_t>(arg(ctx, 3)));
        if (res == 0u) ++audio_state().summary.sas_renders;
        kernel().finish(ctx, res);
    });
}

void register_sce_atrac(HleRegistrar &hle) {
    hle.add("sceAtrac3plus", 0x780F88D1u, "sceAtracGetAtracID", [](Runtime &, AllegrexContext &ctx) {
        const std::uint32_t codec = arg(ctx, 0);
        if (codec != audio::kCodecAtrac3Plus && codec != audio::kCodecAtrac3) {
            kernel().finish(ctx, audio::atrac_error::kBadCodecType);
            return;
        }
        auto &slots = audio_state().atrac_slots;
        for (std::uint32_t i = 0u; i < slots.size(); ++i) {
            if (!slots[i]) {
                slots[i] = std::make_unique<audio::AtracSlot>(codec);
                kernel().finish(ctx, i);
                return;
            }
        }
        kernel().finish(ctx, audio::atrac_error::kNoAtracId);
    });

    hle.add("sceAtrac3plus", 0x0E2A73ABu, "sceAtracSetData", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        const std::uint32_t res = slot->set_data(rt.memory(), arg(ctx, 1), arg(ctx, 2));
        if (res == 0u) ++audio_state().summary.atrac_tracks_opened;
        kernel().finish(ctx, res);
    });

    hle.add("sceAtrac3plus", 0x61EB33F5u, "sceAtracReleaseAtracID", [](Runtime &, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        const std::uint32_t id = arg(ctx, 0);
        if (!find_atrac_slot(id, err)) { kernel().finish(ctx, err); return; }
        audio_state().atrac_slots[id].reset();
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAtrac3plus", 0x6A8C3CD5u, "sceAtracDecodeData", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }

        const std::uint32_t out_buf = arg(ctx, 1);
        const std::uint32_t out_n = arg(ctx, 2);
        const std::uint32_t out_end = arg(ctx, 3);
        const std::uint32_t out_remain = arg(ctx, 4);

        static std::vector<std::int16_t> pcm;
        const auto res = slot->decode_next(rt.memory(), pcm);
        write_u32_opt(rt.memory(), out_remain, static_cast<std::uint32_t>(res.remain_frames));
        write_u32_opt(rt.memory(), out_n, res.samples);
        write_u32_opt(rt.memory(), out_end, res.ended ? 1u : 0u);

        if (res.status == 0u && out_buf != 0u && res.samples != 0u) {
            const std::size_t bytes = static_cast<std::size_t>(res.samples) * 4u;
            if (!rt.memory().contains(out_buf, bytes)) {
                kernel().finish(ctx, error::kIllegalAddr);
                return;
            }
            for (std::size_t i = 0u; i < pcm.size(); ++i) {
                rt.memory().store16(out_buf + static_cast<std::uint32_t>(i * 2u),
                                    std::bit_cast<std::uint16_t>(pcm[i]));
            }
            ++audio_state().summary.atrac_decodes;
        }
        kernel().finish(ctx, res.status);
    });

    hle.add("sceAtrac3plus", 0x36FAABFBu, "sceAtracGetNextSample", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        if (!slot->has_data()) { kernel().finish(ctx, audio::atrac_error::kNoData); return; }
        write_u32_opt(rt.memory(), arg(ctx, 1), slot->next_sample_count());
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAtrac3plus", 0x868120B5u, "sceAtracSetLoopNum", [](Runtime &, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        kernel().finish(ctx, slot->set_loop_num(static_cast<std::int32_t>(arg(ctx, 1))));
    });

    hle.add("sceAtrac3plus", 0x9AE849A7u, "sceAtracGetRemainFrame", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        if (!slot->has_data()) { kernel().finish(ctx, audio::atrac_error::kNoData); return; }
        write_u32_opt(rt.memory(), arg(ctx, 1), 0xFFFFFFFFu); // Entire track is in RAM
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAtrac3plus", 0xA2BBA8BEu, "sceAtracGetSoundSample", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        if (!slot->has_data()) { kernel().finish(ctx, audio::atrac_error::kNoData); return; }
        const auto &h = slot->header();
        write_u32_opt(rt.memory(), arg(ctx, 1), static_cast<std::uint32_t>(h.end_sample));
        write_u32_opt(rt.memory(), arg(ctx, 2), static_cast<std::uint32_t>(h.loop_start));
        write_u32_opt(rt.memory(), arg(ctx, 3), static_cast<std::uint32_t>(h.loop_end));
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAtrac3plus", 0xB3B5D042u, "sceAtracGetOutputChannel", [](Runtime &rt, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        if (!slot->has_data()) { kernel().finish(ctx, audio::atrac_error::kNoData); return; }
        write_u32_opt(rt.memory(), arg(ctx, 1), slot->output_channels());
        kernel().finish(ctx, 0u);
    });

    hle.add("sceAtrac3plus", 0xECA32A99u, "sceAtracIsSecondBufferNeeded", [](Runtime &, AllegrexContext &ctx) {
        std::uint32_t err = 0u;
        auto *slot = find_atrac_slot(arg(ctx, 0), err);
        if (!slot) { kernel().finish(ctx, err); return; }
        if (!slot->has_data()) { kernel().finish(ctx, audio::atrac_error::kNoData); return; }
        kernel().finish(ctx, 0u); // Complete buffer resident in RAM
    });
}

} // namespace

AudioSummary audio_summary() noexcept { return audio_state().summary; }

void shutdown_audio() {
    platform::audio_output_shutdown();
    audio_state().atrac_slots = {};
    audio_state().sas_cores.clear();
}

void register_audio(HleRegistrar &hle, bool enable_host_output) {
    shutdown_audio();
    audio_state() = AudioHleState{};
    platform::audio_output_set_enabled(enable_host_output);

    kernel().add_vblank_hook([]() { platform::audio_output_advance(kernel().now_us()); });

    register_sce_audio(hle);
    register_sce_sas(hle);
    register_sce_atrac(hle);
}

} // namespace ff4_runner
