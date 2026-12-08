// Fast pixel-art-preserving Sharp Bilinear (and Nearest/Linear) BGRA software scaler
// with precomputed separable X/Y lookup tables.
// Used as the automatic software fallback for DisplayWindow and verified by unit tests.
#pragma once

#include "platform/host_options.hpp"

#include <cstdint>
#include <vector>

namespace ff4_runner::platform {

struct ScaleAxisTap {
    std::uint16_t i0{0u};
    std::uint16_t i1{0u};
    std::uint16_t weight{0u}; // 0..256 (0 => exact i0, 256 => exact i1)
};

// Computes separable axis lookup table for `src_len` -> `dst_len`.
void build_scale_axis_lut(std::uint32_t src_len, std::uint32_t dst_len, ScaleFilter filter,
                          std::vector<ScaleAxisTap> &out_lut);

class SharpBilinearScaler {
public:
    // Scales top-down 32-bit BGRA/RGBA pixels (0xXXRRGGBB or 0xAABBGGRR; preserves byte lanes
    // channel-independently) from (src_w, src_h) into (dst_w, dst_h) with stride `dst_stride_px`.
    void scale(const std::uint32_t *src, std::uint32_t src_w, std::uint32_t src_h,
               std::uint32_t *dst, std::uint32_t dst_w, std::uint32_t dst_h,
               std::uint32_t dst_stride_px, ScaleFilter filter);

private:
    std::uint32_t cached_sw_{0u};
    std::uint32_t cached_sh_{0u};
    std::uint32_t cached_dw_{0u};
    std::uint32_t cached_dh_{0u};
    ScaleFilter cached_filter_{ScaleFilter::SharpBilinear};
    std::vector<ScaleAxisTap> lut_x_;
    std::vector<ScaleAxisTap> lut_y_;
    std::vector<std::uint32_t> horiz_buf_; // src_h * dst_w intermediate rows
};

} // namespace ff4_runner::platform
