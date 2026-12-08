// Software PSP SAS (Sound Architecture System) 32-voice mixer for the standalone FF4 runner.
// Reuses FF4's verified Q30 SasEnvelope (scripts/sas-envelope.hpp) alongside VAG ADPCM,
// raw PCM, noise voices, linear pitch resampling, and __sceSasCore / __sceSasCoreWithMix.
#pragma once

#include "psprecomp/guest_memory.hpp"
#include "sas-envelope.hpp"

#include <array>
#include <cstdint>

namespace ff4_runner::audio {

inline constexpr std::uint32_t kSasMaxVoices = 32u;
inline constexpr std::uint32_t kSasPitchUnity = 0x1000u;
inline constexpr std::uint32_t kSasPitchMax = 0x4000u;

namespace sas_error {
inline constexpr std::uint32_t kInvalidGrain = 0x80420001u;
inline constexpr std::uint32_t kInvalidMaxVoices = 0x80420002u;
inline constexpr std::uint32_t kInvalidOutputMode = 0x80420003u;
inline constexpr std::uint32_t kInvalidSampleRate = 0x80420004u;
inline constexpr std::uint32_t kBadAddress = 0x80420005u;
inline constexpr std::uint32_t kInvalidVoice = 0x80420010u;
inline constexpr std::uint32_t kInvalidNoiseClock = 0x80420011u;
inline constexpr std::uint32_t kInvalidPitch = 0x80420012u;
inline constexpr std::uint32_t kInvalidAdsrMode = 0x80420013u;
inline constexpr std::uint32_t kInvalidParam = 0x80420014u;
inline constexpr std::uint32_t kInvalidLoop = 0x80420015u;
inline constexpr std::uint32_t kInvalidKeyState = 0x80420016u;
inline constexpr std::uint32_t kInvalidVolume = 0x80420018u;
inline constexpr std::uint32_t kInvalidAdsrRate = 0x80420019u;
inline constexpr std::uint32_t kInvalidPcmSize = 0x8042001Au;
inline constexpr std::uint32_t kNotInit = 0x80420100u;
} // namespace sas_error

class SasEngine {
public:
    enum class SourceKind : std::uint8_t { None, Vag, Pcm, Noise };

    struct Voice {
        SourceKind kind{SourceKind::None};
        std::uint32_t address{};
        std::uint32_t size{};       // VAG bytes or PCM sample count
        std::int32_t loop_start{-1};
        bool vag_loop{false};
        std::uint32_t noise_clock{};
        std::uint32_t noise_lfsr{0x4ACEu}; // Non-degenerate PS1/PSP SPU LFSR seed
        std::int32_t noise_timer{};

        std::uint32_t pitch{kSasPitchUnity};
        std::int32_t vol_left{0x1000};
        std::int32_t vol_right{0x1000};
        std::int32_t send_left{0};
        std::int32_t send_right{0};

        ff4::SasEnvelope envelope;
        bool envelope_explicit{false};

        bool playing{false};
        bool keyed{false};
        bool paused{false};

        // Streaming decoder / resampler state
        std::uint32_t block_offset{};
        std::uint32_t loop_offset{};
        std::uint32_t pcm_cursor{};
        std::int32_t vag_index{28};
        std::int32_t vag_hist1{};
        std::int32_t vag_hist2{};
        std::array<std::int16_t, 28> vag_decoded{};
        bool vag_pending_loop{false};
        bool vag_end_after_block{false};
        bool source_ended{false};
        bool next_ended{false};

        std::uint32_t phase{}; // Q12 fractional position between prev_sample and curr_sample
        std::int16_t prev_sample{};
        std::int16_t curr_sample{};
        bool primed{false};

        // Short (~0.72 ms) de-click fade-out tail armed only when an actively sounding voice
        // is abruptly cut, cleared, or restarted mid-waveform.
        std::int32_t last_dry_l{0};
        std::int32_t last_dry_r{0};
        std::int32_t declick_l{0};
        std::int32_t declick_r{0};
        std::uint32_t declick_rem{0u};
    };

    struct ReverbState {
        std::int32_t type{-1};
        std::uint32_t delay{};
        std::uint32_t feedback{};
        std::int32_t left{};
        std::int32_t right{};
        bool dry_on{true};
        bool wet_on{false};
    };

    SasEngine();

    std::uint32_t init(std::uint32_t grain, std::uint32_t max_voices, std::uint32_t output_mode,
                       std::uint32_t sample_rate);

    [[nodiscard]] std::uint32_t grain() const noexcept { return grain_; }
    [[nodiscard]] std::uint32_t output_mode() const noexcept { return output_mode_; }
    std::uint32_t set_grain(std::uint32_t grain) noexcept;
    std::uint32_t set_output_mode(std::uint32_t mode) noexcept;

    std::uint32_t set_voice_vag(std::uint32_t voice, std::uint32_t addr, std::uint32_t bytes, bool loop);
    std::uint32_t set_voice_pcm(std::uint32_t voice, std::uint32_t addr, std::uint32_t samples,
                                std::int32_t loop_start);
    std::uint32_t set_voice_noise(std::uint32_t voice, std::uint32_t clock);

    std::uint32_t set_pitch(std::uint32_t voice, std::uint32_t pitch);
    std::uint32_t set_volume(std::uint32_t voice, std::int32_t l, std::int32_t r, std::int32_t sl,
                             std::int32_t sr);
    std::uint32_t set_simple_adsr(std::uint32_t voice, std::uint32_t adsr1, std::uint32_t adsr2);
    std::uint32_t set_adsr_rates(std::uint32_t voice, std::uint32_t flags, std::uint32_t a, std::uint32_t d,
                                 std::uint32_t s, std::uint32_t r);
    std::uint32_t set_adsr_modes(std::uint32_t voice, std::uint32_t flags, std::uint32_t a, std::uint32_t d,
                                 std::uint32_t s, std::uint32_t r);
    std::uint32_t set_sustain_level(std::uint32_t voice, std::uint32_t level);

    std::uint32_t key_on(std::uint32_t voice);
    std::uint32_t key_off(std::uint32_t voice);
    std::uint32_t set_pause(std::uint32_t voice_bits, bool pause);

    [[nodiscard]] std::uint32_t end_flag() const noexcept;
    [[nodiscard]] std::uint32_t pause_flag() const noexcept;
    [[nodiscard]] std::uint32_t envelope_height(std::uint32_t voice) const noexcept;

    void set_reverb_type(std::int32_t type) noexcept { reverb_.type = type; }
    void set_reverb_param(std::uint32_t delay, std::uint32_t feedback) noexcept {
        reverb_.delay = delay;
        reverb_.feedback = feedback;
    }
    void set_reverb_evol(std::int32_t left, std::int32_t right) noexcept {
        reverb_.left = left;
        reverb_.right = right;
    }
    void set_reverb_von(bool dry, bool wet) noexcept {
        reverb_.dry_on = dry;
        reverb_.wet_on = wet;
    }

    // Render one grain into guest memory. When mix_input is true (__sceSasCoreWithMix),
    // scales existing samples in out_addr by (in_lvol, in_rvol) >> 12 and adds voices.
    std::uint32_t render(psprecomp::GuestMemory &memory, std::uint32_t out_addr, bool mix_input,
                         std::int32_t in_lvol, std::int32_t in_rvol);

private:
    static ff4::SasEnvelope::Parameters default_envelope_params() noexcept;
    void decode_vag_block(const psprecomp::GuestMemory &memory, Voice &v);
    bool fetch_next_source_sample(const psprecomp::GuestMemory &memory, Voice &v, std::int16_t &out);
    static std::int16_t step_noise_sample(Voice &v) noexcept;
    void finish_voice(Voice &v) noexcept;

    std::uint32_t grain_{256u};
    std::uint32_t max_voices_{kSasMaxVoices};
    std::uint32_t output_mode_{0u};
    std::array<Voice, kSasMaxVoices> voices_{};
    ReverbState reverb_{};
};

} // namespace ff4_runner::audio
