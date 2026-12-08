// Unit tests for PSMF demuxer, NV12->PSP pixel conversion, and PsmfPlayer state machine.
#include "movie/h264_decoder.hpp"
#include "movie/psmf_demuxer.hpp"
#include "movie/psmf_player.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

void put_be16(std::uint8_t *p, std::uint16_t v) {
    p[0] = static_cast<std::uint8_t>(v >> 8u);
    p[1] = static_cast<std::uint8_t>(v & 0xFFu);
}

void put_be32(std::uint8_t *p, std::uint32_t v) {
    p[0] = static_cast<std::uint8_t>(v >> 24u);
    p[1] = static_cast<std::uint8_t>((v >> 16u) & 0xFFu);
    p[2] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
    p[3] = static_cast<std::uint8_t>(v & 0xFFu);
}

void put_ts6(std::uint8_t *p, std::uint64_t ts) {
    p[0] = static_cast<std::uint8_t>((ts >> 36u) & 0xFFu);
    p[1] = static_cast<std::uint8_t>((ts >> 32u) & 0xFFu);
    p[2] = static_cast<std::uint8_t>((ts >> 24u) & 0xFFu);
    p[3] = static_cast<std::uint8_t>((ts >> 16u) & 0xFFu);
    p[4] = static_cast<std::uint8_t>((ts >> 8u) & 0xFFu);
    p[5] = static_cast<std::uint8_t>(ts & 0xFFu);
}

void put_pes_pts(std::uint8_t *p, std::uint64_t pts) {
    p[0] = static_cast<std::uint8_t>(0x21u | (((pts >> 30u) & 7u) << 1u));
    p[1] = static_cast<std::uint8_t>((pts >> 22u) & 0xFFu);
    p[2] = static_cast<std::uint8_t>(0x01u | (((pts >> 15u) & 0x7Fu) << 1u));
    p[3] = static_cast<std::uint8_t>((pts >> 7u) & 0xFFu);
    p[4] = static_cast<std::uint8_t>(0x01u | ((pts & 0x7Fu) << 1u));
}

std::vector<std::uint8_t> make_synthetic_psmf(std::uint64_t first_pts, std::uint64_t last_pts) {
    // 0x800 header + 1 MPEG-PS pack (0x800 bytes)
    std::vector<std::uint8_t> file(0x1000u, 0u);
    std::memcpy(file.data(), "PSMF0015", 8u);
    put_be32(file.data() + 0x08u, 0x800u);
    put_be32(file.data() + 0x0Cu, 0x800u);
    put_ts6(file.data() + 0x54u, first_pts);
    put_ts6(file.data() + 0x5Au, last_pts);

    std::uint8_t *pack = file.data() + 0x800u;
    // MPEG-2 pack start code (14 bytes, 0 stuffing)
    pack[0] = 0x00u; pack[1] = 0x00u; pack[2] = 0x01u; pack[3] = 0xBAu;
    pack[13] = 0xF8u; // stuffing length = 0

    // Video PES packet (stream 0xE0) containing 2 AUD-delimited access units
    const std::uint8_t vid_payload[] = {
        0x00u, 0x00u, 0x00u, 0x01u, 0x09u, 0x10u, 0xAAu, 0xBBu,
        0x00u, 0x00u, 0x00u, 0x01u, 0x09u, 0x30u, 0xCCu, 0xDDu,
    };
    std::size_t off = 14u;
    pack[off + 0u] = 0x00u; pack[off + 1u] = 0x00u; pack[off + 2u] = 0x01u; pack[off + 3u] = 0xE0u;
    put_be16(pack + off + 4u, static_cast<std::uint16_t>(8u + sizeof(vid_payload)));
    pack[off + 6u] = 0x80u;
    pack[off + 7u] = 0x80u; // PTS present
    pack[off + 8u] = 5u;
    put_pes_pts(pack + off + 9u, first_pts);
    std::memcpy(pack + off + 14u, vid_payload, sizeof(vid_payload));
    off += 14u + sizeof(vid_payload);

    // Private stream 1 (0xBD) carrying one 16-byte ATRAC3+ frame (8-byte 0x0FD0 header + 8 bytes body)
    // ((params & 0x3FF) + 1) * 8 = 8 -> params low bits = 0, channels = 2 (2<<10 = 0x0800)
    const std::uint8_t aud_payload[] = {
        0x00u, 0x00u, 0x00u, 0x00u, // 4-byte sub-stream header (substream 0)
        0x0Fu, 0xD0u, 0x08u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // 8-byte ATRAC3+ frame header
        0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u, 0x77u, 0x88u, // 8-byte frame payload
    };
    pack[off + 0u] = 0x00u; pack[off + 1u] = 0x00u; pack[off + 2u] = 0x01u; pack[off + 3u] = 0xBDu;
    put_be16(pack + off + 4u, static_cast<std::uint16_t>(8u + sizeof(aud_payload)));
    pack[off + 6u] = 0x80u;
    pack[off + 7u] = 0x80u;
    pack[off + 8u] = 5u;
    put_pes_pts(pack + off + 9u, first_pts);
    std::memcpy(pack + off + 14u, aud_payload, sizeof(aud_payload));

    return file;
}

void test_header_and_demuxer() {
    const auto psmf = make_synthetic_psmf(90000u, 96006u);
    ff4_runner::movie::PsmfHeader hdr{};
    require(ff4_runner::movie::parse_psmf_header(psmf, hdr), "parse_psmf_header failed");
    require(hdr.stream_offset == 0x800u && hdr.stream_size == 0x800u, "header stream offset/size mismatch");
    require(hdr.first_pts == 90000 && hdr.last_pts == 96006 && hdr.version == 3u, "header pts/version mismatch");

    ff4_runner::movie::PsmfDemuxer demux;
    require(demux.push_pack(std::span<const std::uint8_t>(psmf).subspan(0x800u, 0x800u)), "push_pack failed");
    demux.end_of_stream();

    const auto v1 = demux.pop_video();
    const auto v2 = demux.pop_video();
    require(v1 && v2 && !demux.pop_video(), "expected exactly 2 video access units");
    require(v1->pts == 90000 && v2->pts == 90000 + ff4_runner::movie::kVideoFrameTicks, "video PTS mismatch");
    require(v1->data.size() == 8u && v2->data.size() == 8u, "video AU payload split mismatch");

    const auto a1 = demux.pop_audio();
    require(a1 && !demux.pop_audio(), "expected 1 audio access unit");
    require(a1->pts == 90000 && a1->data.size() == 8u && demux.audio_channels() == 2u, "audio AU mismatch");
}

void test_nv12_conversion() {
    ff4_runner::movie::DecodedPicture pic{};
    pic.width = 2u;
    pic.height = 2u;
    pic.stride = 2u;
    // BT.601 pure white: Y=235, U=128, V=128
    pic.nv12 = {235u, 235u, 235u, 235u, 128u, 128u};

    std::array<std::uint8_t, 16u> dst8888{};
    require(ff4_runner::movie::convert_nv12_to_psp(pic, dst8888.data(), 2u, 2u, 3u), "NV12->8888 failed");
    require(dst8888[0] == 255u && dst8888[1] == 255u && dst8888[2] == 255u && dst8888[3] == 255u,
            "NV12->8888 white mismatch");

    std::array<std::uint16_t, 4u> dst5650{};
    require(ff4_runner::movie::convert_nv12_to_psp(pic, reinterpret_cast<std::uint8_t *>(dst5650.data()), 2u, 2u, 0u),
            "NV12->5650 failed");
    require(dst5650[0] == 0xFFFFu, "NV12->5650 white mismatch");

    std::array<std::uint16_t, 4u> dst5551{};
    require(ff4_runner::movie::convert_nv12_to_psp(pic, reinterpret_cast<std::uint8_t *>(dst5551.data()), 2u, 2u, 1u),
            "NV12->5551 failed");
    require(dst5551[0] == 0xFFFFu, "NV12->5551 white mismatch");

    std::array<std::uint16_t, 4u> dst4444{};
    require(ff4_runner::movie::convert_nv12_to_psp(pic, reinterpret_cast<std::uint8_t *>(dst4444.data()), 2u, 2u, 2u),
            "NV12->4444 failed");
    require(dst4444[0] == 0xFFFFu, "NV12->4444 white mismatch");
}

void test_player_lifecycle_and_eof() {
    const auto psmf = make_synthetic_psmf(90000u, 96006u);
    auto reader = [&psmf](std::uint64_t off, std::span<std::uint8_t> out) -> std::size_t {
        if (off >= psmf.size()) return 0u;
        const std::size_t n = std::min<std::size_t>(out.size(), psmf.size() - static_cast<std::size_t>(off));
        std::memcpy(out.data(), psmf.data() + off, n);
        return n;
    };

    ff4_runner::movie::PsmfPlayer player;
    require(player.status() == ff4_runner::movie::psmf_status::kNone, "initial status not NONE");

    player.create();
    require(player.status() == ff4_runner::movie::psmf_status::kInit, "create status not INIT");
    require(player.configure(0u, 1u) && !player.looping(), "loop config failed");
    require(player.configure(1u, 3u) && player.pixel_mode() == 3u, "pixel_mode config failed");

    require(player.set_psmf(reader, psmf.size()), "set_psmf failed");
    require(player.status() == ff4_runner::movie::psmf_status::kStandby, "set_psmf status not STANDBY");

    require(player.start(1'000'000u, 0u), "start failed");
    require(player.status() == ff4_runner::movie::psmf_status::kPlaying, "start status not PLAYING");

    // Advance past last_pts (6006 ticks ≈ 66.7ms -> advance 200ms) -> must transition to PLAYING_FINISHED
    player.update(1'200'000u);
    require(player.status() == ff4_runner::movie::psmf_status::kPlayingFinished,
            "EOF did not transition to PLAYING_FINISHED");

    // Stop transitions cleanly back to STANDBY; release transitions to INIT; destroy to NONE
    player.stop();
    require(player.status() == ff4_runner::movie::psmf_status::kStandby, "stop status not STANDBY");
    player.release_psmf();
    require(player.status() == ff4_runner::movie::psmf_status::kInit, "release status not INIT");
    player.destroy();
    require(player.status() == ff4_runner::movie::psmf_status::kNone, "destroy status not NONE");
}

void test_psmf_video_burst_does_not_starve_audio() {
    // Construct a 7-pack PSMF where packs 0..5 contain ONLY video (filling video_queue_ past 4 frames)
    // and pack 6 carries an ATRAC3+ audio packet. get_audio_data() MUST demux through the video burst
    // instead of starving audio when video_queue_.size() >= 4.
    constexpr std::size_t kPacks = 7u;
    std::vector<std::uint8_t> file(0x800u * (1u + kPacks), 0u);
    std::memcpy(file.data(), "PSMF0015", 8u);
    put_be32(file.data() + 0x08u, 0x800u);
    put_be32(file.data() + 0x0Cu, static_cast<std::uint32_t>(0x800u * kPacks));
    put_ts6(file.data() + 0x54u, 90000u);
    put_ts6(file.data() + 0x5Au, 270000u);

    const std::uint8_t vid_payload[] = {
        0x00u, 0x00u, 0x00u, 0x01u, 0x09u, 0x10u, 0xAAu, 0xBBu,
        0x00u, 0x00u, 0x00u, 0x01u, 0x09u, 0x30u, 0xCCu, 0xDDu,
    };
    for (std::size_t p = 0u; p < 6u; ++p) {
        std::uint8_t *pack = file.data() + 0x800u * (1u + p);
        pack[0] = 0x00u; pack[1] = 0x00u; pack[2] = 0x01u; pack[3] = 0xBAu;
        pack[13] = 0xF8u;
        std::size_t off = 14u;
        pack[off + 0u] = 0x00u; pack[off + 1u] = 0x00u; pack[off + 2u] = 0x01u; pack[off + 3u] = 0xE0u;
        put_be16(pack + off + 4u, static_cast<std::uint16_t>(8u + sizeof(vid_payload)));
        pack[off + 6u] = 0x80u;
        pack[off + 7u] = 0x80u;
        pack[off + 8u] = 5u;
        put_pes_pts(pack + off + 9u, 90000u + p * 6006u);
        std::memcpy(pack + off + 14u, vid_payload, sizeof(vid_payload));
    }
    // Pack 6: audio packet
    {
        std::uint8_t *pack = file.data() + 0x800u * 7u;
        pack[0] = 0x00u; pack[1] = 0x00u; pack[2] = 0x01u; pack[3] = 0xBAu;
        pack[13] = 0xF8u;
        const std::uint8_t aud_payload[] = {
            0x00u, 0x00u, 0x00u, 0x00u,
            0x0Fu, 0xD0u, 0x08u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u, 0x77u, 0x88u,
        };
        std::size_t off = 14u;
        pack[off + 0u] = 0x00u; pack[off + 1u] = 0x00u; pack[off + 2u] = 0x01u; pack[off + 3u] = 0xBDu;
        put_be16(pack + off + 4u, static_cast<std::uint16_t>(8u + sizeof(aud_payload)));
        pack[off + 6u] = 0x80u;
        pack[off + 7u] = 0x80u;
        pack[off + 8u] = 5u;
        put_pes_pts(pack + off + 9u, 90000u);
        std::memcpy(pack + off + 14u, aud_payload, sizeof(aud_payload));
    }

    auto reader = [&file](std::uint64_t off, std::span<std::uint8_t> out) -> std::size_t {
        if (off >= file.size()) return 0u;
        const std::size_t n = std::min<std::size_t>(out.size(), file.size() - static_cast<std::size_t>(off));
        std::memcpy(out.data(), file.data() + off, n);
        return n;
    };

    ff4_runner::movie::PsmfPlayer player;
    player.create();
    require(player.set_psmf(reader, file.size()), "burst set_psmf failed");
    require(player.start(0u, 0u), "burst start failed");

    std::array<std::int16_t, ff4_runner::movie::kAtracFrameSamples * 2u> pcm{};
    require(player.get_audio_data(pcm.data()), "video burst starved audio_queue_");
    require(player.audio_frames_delivered() == 1u, "expected 1 delivered audio frame");

    // Restarting the player must cleanly reset delivered counters
    player.stop();
    require(player.audio_frames_delivered() == 0u && player.video_frames_delivered() == 0u,
            "stop/reset_stream_state did not reset delivered frame counters");
}

} // namespace

int main() {
    try {
        test_header_and_demuxer();
        test_nv12_conversion();
        test_player_lifecycle_and_eof();
        test_psmf_video_burst_does_not_starve_audio();
        std::cout << "All PSMF movie unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "PSMF TEST FAILURE: " << ex.what() << "\n";
        return 1;
    }
}
