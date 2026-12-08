// Fast pixel-art-preserving Sharp Bilinear (and Nearest/Linear) software scaler.
#include "platform/sharp_scaler.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ff4_runner::platform {
namespace {

// Fast SWAR fixed-point blend of two 32-bit packed 8-bit-per-channel pixels.
// `w` is in [0..256]: 0 returns a, 256 returns b. Preserves RGB/BGR byte layout identically.
inline std::uint32_t blend_u32_256(std::uint32_t a, std::uint32_t b, std::uint32_t w) noexcept {
    const std::uint32_t inv = 256u - w;
    const std::uint32_t rb = (((a & 0x00FF00FFu) * inv + (b & 0x00FF00FFu) * w + 0x00800080u) >> 8u) & 0x00FF00FFu;
    const std::uint32_t g = (((a & 0x0000FF00u) * inv + (b & 0x0000FF00u) * w + 0x00008000u) >> 8u) & 0x0000FF00u;
    return rb | g | 0xFF000000u;
}

} // namespace

void build_scale_axis_lut(std::uint32_t src_len, std::uint32_t dst_len, ScaleFilter filter,
                          std::vector<ScaleAxisTap> &out_lut) {
    out_lut.resize(dst_len);
    if (src_len == 0u || dst_len == 0u) return;

    const double scale = static_cast<double>(dst_len) / static_cast<double>(src_len);
    const std::int32_t max_idx = static_cast<std::int32_t>(src_len - 1u);

    if (filter == ScaleFilter::Nearest) {
        for (std::uint32_t d = 0u; d < dst_len; ++d) {
            const std::uint32_t s = static_cast<std::uint32_t>(
                (static_cast<std::uint64_t>(d) * src_len) / dst_len);
            const std::uint16_t clamped = static_cast<std::uint16_t>(std::min<std::uint32_t>(s, src_len - 1u));
            out_lut[d] = ScaleAxisTap{clamped, clamped, 0u};
        }
        return;
    }

    for (std::uint32_t d = 0u; d < dst_len; ++d) {
        // Texel-center mapping: output center (d + 0.5) maps to source texel center coordinate u.
        const double u = (static_cast<double>(d) + 0.5) / scale - 0.5;
        const double fl = std::floor(u);
        const std::int32_t i0_raw = static_cast<std::int32_t>(fl);
        const double frac = u - fl; // [0, 1)

        double t = frac;
        if (filter == ScaleFilter::SharpBilinear && scale > 1.0) {
            // Analytic sharp-bilinear / pixellate AA:
            // Texel interiors stay pure (weight 0 or 1), while only the 1-destination-pixel
            // boundary band straddling two source texels blends linearly.
            // At exact integer scales (2x, 3x, 4x), every pixel maps to exact 0 or 1.
            t = std::clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
        }

        const std::uint16_t i0 = static_cast<std::uint16_t>(std::clamp(i0_raw, 0, max_idx));
        const std::uint16_t i1 = static_cast<std::uint16_t>(std::clamp(i0_raw + 1, 0, max_idx));
        std::uint16_t w = static_cast<std::uint16_t>(std::lround(t * 256.0));
        if (w >= 256u) {
            out_lut[d] = ScaleAxisTap{i1, i1, 0u};
        } else if (w == 0u || i0 == i1) {
            out_lut[d] = ScaleAxisTap{i0, i0, 0u};
        } else {
            out_lut[d] = ScaleAxisTap{i0, i1, w};
        }
    }
}

void SharpBilinearScaler::scale(const std::uint32_t *src, std::uint32_t src_w, std::uint32_t src_h,
                                std::uint32_t *dst, std::uint32_t dst_w, std::uint32_t dst_h,
                                std::uint32_t dst_stride_px, ScaleFilter filter) {
    if (src == nullptr || dst == nullptr || src_w == 0u || src_h == 0u || dst_w == 0u || dst_h == 0u ||
        dst_stride_px < dst_w) {
        return;
    }

    if (cached_sw_ != src_w || cached_sh_ != src_h || cached_dw_ != dst_w || cached_dh_ != dst_h ||
        cached_filter_ != filter) {
        build_scale_axis_lut(src_w, dst_w, filter, lut_x_);
        build_scale_axis_lut(src_h, dst_h, filter, lut_y_);
        horiz_buf_.resize(static_cast<std::size_t>(src_h) * dst_w);
        cached_sw_ = src_w;
        cached_sh_ = src_h;
        cached_dw_ = dst_w;
        cached_dh_ = dst_h;
        cached_filter_ = filter;
    }

    // Pass 1: horizontal scaling of only `src_h` rows (272 rows for PSP).
    const ScaleAxisTap *lx = lut_x_.data();
    for (std::uint32_t sy = 0u; sy < src_h; ++sy) {
        const std::uint32_t *srow = src + static_cast<std::size_t>(sy) * src_w;
        std::uint32_t *hrow = horiz_buf_.data() + static_cast<std::size_t>(sy) * dst_w;
        for (std::uint32_t dx = 0u; dx < dst_w; ++dx) {
            const ScaleAxisTap &tap = lx[dx];
            if (tap.weight == 0u) {
                hrow[dx] = srow[tap.i0];
            } else {
                hrow[dx] = blend_u32_256(srow[tap.i0], srow[tap.i1], tap.weight);
            }
        }
    }

    // Pass 2: vertical scaling. For SharpBilinear/Nearest, ~85-100% of rows have weight == 0
    // and execute as a single contiguous row memcpy!
    const ScaleAxisTap *ly = lut_y_.data();
    const std::size_t row_bytes = static_cast<std::size_t>(dst_w) * sizeof(std::uint32_t);
    for (std::uint32_t dy = 0u; dy < dst_h; ++dy) {
        const ScaleAxisTap &tap = ly[dy];
        std::uint32_t *drow = dst + static_cast<std::size_t>(dy) * dst_stride_px;
        const std::uint32_t *r0 = horiz_buf_.data() + static_cast<std::size_t>(tap.i0) * dst_w;
        if (tap.weight == 0u) {
            std::memcpy(drow, r0, row_bytes);
        } else {
            const std::uint32_t *r1 = horiz_buf_.data() + static_cast<std::size_t>(tap.i1) * dst_w;
            const std::uint32_t w = tap.weight;
            for (std::uint32_t dx = 0u; dx < dst_w; ++dx) {
                drow[dx] = blend_u32_256(r0[dx], r1[dx], w);
            }
        }
    }
}

} // namespace ff4_runner::platform
