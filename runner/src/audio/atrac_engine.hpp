// Standalone ATRAC3 / ATRAC3+ decoder engine backed by statically linked at3_standalone
// for the standalone FF4 runner.
#pragma once

#include "psprecomp/guest_memory.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

struct ATRAC3Context;
struct ATRAC3PContext;

namespace ff4_runner::audio {

namespace atrac_error {
inline constexpr std::uint32_t kParamFail = 0x80630001u;
inline constexpr std::uint32_t kApiFail = 0x80630002u;
inline constexpr std::uint32_t kNoAtracId = 0x80630003u;
inline constexpr std::uint32_t kBadCodecType = 0x80630004u;
inline constexpr std::uint32_t kBadAtracId = 0x80630005u;
inline constexpr std::uint32_t kUnknownFormat = 0x80630006u;
inline constexpr std::uint32_t kBadCodecParam = 0x80630008u;
inline constexpr std::uint32_t kNoData = 0x80630010u;
inline constexpr std::uint32_t kSizeTooSmall = 0x80630011u;
inline constexpr std::uint32_t kBadSample = 0x80630015u;
inline constexpr std::uint32_t kNoLoopInfo = 0x80630021u;
inline constexpr std::uint32_t kAllDataDecoded = 0x80630024u;
} // namespace atrac_error

inline constexpr std::uint32_t kCodecAtrac3Plus = 0x1000u;
inline constexpr std::uint32_t kCodecAtrac3 = 0x1001u;
inline constexpr std::size_t kMaxAtracSlots = 6u;

struct AtracTrackHeader {
    std::uint32_t codec{kCodecAtrac3Plus};
    std::uint32_t channels{};
    std::uint32_t block_align{};
    std::vector<std::uint8_t> extradata;
    std::uint32_t file_size{};
    std::uint32_t data_offset{};
    std::uint32_t data_size{};
    std::uint32_t frame_samples{2048u};
    std::uint32_t leading_skip{};
    std::int32_t end_sample{};    // Inclusive last playable sample index
    std::int32_t loop_start{-1};  // Playable sample index, -1 if none
    std::int32_t loop_end{-1};    // Inclusive playable sample index
};

struct AtracDecodeResult {
    std::uint32_t status{};
    std::uint32_t samples{};
    bool ended{false};
    std::int32_t remain_frames{-1};
};

class AtracSlot {
public:
    explicit AtracSlot(std::uint32_t codec);
    ~AtracSlot();
    AtracSlot(const AtracSlot &) = delete;
    AtracSlot &operator=(const AtracSlot &) = delete;

    [[nodiscard]] std::uint32_t codec() const noexcept { return codec_; }
    [[nodiscard]] bool has_data() const noexcept { return has_data_; }
    [[nodiscard]] const AtracTrackHeader &header() const noexcept { return header_; }
    [[nodiscard]] std::int32_t position() const noexcept { return position_; }
    [[nodiscard]] std::int32_t loop_num() const noexcept { return loop_num_; }

    std::uint32_t set_data(const psprecomp::GuestMemory &memory, std::uint32_t buf_addr, std::uint32_t buf_size);
    std::uint32_t set_loop_num(std::int32_t loops) noexcept;
    [[nodiscard]] std::uint32_t next_sample_count() const noexcept;
    [[nodiscard]] std::uint32_t output_channels() const noexcept { return output_channels_; }

    AtracDecodeResult decode_next(const psprecomp::GuestMemory &memory, std::vector<std::int16_t> &out_stereo_pcm);

private:
    void free_decoder() noexcept;
    void flush_decoder() noexcept;
    bool decode_stream_frame(const psprecomp::GuestMemory &memory, std::int64_t frame_index);
    bool load_cached_frame(const psprecomp::GuestMemory &memory, std::int64_t frame_index);
    [[nodiscard]] bool is_looping() const noexcept { return header_.loop_start >= 0 && loop_num_ != 0; }

    std::uint32_t codec_{kCodecAtrac3Plus};
    bool has_data_{false};
    AtracTrackHeader header_{};
    std::uint32_t buf_addr_{};
    std::uint32_t buf_size_{};
    std::uint32_t output_channels_{2u};
    std::int32_t loop_num_{0};
    std::int32_t position_{0};

    ATRAC3Context *at3_{nullptr};
    ATRAC3PContext *at3p_{nullptr};
    alignas(32) std::array<float, 4096> left_f_{};
    alignas(32) std::array<float, 4096> right_f_{};

    std::int64_t next_frame_{0};
    std::int64_t cached_frame_{-1};
    std::vector<std::int16_t> cached_stereo_;
};

// Parse RIFF/WAVE header bytes for ATRAC3 or ATRAC3+. Exposed for unit testing.
std::optional<std::uint32_t> parse_atrac_riff_header(const std::uint8_t *data, std::size_t size,
                                                     AtracTrackHeader &out);

} // namespace ff4_runner::audio
