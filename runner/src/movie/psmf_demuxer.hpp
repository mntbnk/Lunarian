// MPEG-PS / PSMF movie header parser and elementary-stream demuxer.
//
// Portions adapted from external/yakumo/profiles/mhp3rd/host/movie/psmf_demuxer.{hpp,cpp}
// (MIT License).
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace ff4_runner::movie {

inline constexpr std::size_t kPackSize = 2048u;
inline constexpr std::int64_t kVideoFrameTicks = 3003; // 90 kHz / 29.97 fps
inline constexpr std::size_t kAtracFrameHeader = 8u;
inline constexpr std::size_t kAtracFrameSamples = 2048u;

struct PsmfHeader {
    std::uint32_t stream_offset{};
    std::uint32_t stream_size{};
    std::int64_t first_pts{};
    std::int64_t last_pts{};
    std::uint32_t version{};
};

[[nodiscard]] bool parse_psmf_header(std::span<const std::uint8_t> bytes, PsmfHeader &out) noexcept;

struct AccessUnit {
    std::vector<std::uint8_t> data;
    std::int64_t pts{-1};
    std::int64_t dts{-1};
};

class PsmfDemuxer {
public:
    void reset();

    bool push_pack(std::span<const std::uint8_t> pack);
    void end_of_stream();

    [[nodiscard]] std::optional<AccessUnit> pop_video();
    [[nodiscard]] std::optional<AccessUnit> pop_audio();
    [[nodiscard]] bool video_ready() const noexcept { return !video_units_.empty(); }
    [[nodiscard]] bool audio_ready() const noexcept { return !audio_units_.empty(); }
    [[nodiscard]] std::size_t audio_frame_size() const noexcept { return audio_frame_size_; }
    [[nodiscard]] unsigned audio_channels() const noexcept { return audio_channels_; }

private:
    struct Stamp {
        std::size_t offset{};
        std::int64_t pts{-1};
        std::int64_t dts{-1};
    };

    void add_video(std::span<const std::uint8_t> payload, std::int64_t pts, std::int64_t dts);
    void add_audio(std::span<const std::uint8_t> payload, std::int64_t pts);
    void split_video();
    void split_audio();

    std::vector<std::uint8_t> video_;
    std::size_t video_scanned_{};
    std::vector<std::size_t> video_starts_;
    std::deque<Stamp> video_stamps_;
    std::deque<AccessUnit> video_units_;
    std::int64_t last_video_pts_{-1};
    std::int64_t last_video_dts_{-1};
    bool ended_{false};

    std::vector<std::uint8_t> audio_;
    std::deque<Stamp> audio_stamps_;
    std::deque<AccessUnit> audio_units_;
    std::int64_t last_audio_pts_{-1};
    std::size_t audio_frame_size_{};
    unsigned audio_channels_{};
};

} // namespace ff4_runner::movie
