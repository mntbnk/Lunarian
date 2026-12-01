// Zero-dependency Windows Media Foundation H.264 decoder for PSP PSMF movies.
// Uses built-in Windows mfplat.dll + msmpeg2vdec.dll and converts BT.601 NV12
// output frames into PSP pixel formats (5650/5551/4444/8888).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ff4_runner::movie {

struct DecodedPicture {
    std::int64_t pts{};
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t stride{};
    std::vector<std::uint8_t> nv12; // Y plane (stride * height) + interleaved UV plane (stride * height / 2)
};

// Convert BT.601 limited-range NV12 picture into PSP framebuffer pixel format:
// pixel_mode: 0=RGBA5650, 1=RGBA5551, 2=RGBA4444, 3=RGBA8888.
bool convert_nv12_to_psp(const DecodedPicture &pic, std::uint8_t *dst, std::uint32_t dst_stride_px,
                         std::uint32_t max_height, std::uint32_t pixel_mode) noexcept;

class H264Decoder {
public:
    H264Decoder();
    ~H264Decoder();
    H264Decoder(const H264Decoder &) = delete;
    H264Decoder &operator=(const H264Decoder &) = delete;

    bool open();
    void close() noexcept;
    [[nodiscard]] bool available() const noexcept;

    // Submit one Annex-B H.264 access unit (splits NAL units internally for MF MFT)
    // and collect any decoded NV12 pictures produced.
    void decode_access_unit(std::span<const std::uint8_t> annexb, std::int64_t pts,
                            std::vector<DecodedPicture> &out_frames);

    // Flush remaining buffered frames at end-of-stream.
    void drain(std::vector<DecodedPicture> &out_frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ff4_runner::movie
