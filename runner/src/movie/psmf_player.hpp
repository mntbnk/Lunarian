// PSP scePsmfPlayer media engine: streaming PSMF demux + Media Foundation H.264 video
// + statically linked at3_standalone ATRAC3+ audio + 90 kHz PTS clock.
#pragma once

#include "movie/h264_decoder.hpp"
#include "movie/psmf_demuxer.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <span>
#include <vector>

struct ATRAC3PContext;

namespace ff4_runner::movie {

namespace psmf_status {
inline constexpr std::uint32_t kNone = 0x000u;
inline constexpr std::uint32_t kInit = 0x001u;
inline constexpr std::uint32_t kStandby = 0x002u;
inline constexpr std::uint32_t kPlaying = 0x004u;
inline constexpr std::uint32_t kError = 0x100u;
inline constexpr std::uint32_t kPlayingFinished = 0x200u;
} // namespace psmf_status

namespace psmf_error {
inline constexpr std::uint32_t kInvalidParam = 0x80616002u;
inline constexpr std::uint32_t kNoMoreData = 0x8061600Cu;
} // namespace psmf_error

struct PsmfPlayerStats {
    std::uint64_t movies_opened{};
    std::uint64_t video_frames{};
    std::uint64_t audio_frames{};
};

class PsmfPlayer {
public:
    // Reads up to `out.size()` bytes from file offset `file_offset`. Returns bytes read.
    using ReadFn = std::function<std::size_t(std::uint64_t file_offset, std::span<std::uint8_t> out)>;

    PsmfPlayer();
    ~PsmfPlayer();
    PsmfPlayer(const PsmfPlayer &) = delete;
    PsmfPlayer &operator=(const PsmfPlayer &) = delete;

    void create();
    void destroy();

    // config_mode: 0=loop (0=loop, 1=no-loop), 1=pixel_type (0=5650, 1=5551, 2=4444, 3=8888)
    bool configure(std::uint32_t mode, std::uint32_t attr) noexcept;

    bool set_psmf(ReadFn reader, std::uint64_t total_size);
    void release_psmf();

    bool start(std::uint64_t now_us, std::uint32_t init_pts = 0u);
    void stop();
    void update(std::uint64_t now_us);

    [[nodiscard]] std::uint32_t status() const noexcept { return status_; }
    [[nodiscard]] const PsmfHeader &header() const noexcept { return header_; }
    [[nodiscard]] std::uint32_t current_pts() const noexcept { return static_cast<std::uint32_t>(current_pts_); }
    [[nodiscard]] std::uint32_t pixel_mode() const noexcept { return pixel_mode_; }
    [[nodiscard]] bool looping() const noexcept { return loop_mode_ == 0u; }

    // Writes next ready video frame into `dst` (pixel_mode, dst_stride_px, up to 272 rows).
    // Returns true if a frame was delivered, false when waiting (kNoMoreData).
    bool get_video_data(std::uint8_t *dst, std::uint32_t dst_stride_px, std::uint32_t &out_pts);

    // Writes next 2048 stereo 16-bit PCM frames (8192 bytes) into `dst_pcm`.
    bool get_audio_data(std::int16_t *dst_pcm);

    [[nodiscard]] std::uint64_t video_frames_delivered() const noexcept { return video_frames_delivered_; }
    [[nodiscard]] std::uint64_t audio_frames_delivered() const noexcept { return audio_frames_delivered_; }

private:
    struct DecodedAudio {
        std::int64_t pts{};
        std::array<std::int16_t, kAtracFrameSamples * 2u> pcm{};
    };

    void reset_stream_state();
    void free_audio_decoder() noexcept;
    void pump_demux_and_decode();
    void decode_audio_unit(const AccessUnit &au);

    std::uint32_t status_{psmf_status::kNone};
    std::uint32_t loop_mode_{1u};  // 1 = no loop (PSP default for cutscenes)
    std::uint32_t pixel_mode_{3u}; // 3 = RGBA8888

    ReadFn reader_;
    std::uint64_t file_size_{};
    PsmfHeader header_{};

    std::uint64_t stream_pos_{};
    std::uint64_t stream_end_{};
    bool eof_reached_{false};
    bool drained_{false};

    std::uint64_t play_start_us_{};
    std::int64_t play_base_pts_{};
    std::int64_t current_pts_{};

    PsmfDemuxer demuxer_;
    H264Decoder h264_;
    ATRAC3PContext *at3p_{nullptr};
    int at3p_block_align_{};
    alignas(32) std::array<float, 4096> at3p_left_{};
    alignas(32) std::array<float, 4096> at3p_right_{};

    std::deque<DecodedPicture> video_queue_;
    std::deque<DecodedAudio> audio_queue_;
    std::int64_t synthetic_video_pts_{};
    std::uint64_t video_frames_delivered_{};
    std::uint64_t audio_frames_delivered_{};
};

} // namespace ff4_runner::movie
