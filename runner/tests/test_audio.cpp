// Unit tests for audio subsystem: SasEngine (VAG, PCM, pitch, ADSR, CoreWithMix),
// AtracSlot (RIFF/WAVE + at3_standalone), and StreamingLinearResampler.
#include "audio/atrac_engine.hpp"
#include "audio/sas_engine.hpp"
#include "platform/audio_output.hpp"
#include "psprecomp/guest_memory.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

void push_u16(std::vector<std::uint8_t> &buf, std::uint16_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void push_u32(std::vector<std::uint8_t> &buf, std::uint32_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

void push_tag(std::vector<std::uint8_t> &buf, const char tag[4]) {
    for (int i = 0; i < 4; ++i) buf.push_back(static_cast<std::uint8_t>(tag[i]));
}

void test_sas_pcm_pitch_and_mix() {
    psprecomp::GuestMemory mem;
    ff4_runner::audio::SasEngine sas;
    require(sas.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");
    require(sas.end_flag() == 0xFFFFFFFFu, "all voices should start ended");

    constexpr std::uint32_t kPcm = 0x08900000u;
    constexpr std::uint32_t kOut = 0x08902000u;
    // Constant +8000 PCM source (128 samples)
    for (std::uint32_t i = 0u; i < 128u; ++i) {
        mem.store16(kPcm + i * 2u, static_cast<std::uint16_t>(8000));
    }

    // Pre-fill output buffer with +2000 on L, -4000 on R to test __sceSasCoreWithMix scaling input!
    for (std::uint32_t f = 0u; f < 64u; ++f) {
        mem.store16(kOut + f * 4u + 0u, std::bit_cast<std::uint16_t>(std::int16_t{2000}));
        mem.store16(kOut + f * 4u + 2u, std::bit_cast<std::uint16_t>(std::int16_t{-4000}));
    }

    require(sas.set_voice_pcm(0u, kPcm, 128u, -1) == 0u, "set_voice_pcm failed");
    require(sas.set_volume(0u, 0x0800, 0x1000, 0, 0) == 0u, "set_volume failed"); // L=0.5, R=1.0
    require(sas.set_pitch(0u, 0x2000u) == 0u, "set_pitch 2x failed");
    require(sas.key_on(0u) == 0u, "key_on failed");
    require((sas.end_flag() & 1u) == 0u, "voice 0 should be playing");

    // Mix with input volume 0x0800 (0.5x on existing input):
    // First 32 frames are key_on startup delay (voice contributes 0 -> output = input * 0.5 = +1000 / -2000).
    // Frames 33..63 have full envelope (attack = max -> 1 step to full) so voice contributes +4000 L, +8000 R,
    // plus input (+1000 L, -2000 R) => +5000 L, +6000 R!
    require(sas.render(mem, kOut, true, 0x0800, 0x0800) == 0u, "CoreWithMix render failed");

    const auto f0_l = std::bit_cast<std::int16_t>(mem.load16(kOut + 0u));
    const auto f0_r = std::bit_cast<std::int16_t>(mem.load16(kOut + 2u));
    require(f0_l == 1000 && f0_r == -2000, "CoreWithMix input scaling mismatch during startup delay");

    const auto f40_l = std::bit_cast<std::int16_t>(mem.load16(kOut + 40u * 4u + 0u));
    const auto f40_r = std::bit_cast<std::int16_t>(mem.load16(kOut + 40u * 4u + 2u));
    require(f40_l == 5000 && f40_r == 6000, "CoreWithMix voice + input sum mismatch");
}

void test_sas_vag_loop_and_keyoff() {
    psprecomp::GuestMemory mem;
    ff4_runner::audio::SasEngine sas;
    require(sas.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");

    constexpr std::uint32_t kVag = 0x08910000u;
    constexpr std::uint32_t kOut = 0x08911000u;

    // Single looping VAG block: predictor=0, shift=0, flags=6 (loop start), non-zero nibbles,
    // followed by flags=3 (loop end + repeat).
    mem.store8(kVag + 0u, 0x02u); // pred=0, shift=2
    mem.store8(kVag + 1u, 0x06u); // loop start
    for (std::uint32_t i = 2u; i < 16u; ++i) mem.store8(kVag + i, 0x22u);
    mem.store8(kVag + 16u, 0x02u);
    mem.store8(kVag + 17u, 0x03u); // end + loop
    for (std::uint32_t i = 18u; i < 32u; ++i) mem.store8(kVag + i, 0x22u);

    require(sas.set_voice_vag(1u, kVag, 32u, true) == 0u, "set_voice_vag failed");
    require(sas.key_on(1u) == 0u, "vag key_on failed");

    // Render 3 grains (192 frames > 56 VAG samples) -> looping voice must stay active and emit non-zero PCM.
    bool saw_nonzero = false;
    for (int g = 0; g < 3; ++g) {
        require(sas.render(mem, kOut, false, 0, 0) == 0u, "VAG render failed");
        for (std::uint32_t f = 0u; f < 64u; ++f) {
            if (mem.load16(kOut + f * 4u) != 0u) saw_nonzero = true;
        }
    }
    require(saw_nonzero, "VAG looping voice produced silence");
    require((sas.end_flag() & (1u << 1u)) == 0u, "looping VAG voice stopped prematurely");

    require(sas.key_off(1u) == 0u, "VAG key_off failed");
    require((sas.end_flag() & (1u << 1u)) != 0u, "VAG voice did not end on default key_off");
}

void test_atrac3plus_riff_and_standalone_decoder() {
    // Build a valid minimal ATRAC3+ RIFF/WAVE container with 12-byte fact chunk + smpl loop + 2 blocks.
    constexpr std::uint32_t kBlockAlign = 0x178u; // 64 kbps stereo ATRAC3+ block align
    constexpr std::uint32_t kBlocks = 4u;
    constexpr std::uint32_t kDataBytes = kBlockAlign * kBlocks;

    std::vector<std::uint8_t> body;
    // fmt chunk (52 bytes WAVEFORMATEXTENSIBLE)
    push_tag(body, "fmt ");
    push_u32(body, 52u);
    push_u16(body, 0xFFFEu);       // WAVE_FORMAT_EXTENSIBLE
    push_u16(body, 2u);            // stereo
    push_u32(body, 44100u);        // sample rate
    push_u32(body, 8000u);         // avg bytes/sec
    push_u16(body, kBlockAlign);   // block align
    push_u16(body, 0u);            // bits per sample
    push_u16(body, 34u);           // cbSize
    for (int i = 0; i < 34; ++i) body.push_back(0u);

    // fact chunk (12 bytes: sample_count=4096, encoder_offset=0x800, loop_offset=0x8B8)
    push_tag(body, "fact");
    push_u32(body, 12u);
    push_u32(body, 4096u);
    push_u32(body, 0x800u);
    push_u32(body, 0x8B8u);

    // smpl chunk (60 bytes, 1 forward loop from 0x8B8+100 .. 0x8B8+2100)
    push_tag(body, "smpl");
    push_u32(body, 60u);
    for (int i = 0; i < 7; ++i) push_u32(body, 0u);
    push_u32(body, 1u); // cSampleLoops = 1
    push_u32(body, 0u); // cbSamplerData
    push_u32(body, 0u); // dwIdentifier
    push_u32(body, 0u); // dwType = forward
    push_u32(body, 0x8B8u + 100u);
    push_u32(body, 0x8B8u + 2100u);
    push_u32(body, 0u); // fraction
    push_u32(body, 0u); // playCount

    // data chunk
    push_tag(body, "data");
    push_u32(body, kDataBytes);
    body.resize(body.size() + kDataBytes, 0u);

    std::vector<std::uint8_t> wav;
    push_tag(wav, "RIFF");
    push_u32(wav, static_cast<std::uint32_t>(4u + body.size()));
    push_tag(wav, "WAVE");
    wav.insert(wav.end(), body.begin(), body.end());

    ff4_runner::audio::AtracTrackHeader hdr{};
    const auto err = ff4_runner::audio::parse_atrac_riff_header(wav.data(), wav.size(), hdr);
    require(!err.has_value(), "ATRAC3+ RIFF parse failed");
    require(hdr.codec == ff4_runner::audio::kCodecAtrac3Plus, "expected ATRAC3+ codec");
    require(hdr.channels == 2u && hdr.block_align == kBlockAlign, "header channels/block_align mismatch");
    require(hdr.leading_skip == 0x800u + 0x170u, "leading_skip mismatch");
    require(hdr.end_sample == 4095, "end_sample mismatch");
    require(hdr.loop_start == 100 && hdr.loop_end == 2100, "loop_start/loop_end mismatch");

    psprecomp::GuestMemory mem;
    constexpr std::uint32_t kBuf = 0x08920000u;
    mem.copy_in(kBuf, wav);

    ff4_runner::audio::AtracSlot slot(ff4_runner::audio::kCodecAtrac3Plus);
    require(slot.set_data(mem, kBuf, static_cast<std::uint32_t>(wav.size())) == 0u,
            "AtracSlot::set_data failed (at3_standalone alloc)");
    require(slot.set_loop_num(1) == 0u, "AtracSlot::set_loop_num failed");
    // leading_skip = 0x970 = 2416 -> 2416 % 2048 = 368 -> first chunk = 2048 - 368 = 1680 samples
    require(slot.next_sample_count() == 1680u, "unexpected first ATRAC3+ sample count");

    std::vector<std::int16_t> pcm;
    const auto d1 = slot.decode_next(mem, pcm);
    require(d1.status == 0u && d1.samples == 1680u && !d1.ended && d1.remain_frames == -1,
            "first AtracSlot::decode_next mismatch");
    require(pcm.size() == 1680u * 2u, "decoded stereo PCM size mismatch");
    // Second decode stops at loop_end=2100 -> 2100 - 1680 + 1 = 421 samples, then loops back to 100!
    const auto d2 = slot.decode_next(mem, pcm);
    require(d2.status == 0u && d2.samples == 421u && !d2.ended, "loop boundary decode mismatch");
    require(slot.position() == 100 && slot.loop_num() == 0, "loop wrap or decrement mismatch");
}

void test_streaming_resampler_continuity() {
    std::vector<std::int16_t> src(200u * 2u);
    for (std::size_t i = 0u; i < 200u; ++i) {
        src[i * 2u + 0u] = static_cast<std::int16_t>(i * 100u);
        src[i * 2u + 1u] = static_cast<std::int16_t>(-static_cast<int>(i * 50u));
    }

    ff4_runner::platform::StreamingLinearResampler single;
    std::vector<std::int16_t> out_single;
    single.process(src, 200u, true, 32000u, [&](std::int16_t l, std::int16_t r) {
        out_single.push_back(l);
        out_single.push_back(r);
    });

    ff4_runner::platform::StreamingLinearResampler chunked;
    std::vector<std::int16_t> out_chunked;
    auto emit = [&](std::int16_t l, std::int16_t r) {
        out_chunked.push_back(l);
        out_chunked.push_back(r);
    };
    chunked.process(std::span(src).subspan(0u, 73u * 2u), 73u, true, 32000u, emit);
    chunked.process(std::span(src).subspan(73u * 2u, 127u * 2u), 127u, true, 32000u, emit);

    require(out_single == out_chunked && !out_single.empty(),
            "StreamingLinearResampler chunked output diverged from single-shot");
}

void test_audio_volume_and_mute_state() {
    using namespace ff4_runner::platform;
    audio_output_set_volume(150);
    require(audio_output_volume() == 100, "audio volume should clamp to 100");
    audio_output_set_volume(-10);
    require(audio_output_volume() == 0, "audio volume should clamp to 0");
    audio_output_set_volume(75);
    require(audio_output_volume() == 75, "audio volume setter mismatch");
    audio_output_set_muted(true);
    require(audio_output_muted(), "audio mute setter mismatch");
    audio_output_set_muted(false);
    audio_output_set_fast_forward(true);
    require(audio_output_fast_forward(), "audio fast-forward setter mismatch");
    audio_output_set_fast_forward(false);
    require(!audio_output_fast_forward(), "audio fast-forward reset mismatch");
    audio_output_set_volume(100);
}

void test_sas_spu_noise_clock_and_pitch_independence() {
    psprecomp::GuestMemory mem;
    constexpr std::uint32_t kOutA = 0x08930000u;
    constexpr std::uint32_t kOutB = 0x08931000u;

    // Two SAS instances configured with identical noise clock (48) but vastly different pitch
    // (0x0400 vs 0x4000) must produce bit-identical output because PSP SPU noise ignores pitch.
    ff4_runner::audio::SasEngine sas_a;
    ff4_runner::audio::SasEngine sas_b;
    require(sas_a.init(128u, 32u, 0u, 44100u) == 0u, "sas_a init failed");
    require(sas_b.init(128u, 32u, 0u, 44100u) == 0u, "sas_b init failed");
    require(sas_a.set_voice_noise(0u, 48u) == 0u && sas_b.set_voice_noise(0u, 48u) == 0u, "set_voice_noise failed");
    require(sas_a.set_pitch(0u, 0x0400u) == 0u && sas_b.set_pitch(0u, 0x4000u) == 0u, "set_pitch failed");
    require(sas_a.key_on(0u) == 0u && sas_b.key_on(0u) == 0u, "noise key_on failed");
    require(sas_a.render(mem, kOutA, false, 0, 0) == 0u, "sas_a noise render failed");
    require(sas_b.render(mem, kOutB, false, 0, 0) == 0u, "sas_b noise render failed");

    std::size_t changes_hi = 0u;
    std::int16_t prev = 0;
    for (std::uint32_t f = 33u; f < 128u; ++f) {
        const auto a = std::bit_cast<std::int16_t>(mem.load16(kOutA + f * 4u));
        const auto b = std::bit_cast<std::int16_t>(mem.load16(kOutB + f * 4u));
        require(a == b, "PSP SAS noise output should be independent of voice pitch");
        if (f > 33u && a != prev) ++changes_hi;
        prev = a;
    }
    require(changes_hi > 10u, "high-clock SPU noise should vary across grain");

    // Low noise clock (0) has reload=0x20000, step=4 -> stays steady across a 128-frame grain.
    ff4_runner::audio::SasEngine sas_lo;
    require(sas_lo.init(128u, 32u, 0u, 44100u) == 0u, "sas_lo init failed");
    require(sas_lo.set_voice_noise(0u, 0u) == 0u && sas_lo.key_on(0u) == 0u, "low-clock noise setup failed");
    require(sas_lo.render(mem, kOutA, false, 0, 0) == 0u, "low-clock noise render failed");
    std::size_t changes_lo = 0u;
    const auto first_lo = std::bit_cast<std::int16_t>(mem.load16(kOutA + 33u * 4u));
    for (std::uint32_t f = 34u; f < 128u; ++f) {
        const auto s = std::bit_cast<std::int16_t>(mem.load16(kOutA + f * 4u));
        if (s != first_lo) ++changes_lo;
    }
    require(changes_lo <= 1u, "low-clock SPU noise should update much more slowly than high-clock");
}

void test_sas_pitch_sweep_continuity_and_last_sample() {
    psprecomp::GuestMemory mem;
    constexpr std::uint32_t kRamp = 0x08932000u;
    constexpr std::uint32_t kShort = 0x08933000u;
    constexpr std::uint32_t kOut = 0x08934000u;

    // Linearly rising PCM ramp: sweeping pitch across 0x1000 must stay monotonically non-decreasing.
    for (std::uint32_t i = 0u; i < 512u; ++i) {
        mem.store16(kRamp + i * 2u, std::bit_cast<std::uint16_t>(static_cast<std::int16_t>(i * 40u)));
    }
    ff4_runner::audio::SasEngine sas;
    require(sas.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");
    require(sas.set_voice_pcm(0u, kRamp, 512u, -1) == 0u, "set_voice_pcm ramp failed");
    require(sas.set_pitch(0u, 0x0FFCu) == 0u, "set_pitch 0x0FFC failed");
    require(sas.key_on(0u) == 0u, "ramp key_on failed");

    std::int16_t prev = -32768;
    const std::uint32_t pitches[3] = {0x0FFCu, 0x1000u, 0x1004u};
    for (int g = 0; g < 3; ++g) {
        require(sas.set_pitch(0u, pitches[g]) == 0u, "pitch sweep set_pitch failed");
        require(sas.render(mem, kOut, false, 0, 0) == 0u, "pitch sweep render failed");
        const std::uint32_t start_f = (g == 0) ? 33u : 0u;
        for (std::uint32_t f = start_f; f < 64u; ++f) {
            const auto cur = std::bit_cast<std::int16_t>(mem.load16(kOut + f * 4u));
            require(cur >= prev, "pitch sweep across 0x1000 produced backward sample discontinuity");
            prev = cur;
        }
    }

    // 2-sample PCM clip [1000, 2000] at half speed (pitch = 0x0800):
    // frame 33 = 1000 (attack reaches max at end of frame 32 -> 1000 at frame 33 after 1 step? Let's test after delay!)
    // Actually: frame 32 has env=0, emits 0 and advances phase to 0x800; frame 33 has env=max and frac=0x800 -> 1500;
    // frame 34 advances to sample 1 (2000) -> 2000; frame 35 -> 2000; frame 36 -> voice ended (0)!
    mem.store16(kShort + 0u, std::bit_cast<std::uint16_t>(std::int16_t{1000}));
    mem.store16(kShort + 2u, std::bit_cast<std::uint16_t>(std::int16_t{2000}));
    ff4_runner::audio::SasEngine sas2;
    require(sas2.init(64u, 32u, 0u, 44100u) == 0u, "sas2 init failed");
    require(sas2.set_voice_pcm(0u, kShort, 2u, -1) == 0u, "set_voice_pcm short failed");
    require(sas2.set_pitch(0u, 0x0800u) == 0u, "set_pitch 0x0800 failed");
    require(sas2.key_on(0u) == 0u, "short key_on failed");
    require(sas2.render(mem, kOut, false, 0, 0) == 0u, "short render failed");

    const auto s33 = std::bit_cast<std::int16_t>(mem.load16(kOut + 33u * 4u));
    const auto s34 = std::bit_cast<std::int16_t>(mem.load16(kOut + 34u * 4u));
    const auto s35 = std::bit_cast<std::int16_t>(mem.load16(kOut + 35u * 4u));
    const auto s36 = std::bit_cast<std::int16_t>(mem.load16(kOut + 36u * 4u));
    require(s33 == 1500 && s34 == 2000 && s35 == 2000 && s36 == 0,
            "half-speed 2-sample PCM interpolation or end-of-stream mismatch");
    require((sas2.end_flag() & 1u) != 0u, "finite 2-sample PCM voice should end after final sample");
}

void test_audio_soft_limiter_passthrough_and_headroom() {
    using ff4_runner::platform::soft_limit_s16;
    for (std::int32_t v = -28672; v <= 28672; v += 257) {
        require(soft_limit_s16(v) == v, "soft_limit_s16 must be bit-exact within [-28672, +28672]");
    }
    require(soft_limit_s16(28672) == 28672 && soft_limit_s16(-28672) == -28672,
            "soft_limit_s16 knee boundary mismatch");
    const std::int32_t p1 = soft_limit_s16(32767);
    const std::int32_t p2 = soft_limit_s16(48000);
    const std::int32_t p3 = soft_limit_s16(200000);
    require(p1 > 28672 && p1 < p2 && p2 < p3 && p3 <= 32767,
            "soft_limit_s16 must saturate smoothly and monotonically above knee");
    require(soft_limit_s16(-48000) == -p2 && soft_limit_s16(-200000) == -p3,
            "soft_limit_s16 must be odd-symmetric");
}

void test_sas_core_with_mix_soft_limiting() {
    psprecomp::GuestMemory mem;
    ff4_runner::audio::SasEngine sas;
    require(sas.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");

    constexpr std::uint32_t kPcm = 0x08940000u;
    constexpr std::uint32_t kOut = 0x08942000u;
    for (std::uint32_t i = 0u; i < 64u; ++i) {
        mem.store16(kPcm + i * 2u, static_cast<std::uint16_t>(9000));
    }
    for (std::uint32_t f = 0u; f < 64u; ++f) {
        mem.store16(kOut + f * 4u + 0u, static_cast<std::uint16_t>(16000)); // loud BGM left
        mem.store16(kOut + f * 4u + 2u, static_cast<std::uint16_t>(8000));  // sub-knee check on right when alone
    }

    // 4 full-volume voices on L (+36000) + loud BGM (+16000) = +52000 -> must soft-limit below 32767.
    for (std::uint32_t v = 0u; v < 4u; ++v) {
        require(sas.set_voice_pcm(v, kPcm, 64u, -1) == 0u, "set_voice_pcm failed");
        require(sas.set_volume(v, 0x1000, 0x0400, 0, 0) == 0u, "set_volume failed"); // R = 0.25 -> 4*2250 + 8000 = 17000
        require(sas.key_on(v) == 0u, "key_on failed");
    }

    require(sas.render(mem, kOut, true, 0x1000, 0x1000) == 0u, "CoreWithMix soft-limit render failed");

    const auto loud_l = std::bit_cast<std::int16_t>(mem.load16(kOut + 40u * 4u + 0u));
    const auto sub_r = std::bit_cast<std::int16_t>(mem.load16(kOut + 40u * 4u + 2u));
    require(loud_l > 28672 && loud_l < 32767,
            "__sceSasCoreWithMix should soft-limit peaks into (28672, 32767) instead of hard-clipping flat");
    require(sub_r == 17000, "__sceSasCoreWithMix sub-knee values must remain bit-exact");
}

void test_sas_identical_voice_setup_preserves_playback() {
    psprecomp::GuestMemory mem;
    constexpr std::uint32_t kVag = 0x08950000u;
    constexpr std::uint32_t kOutCtrl = 0x08952000u;
    constexpr std::uint32_t kOutTest = 0x08953000u;

    // 3 VAG blocks (84 samples) with pred=2 (history-dependent) and varying nibbles.
    for (std::uint32_t b = 0u; b < 3u; ++b) {
        mem.store8(kVag + b * 16u + 0u, 0x22u); // pred=2, shift=2
        mem.store8(kVag + b * 16u + 1u, (b == 2u) ? 0x01u : 0x00u);
        for (std::uint32_t i = 2u; i < 16u; ++i) {
            mem.store8(kVag + b * 16u + i, static_cast<std::uint8_t>(0x13u + b * 0x11u));
        }
    }

    ff4_runner::audio::SasEngine ctrl;
    ff4_runner::audio::SasEngine test;
    require(ctrl.init(64u, 32u, 0u, 44100u) == 0u && test.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");
    require(ctrl.set_voice_vag(0u, kVag, 48u, false) == 0u && test.set_voice_vag(0u, kVag, 48u, false) == 0u,
            "initial set_voice_vag failed");
    require(ctrl.key_on(0u) == 0u && test.key_on(0u) == 0u, "initial key_on failed");

    // Advance 1 grain so voice 0 is mid-stream after startup delay.
    require(ctrl.render(mem, kOutCtrl, false, 0, 0) == 0u && test.render(mem, kOutTest, false, 0, 0) == 0u,
            "first grain render failed");

    // Repeat identical set_voice_vag on test voice mid-playback.
    require(test.set_voice_vag(0u, kVag, 48u, false) == 0u, "identical set_voice_vag failed");

    require(ctrl.render(mem, kOutCtrl, false, 0, 0) == 0u && test.render(mem, kOutTest, false, 0, 0) == 0u,
            "second grain render failed");

    for (std::uint32_t f = 0u; f < 64u; ++f) {
        const auto cl = mem.load16(kOutCtrl + f * 4u + 0u);
        const auto tl = mem.load16(kOutTest + f * 4u + 0u);
        const auto cr = mem.load16(kOutCtrl + f * 4u + 2u);
        const auto tr = mem.load16(kOutTest + f * 4u + 2u);
        require(cl == tl && cr == tr, "identical set_voice_vag reset active playback");
    }
}

void test_sas_vag_finite_boundary_no_spurious_loop() {
    psprecomp::GuestMemory mem;
    constexpr std::uint32_t kVag = 0x08960000u;
    constexpr std::uint32_t kOut = 0x08961000u;

    // 1 block (16 bytes = 28 samples) with flags=0 (no loop-end flag), even though loop=true!
    mem.store8(kVag + 0u, 0x02u);
    mem.store8(kVag + 1u, 0x00u);
    for (std::uint32_t i = 2u; i < 16u; ++i) mem.store8(kVag + i, 0x22u);

    ff4_runner::audio::SasEngine sas;
    require(sas.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");
    require(sas.set_voice_vag(0u, kVag, 16u, true) == 0u, "set_voice_vag failed");
    require(sas.key_on(0u) == 0u, "key_on failed");

    // Grain 1: 32 frames startup delay + 28 samples -> finishes by frame 60 within grain 1 (or early grain 2).
    require(sas.render(mem, kOut, false, 0, 0) == 0u, "render failed");
    require((sas.end_flag() & 1u) != 0u, "VAG with loop=true and flags=0 should end at buffer boundary");
}

void test_audio_drc_step_curve() {
    using ff4_runner::platform::drc_step_q16;
    for (std::size_t q = 0u; q <= 12u; ++q) {
        require(drc_step_q16(q, false) == 65536u, "prebuffer DRC step must be unity");
    }
    require(drc_step_q16(0u, true) < 65536u && drc_step_q16(1u, true) < 65536u &&
                drc_step_q16(2u, true) < 65536u,
            "low queue depth (<=2) must yield step < 65536u");
    for (std::size_t q = 3u; q <= 8u; ++q) {
        require(drc_step_q16(q, true) == 65536u,
                "healthy deadband [3..8] must yield exact unity step");
    }
    require(drc_step_q16(9u, true) > 65536u && drc_step_q16(12u, true) > 65536u,
            "high queue depth (>=9) must yield step > 65536u");
}

void test_sas_abrupt_keyoff_declick_tail() {
    psprecomp::GuestMemory mem;
    constexpr std::uint32_t kPcm = 0x08970000u;
    constexpr std::uint32_t kOut = 0x08971000u;
    for (std::uint32_t i = 0u; i < 256u; ++i) {
        mem.store16(kPcm + i * 2u, std::bit_cast<std::uint16_t>(std::int16_t{16000}));
    }

    ff4_runner::audio::SasEngine sas;
    require(sas.init(64u, 32u, 0u, 44100u) == 0u, "SAS init failed");
    require(sas.set_voice_pcm(0u, kPcm, 256u, -1) == 0u, "set_voice_pcm failed");
    require(sas.key_on(0u) == 0u, "key_on failed");
    // Render 1 grain so voice 0 is sounding steadily at +16000.
    require(sas.render(mem, kOut, false, 0, 0) == 0u, "initial render failed");
    require(std::bit_cast<std::int16_t>(mem.load16(kOut + 63u * 4u)) == 16000, "voice should reach +16000");

    // Abrupt default key_off (no explicit ADSR): end_flag must still reflect ended immediately,
    // while the next grain smoothly ramps from +16000 down to 0 over 32 samples with no hard step!
    require(sas.key_off(0u) == 0u, "key_off failed");
    require((sas.end_flag() & 1u) != 0u, "abrupt key_off must mark end_flag immediately");
    require(sas.render(mem, kOut, false, 0, 0) == 0u, "post-keyoff render failed");

    std::int32_t prev = 16000;
    for (std::uint32_t f = 0u; f < 32u; ++f) {
        const auto cur = static_cast<std::int32_t>(std::bit_cast<std::int16_t>(mem.load16(kOut + f * 4u)));
        require(cur <= prev && (prev - cur) <= 600, "de-click ramp had abrupt step or non-monotonic jump");
        prev = cur;
    }
    require(std::bit_cast<std::int16_t>(mem.load16(kOut + 32u * 4u)) == 0,
            "de-click tail should reach exact silence by sample 32");
}

} // namespace

int main() {
    try {
        test_sas_pcm_pitch_and_mix();
        test_sas_vag_loop_and_keyoff();
        test_atrac3plus_riff_and_standalone_decoder();
        test_streaming_resampler_continuity();
        test_audio_volume_and_mute_state();
        test_sas_spu_noise_clock_and_pitch_independence();
        test_sas_pitch_sweep_continuity_and_last_sample();
        test_audio_soft_limiter_passthrough_and_headroom();
        test_sas_core_with_mix_soft_limiting();
        test_sas_identical_voice_setup_preserves_playback();
        test_sas_vag_finite_boundary_no_spurious_loop();
        test_audio_drc_step_curve();
        test_sas_abrupt_keyoff_declick_tail();
        std::cout << "All audio unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "AUDIO TEST FAILURE: " << ex.what() << "\n";
        return 1;
    }
}
