// Modern PSP / FF4-inspired translucent in-window overlay menu implementation.
#include "platform/overlay_menu.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>

namespace ff4_runner::platform {
namespace {

// ---------------------------------------------------------------------------
// Built-in crisp 5x7 ASCII bitmap font (0x20..0x7E, bit 4 = left .. bit 0 = right)
// ---------------------------------------------------------------------------
constexpr std::array<std::array<std::uint8_t, 7>, 95> kFont5x7 = {{
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, // ' ' 0x20
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}, // '!' 0x21
    {0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00}, // '"' 0x22
    {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}, // '#' 0x23
    {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04}, // '$' 0x24
    {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}, // '%' 0x25
    {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}, // '&' 0x26
    {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}, // '\'' 0x27
    {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}, // '(' 0x28
    {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}, // ')' 0x29
    {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}, // '*' 0x2A
    {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}, // '+' 0x2B
    {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08}, // ',' 0x2C
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, // '-' 0x2D
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, // '.' 0x2E
    {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}, // '/' 0x2F
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // '0' 0x30
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // '1' 0x31
    {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, // '2' 0x32
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // '3' 0x33
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // '4' 0x34
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // '5' 0x35
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // '6' 0x36
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // '7' 0x37
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // '8' 0x38
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // '9' 0x39
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, // ':' 0x3A
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08}, // ';' 0x3B
    {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}, // '<' 0x3C
    {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}, // '=' 0x3D
    {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}, // '>' 0x3E
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}, // '?' 0x3F
    {0x0E, 0x11, 0x01, 0x0D, 0x15, 0x15, 0x0E}, // '@' 0x40
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // 'A' 0x41
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, // 'B' 0x42
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, // 'C' 0x43
    {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, // 'D' 0x44
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, // 'E' 0x45
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, // 'F' 0x46
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, // 'G' 0x47
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // 'H' 0x48
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 'I' 0x49
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, // 'J' 0x4A
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, // 'K' 0x4B
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, // 'L' 0x4C
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, // 'M' 0x4D
    {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}, // 'N' 0x4E
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // 'O' 0x4F
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, // 'P' 0x50
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, // 'Q' 0x51
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, // 'R' 0x52
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, // 'S' 0x53
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, // 'T' 0x54
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // 'U' 0x55
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, // 'V' 0x56
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, // 'W' 0x57
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, // 'X' 0x58
    {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, // 'Y' 0x59
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, // 'Z' 0x5A
    {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}, // '[' 0x5B
    {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01}, // '\\' 0x5C
    {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}, // ']' 0x5D
    {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}, // '^' 0x5E
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}, // '_' 0x5F
    {0x08, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00}, // '`' 0x60
    {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F}, // 'a' 0x61
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E}, // 'b' 0x62
    {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E}, // 'c' 0x63
    {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F}, // 'd' 0x64
    {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E}, // 'e' 0x65
    {0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08}, // 'f' 0x66
    {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E}, // 'g' 0x67
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11}, // 'h' 0x68
    {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E}, // 'i' 0x69
    {0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C}, // 'j' 0x6A
    {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12}, // 'k' 0x6B
    {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 'l' 0x6C
    {0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15}, // 'm' 0x6D
    {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11}, // 'n' 0x6E
    {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E}, // 'o' 0x6F
    {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}, // 'p' 0x70
    {0x00, 0x00, 0x0D, 0x13, 0x0F, 0x01, 0x01}, // 'q' 0x71
    {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}, // 'r' 0x72
    {0x00, 0x00, 0x0E, 0x10, 0x0E, 0x01, 0x1E}, // 's' 0x73
    {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}, // 't' 0x74
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D}, // 'u' 0x75
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04}, // 'v' 0x76
    {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A}, // 'w' 0x77
    {0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11}, // 'x' 0x78
    {0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E}, // 'y' 0x79
    {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F}, // 'z' 0x7A
    {0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02}, // '{' 0x7B
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, // '|' 0x7C
    {0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08}, // '}' 0x7D
    {0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00}, // '~' 0x7E
}};

// 0xAABBGGRR packing helper matching DisplayWindow & framebuffer_capture format.
constexpr std::uint32_t rgba_pack(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                                  std::uint8_t a = 255u) noexcept {
    return static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8u) |
           (static_cast<std::uint32_t>(b) << 16u) | (static_cast<std::uint32_t>(a) << 24u);
}

inline std::uint32_t blend_pixel(std::uint32_t dst, std::uint32_t src, bool preserve_alpha) noexcept {
    const std::uint32_t a = (src >> 24u) & 0xFFu;
    if (a == 0u) return dst;
    if (a == 255u) return src | 0xFF000000u;
    const std::uint32_t inv = 255u - a;
    const std::uint32_t sr = src & 0xFFu;
    const std::uint32_t sg = (src >> 8u) & 0xFFu;
    const std::uint32_t sb = (src >> 16u) & 0xFFu;
    const std::uint32_t dr = dst & 0xFFu;
    const std::uint32_t dg = (dst >> 8u) & 0xFFu;
    const std::uint32_t db = (dst >> 16u) & 0xFFu;
    if (!preserve_alpha) {
        const std::uint32_t r = (sr * a + dr * inv + 127u) / 255u;
        const std::uint32_t g = (sg * a + dg * inv + 127u) / 255u;
        const std::uint32_t b = (sb * a + db * inv + 127u) / 255u;
        return 0xFF000000u | r | (g << 8u) | (b << 16u);
    }
    const std::uint32_t da = (dst >> 24u) & 0xFFu;
    const std::uint32_t da_inv = (da * inv + 127u) / 255u;
    const std::uint32_t out_a = std::min<std::uint32_t>(255u, a + da_inv);
    if (out_a == 0u) return 0u;
    const std::uint32_t r = (sr * a + dr * da_inv + (out_a >> 1u)) / out_a;
    const std::uint32_t g = (sg * a + dg * da_inv + (out_a >> 1u)) / out_a;
    const std::uint32_t b = (sb * a + db * da_inv + (out_a >> 1u)) / out_a;
    return (out_a << 24u) | std::min(r, 255u) | (std::min(g, 255u) << 8u) | (std::min(b, 255u) << 16u);
}

inline std::uint32_t lerp_color(std::uint32_t c0, std::uint32_t c1, int num, int den) noexcept {
    if (den <= 0) return c0;
    num = std::clamp(num, 0, den);
    const auto lerp_ch = [num, den](std::uint32_t a, std::uint32_t b) noexcept -> std::uint8_t {
        return static_cast<std::uint8_t>((static_cast<int>(a) * (den - num) + static_cast<int>(b) * num) /
                                         den);
    };
    return rgba_pack(lerp_ch(c0 & 0xFFu, c1 & 0xFFu),
                     lerp_ch((c0 >> 8u) & 0xFFu, (c1 >> 8u) & 0xFFu),
                     lerp_ch((c0 >> 16u) & 0xFFu, (c1 >> 16u) & 0xFFu),
                     lerp_ch((c0 >> 24u) & 0xFFu, (c1 >> 24u) & 0xFFu));
}

struct Canvas {
    std::uint32_t *pixels{nullptr};
    int w{0};
    int h{0};
    bool preserve_alpha{false};

    void put(int x, int y, std::uint32_t color) noexcept {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        std::uint32_t &dst = pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                    static_cast<std::size_t>(x)];
        dst = blend_pixel(dst, color, preserve_alpha);
    }

    void fill_rect(int x, int y, int rw, int rh, std::uint32_t color) noexcept {
        const int x0 = std::max(0, x);
        const int y0 = std::max(0, y);
        const int x1 = std::min(w, x + rw);
        const int y1 = std::min(h, y + rh);
        if (x0 >= x1 || y0 >= y1) return;
        for (int py = y0; py < y1; ++py) {
            std::uint32_t *row = pixels + static_cast<std::size_t>(py) * static_cast<std::size_t>(w);
            for (int px = x0; px < x1; ++px) {
                row[px] = blend_pixel(row[px], color, preserve_alpha);
            }
        }
    }

    void fill_vgrad(int x, int y, int rw, int rh, std::uint32_t top, std::uint32_t bottom) noexcept {
        const int x0 = std::max(0, x);
        const int y0 = std::max(0, y);
        const int x1 = std::min(w, x + rw);
        const int y1 = std::min(h, y + rh);
        if (x0 >= x1 || y0 >= y1) return;
        const int span = std::max(1, rh - 1);
        for (int py = y0; py < y1; ++py) {
            const std::uint32_t c = lerp_color(top, bottom, py - y, span);
            std::uint32_t *row = pixels + static_cast<std::size_t>(py) * static_cast<std::size_t>(w);
            for (int px = x0; px < x1; ++px) {
                row[px] = blend_pixel(row[px], c, preserve_alpha);
            }
        }
    }

    void fill_hgrad(int x, int y, int rw, int rh, std::uint32_t left, std::uint32_t right) noexcept {
        const int x0 = std::max(0, x);
        const int y0 = std::max(0, y);
        const int x1 = std::min(w, x + rw);
        const int y1 = std::min(h, y + rh);
        if (x0 >= x1 || y0 >= y1) return;
        const int span = std::max(1, rw - 1);
        for (int px = x0; px < x1; ++px) {
            const std::uint32_t c = lerp_color(left, right, px - x, span);
            for (int py = y0; py < y1; ++py) {
                std::uint32_t &dst = pixels[static_cast<std::size_t>(py) * static_cast<std::size_t>(w) +
                                            static_cast<std::size_t>(px)];
                dst = blend_pixel(dst, c, preserve_alpha);
            }
        }
    }

    void stroke_rect(int x, int y, int rw, int rh, std::uint32_t color) noexcept {
        if (rw <= 0 || rh <= 0) return;
        fill_rect(x, y, rw, 1, color);
        fill_rect(x, y + rh - 1, rw, 1, color);
        if (rh > 2) {
            fill_rect(x, y + 1, 1, rh - 2, color);
            fill_rect(x + rw - 1, y + 1, 1, rh - 2, color);
        }
    }

    void draw_diamond(int cx, int cy, int r, std::uint32_t fill, std::uint32_t edge) noexcept {
        for (int dy = -r; dy <= r; ++dy) {
            const int span = r - (dy < 0 ? -dy : dy);
            for (int dx = -span; dx <= span; ++dx) {
                const bool border = (dx == -span || dx == span);
                put(cx + dx, cy + dy, border ? edge : fill);
            }
        }
    }

    void draw_text(int x, int y, std::string_view text, std::uint32_t color,
                   bool shadow = true) noexcept {
        constexpr int kAdvance = 6;
        const std::uint32_t shadow_col = rgba_pack(4, 8, 20, 210);
        int cx = x;
        for (char raw : text) {
            const unsigned char ch = static_cast<unsigned char>(raw);
            if (ch >= 0x20u && ch <= 0x7Eu) {
                const auto &glyph = kFont5x7[ch - 0x20u];
                for (int row = 0; row < 7; ++row) {
                    const std::uint8_t bits = glyph[static_cast<std::size_t>(row)];
                    if (bits == 0u) continue;
                    for (int col = 0; col < 5; ++col) {
                        if (bits & (1u << (4 - col))) {
                            if (shadow) put(cx + col + 1, y + row + 1, shadow_col);
                            put(cx + col, y + row, color);
                        }
                    }
                }
            }
            cx += kAdvance;
        }
    }

    static int text_width(std::string_view text) noexcept {
        if (text.empty()) return 0;
        return static_cast<int>(text.size()) * 6 - 1;
    }

    void draw_text_centered(int x, int y, int width, std::string_view text, std::uint32_t color,
                            bool shadow = true) noexcept {
        const int tw = text_width(text);
        draw_text(x + (width - tw) / 2, y, text, color, shadow);
    }

    void draw_text_right(int right_x, int y, std::string_view text, std::uint32_t color,
                         bool shadow = true) noexcept {
        const int tw = text_width(text);
        draw_text(right_x - tw, y, text, color, shadow);
    }
};

constexpr EmulationSpeed step_speed(EmulationSpeed cur, int dir) noexcept {
    constexpr std::array<EmulationSpeed, 4> kOrder = {
        EmulationSpeed::Normal,
        EmulationSpeed::Fast2x,
        EmulationSpeed::Fast4x,
        EmulationSpeed::Uncapped,
    };
    int idx = 0;
    for (int i = 0; i < 4; ++i) {
        if (kOrder[static_cast<std::size_t>(i)] == cur) {
            idx = i;
            break;
        }
    }
    idx = (idx + dir + 4) % 4;
    return kOrder[static_cast<std::size_t>(idx)];
}

constexpr RewardMultiplier step_multiplier(RewardMultiplier cur, int dir) noexcept {
    constexpr std::array<RewardMultiplier, 5> kOrder = {
        RewardMultiplier::Zero,
        RewardMultiplier::Half,
        RewardMultiplier::Normal,
        RewardMultiplier::Double,
        RewardMultiplier::Quad,
    };
    int idx = 2;
    for (int i = 0; i < 5; ++i) {
        if (kOrder[static_cast<std::size_t>(i)] == cur) {
            idx = i;
            break;
        }
    }
    idx = (idx + dir + 5) % 5;
    return kOrder[static_cast<std::size_t>(idx)];
}

const char *speed_overlay_label(EmulationSpeed speed) noexcept {
    switch (speed) {
    case EmulationSpeed::Normal:
        return "Off (1x)";
    case EmulationSpeed::Fast2x:
        return "2x";
    case EmulationSpeed::Fast4x:
        return "4x";
    case EmulationSpeed::Uncapped:
        return "Uncapped";
    }
    return "Off (1x)";
}

} // namespace

void OverlayMenu::open(OverlayTab initial_tab) noexcept {
    open_ = true;
    tab_ = initial_tab;
    cursor_ = 0u;
}

void OverlayMenu::close() noexcept { open_ = false; }

void OverlayMenu::set_tab(OverlayTab tab) noexcept {
    const auto idx = static_cast<std::uint8_t>(tab);
    tab_ = idx < static_cast<std::uint8_t>(OverlayTab::Count) ? tab : OverlayTab::Display;
    const std::uint32_t count = item_count(tab_);
    if (cursor_ >= count) cursor_ = count > 0u ? count - 1u : 0u;
}

std::uint32_t OverlayMenu::item_count(OverlayTab tab) const noexcept {
    switch (tab) {
    case OverlayTab::Display:
        return 5u; // Fullscreen, Internal Resolution, Filter, Window Scale, Show FPS
    case OverlayTab::Audio:
        return 2u; // Master Volume, Mute
    case OverlayTab::Boosts:
        return 4u; // Fast-Forward, Random Encounters, EXP Multiplier, Gil Multiplier
    case OverlayTab::System:
        return 5u; // Resume, Screenshot, Open Saves Folder, Reset Defaults, Quit
    default:
        return 0u;
    }
}

OverlayStepResult OverlayMenu::handle_input(std::uint32_t input_mask, HostOptions &opts) {
    OverlayStepResult res{};
    if (!open_ || input_mask == OverlayInput::kNone) return res;

    if (input_mask & OverlayInput::kCancel) {
        open_ = false;
        res.close_overlay = true;
        return res;
    }

    if (input_mask & OverlayInput::kPrevTab) {
        const auto cur = static_cast<std::uint8_t>(tab_);
        const auto cnt = static_cast<std::uint8_t>(OverlayTab::Count);
        tab_ = static_cast<OverlayTab>((cur + cnt - 1u) % cnt);
        cursor_ = 0u;
        return res;
    }
    if (input_mask & OverlayInput::kNextTab) {
        const auto cur = static_cast<std::uint8_t>(tab_);
        const auto cnt = static_cast<std::uint8_t>(OverlayTab::Count);
        tab_ = static_cast<OverlayTab>((cur + 1u) % cnt);
        cursor_ = 0u;
        return res;
    }

    const std::uint32_t count = item_count(tab_);
    if (count == 0u) return res;
    if (cursor_ >= count) cursor_ = count - 1u;

    if (input_mask & OverlayInput::kUp) {
        cursor_ = (cursor_ + count - 1u) % count;
        return res;
    }
    if (input_mask & OverlayInput::kDown) {
        cursor_ = (cursor_ + 1u) % count;
        return res;
    }

    const bool left = (input_mask & OverlayInput::kLeft) != 0u;
    const bool right = (input_mask & OverlayInput::kRight) != 0u;
    const bool confirm = (input_mask & OverlayInput::kConfirm) != 0u;
    if (!left && !right && !confirm) return res;

    const int dir = left ? -1 : 1;

    switch (tab_) {
    case OverlayTab::Display:
        switch (cursor_) {
        case 0u: // Fullscreen
            opts.fullscreen = !opts.fullscreen;
            res.options_changed = true;
            res.persistent_changed = true;
            res.fullscreen_changed = true;
            break;
        case 1u: // Internal Resolution (1x, 2x, 3x, 4x, 5x, 8x)
            opts.internal_scale = step_internal_scale(opts.internal_scale, dir);
            res.options_changed = true;
            res.persistent_changed = true;
            res.internal_scale_changed = true;
            break;
        case 2u: // Filter (Nearest / Sharp AA / Linear)
            opts.filter = step_scale_filter(opts.filter, dir);
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        case 3u: { // Window Scale (1x..4x, 1440p, 4K)
            int s = static_cast<int>(clamp_window_scale(opts.scale));
            if (left) {
                s = (s <= static_cast<int>(kMinWindowScale)) ? static_cast<int>(kMaxWindowScale) : (s - 1);
            } else {
                s = (s >= static_cast<int>(kMaxWindowScale)) ? static_cast<int>(kMinWindowScale) : (s + 1);
            }
            opts.scale = static_cast<std::uint32_t>(s);
            if (opts.fullscreen) {
                opts.fullscreen = false;
                res.fullscreen_changed = true;
            }
            res.options_changed = true;
            res.persistent_changed = true;
            res.scale_changed = true;
            break;
        }
        case 4u: // Show FPS
            opts.show_fps = !opts.show_fps;
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        default:
            break;
        }
        break;

    case OverlayTab::Audio:
        switch (cursor_) {
        case 0u: { // Master Volume (0..100 in 10% steps)
            const std::int32_t prev = opts.volume;
            const std::int32_t rounded = ((prev + 5) / 10) * 10;
            std::int32_t next = rounded;
            if (left) {
                next = clamp_volume(rounded - 10);
            } else if (right) {
                next = clamp_volume(rounded + 10);
            } else if (confirm) {
                next = (rounded >= 100) ? 0 : clamp_volume(rounded + 10);
            }
            opts.volume = next;
            if (opts.volume > 0 && right) opts.muted = false;
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        }
        case 1u: // Mute
            opts.muted = !opts.muted;
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        default:
            break;
        }
        break;

    case OverlayTab::Boosts:
        switch (cursor_) {
        case 0u: // Fast-Forward
            opts.speed = step_speed(opts.speed, dir);
            if (opts.speed != EmulationSpeed::Normal) {
                opts.last_fast_speed = opts.speed;
            }
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        case 1u: // Random Encounters
            opts.random_encounters = !opts.random_encounters;
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        case 2u: // EXP Multiplier
            opts.exp_multiplier = step_multiplier(opts.exp_multiplier, dir);
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        case 3u: // Gil Multiplier
            opts.gil_multiplier = step_multiplier(opts.gil_multiplier, dir);
            res.options_changed = true;
            res.persistent_changed = true;
            break;
        default:
            break;
        }
        break;

    case OverlayTab::System:
        if (!confirm) break;
        switch (cursor_) {
        case 0u: // Resume Game
            open_ = false;
            res.close_overlay = true;
            break;
        case 1u: // Take Screenshot (F12)
            res.request_screenshot = true;
            res.toast_message = "Screenshot saved";
            break;
        case 2u: // Open Saves Folder
            res.request_open_saves = true;
            res.toast_message = "Opened saves folder";
            break;
        case 3u: { // Reset to Authentic PSP Defaults
            const bool prev_fs = opts.fullscreen;
            const std::uint32_t prev_scale = opts.scale;
            const std::uint32_t prev_isc = opts.internal_scale;
            opts.reset_authentic_defaults();
            res.options_changed = true;
            res.persistent_changed = true;
            res.fullscreen_changed = (opts.fullscreen != prev_fs);
            res.scale_changed = (opts.scale != prev_scale);
            res.internal_scale_changed = (opts.internal_scale != prev_isc);
            res.toast_message = "Restored authentic PSP defaults";
            break;
        }
        case 4u: // Quit
            open_ = false;
            res.close_overlay = true;
            res.request_quit = true;
            break;
        default:
            break;
        }
        break;

    default:
        break;
    }

    if (res.options_changed) {
        opts.sanitize();
    }
    return res;
}

void render_overlay_impl(std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height,
                         const OverlayMenu &menu, const HostOptions &opts,
                         const OverlayStatus &status, bool preserve_alpha) {
    if (width < 320u || height < 200u ||
        rgba.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        return;
    }

    Canvas cv{rgba.data(), static_cast<int>(width), static_cast<int>(height), preserve_alpha};

    // 1. Dimmed midnight game backdrop
    cv.fill_vgrad(0, 0, cv.w, cv.h, rgba_pack(4, 9, 24, 152), rgba_pack(2, 5, 16, 178));

    // 2. Centered frosted glass panel (396 x 222 on 480x272)
    const int panel_w = std::min(cv.w - 24, 396);
    const int panel_h = std::min(cv.h - 24, 222);
    const int px = (cv.w - panel_w) / 2;
    const int py = (cv.h - panel_h) / 2;

    // Soft outer drop shadow
    cv.fill_rect(px + 4, py + 5, panel_w, panel_h, rgba_pack(0, 0, 0, 120));
    cv.fill_rect(px + 2, py + 3, panel_w, panel_h, rgba_pack(2, 6, 18, 90));

    // Frosted FF4 midnight-blue glass body
    cv.fill_vgrad(px, py, panel_w, panel_h, rgba_pack(16, 36, 86, 232), rgba_pack(7, 17, 46, 238));

    // Subtle crystal sheen near top
    cv.fill_hgrad(px + 2, py + 2, panel_w - 4, 1, rgba_pack(120, 190, 255, 60),
                  rgba_pack(190, 230, 255, 160));

    // Crisp silver-crystal double frame
    const std::uint32_t col_silver = rgba_pack(204, 224, 252, 245);
    const std::uint32_t col_inner_edge = rgba_pack(76, 128, 206, 220);
    const std::uint32_t col_divider = rgba_pack(58, 102, 174, 200);
    cv.stroke_rect(px, py, panel_w, panel_h, col_silver);
    cv.stroke_rect(px + 2, py + 2, panel_w - 4, panel_h - 4, col_inner_edge);

    // Corner crystal accents
    const std::uint32_t col_gold = rgba_pack(255, 214, 108, 255);
    const std::uint32_t col_cyan = rgba_pack(94, 226, 255, 255);
    const std::uint32_t col_white = rgba_pack(246, 250, 255, 255);
    const std::uint32_t col_muted = rgba_pack(148, 176, 220, 255);
    const std::uint32_t col_subtle = rgba_pack(112, 144, 194, 255);

    cv.put(px + 1, py + 1, col_white);
    cv.put(px + panel_w - 2, py + 1, col_white);
    cv.put(px + 1, py + panel_h - 2, col_white);
    cv.put(px + panel_w - 2, py + panel_h - 2, col_white);

    // 3. Header bar
    const int header_y = py + 3;
    const int header_h = 24;
    cv.fill_vgrad(px + 3, header_y, panel_w - 6, header_h, rgba_pack(28, 62, 134, 235),
                  rgba_pack(16, 36, 86, 235));
    cv.fill_rect(px + 3, header_y + header_h, panel_w - 6, 1, col_divider);

    // Crystal emblem + title
    cv.draw_diamond(px + 15, header_y + 12, 4, col_cyan, col_white);
    cv.draw_text(px + 25, header_y + 9, "LUNARIAN", col_white);
    cv.draw_text(px + 81, header_y + 9, "SYSTEM MENU", col_cyan);

    // Right status badge (BOOSTS ACTIVE vs AUTHENTIC PSP + optional FPS)
    const int badge_right = px + panel_w - 10;
    if (opts.has_active_boosts()) {
        const std::string_view badge = "BOOSTS ON";
        const int bw = Canvas::text_width(badge) + 12;
        const int bx = badge_right - bw;
        cv.fill_rect(bx, header_y + 5, bw, 14, rgba_pack(72, 54, 14, 225));
        cv.stroke_rect(bx, header_y + 5, bw, 14, col_gold);
        cv.draw_text_centered(bx, header_y + 9, bw, badge, col_gold);
    } else if (status.has_fps && status.fps > 0.0) {
        char fbuf[32];
        std::snprintf(fbuf, sizeof(fbuf), "%.1f FPS", status.fps);
        const int bw = Canvas::text_width(fbuf) + 10;
        const int bx = badge_right - bw;
        cv.fill_rect(bx, header_y + 5, bw, 14, rgba_pack(12, 34, 76, 210));
        cv.stroke_rect(bx, header_y + 5, bw, 14, col_inner_edge);
        cv.draw_text_centered(bx, header_y + 9, bw, fbuf, col_muted);
    } else {
        const std::string_view badge = "AUTHENTIC PSP";
        const int bw = Canvas::text_width(badge) + 10;
        const int bx = badge_right - bw;
        cv.fill_rect(bx, header_y + 5, bw, 14, rgba_pack(12, 34, 76, 210));
        cv.stroke_rect(bx, header_y + 5, bw, 14, col_inner_edge);
        cv.draw_text_centered(bx, header_y + 9, bw, badge, col_muted);
    }

    // 4. Horizontal XMB-style category tab strip
    const int tabs_y = header_y + header_h + 1;
    const int tabs_h = 22;
    cv.fill_rect(px + 3, tabs_y, panel_w - 6, tabs_h, rgba_pack(10, 22, 54, 225));
    cv.fill_rect(px + 3, tabs_y + tabs_h, panel_w - 6, 1, col_divider);

    constexpr std::array<const char *, 4> kTabNames = {"DISPLAY", "AUDIO", "BOOSTS", "SYSTEM"};
    const int tab_strip_margin = 24;
    const int tab_area_w = panel_w - 2 * tab_strip_margin;
    const int tab_w = tab_area_w / 4;
    cv.draw_text(px + 9, tabs_y + 8, "<", col_subtle);
    cv.draw_text_right(px + panel_w - 9, tabs_y + 8, ">", col_subtle);

    for (int i = 0; i < 4; ++i) {
        const int tx = px + tab_strip_margin + i * tab_w;
        const bool active = (static_cast<int>(menu.active_tab()) == i);
        if (active) {
            cv.fill_vgrad(tx + 2, tabs_y + 2, tab_w - 4, tabs_h - 3, rgba_pack(36, 84, 174, 240),
                          rgba_pack(22, 54, 120, 240));
            cv.fill_rect(tx + 2, tabs_y + tabs_h - 2, tab_w - 4, 2, col_cyan);
            cv.fill_rect(tx + tab_w / 4, tabs_y + tabs_h - 2, tab_w / 2, 2, col_gold);
            cv.draw_text_centered(tx, tabs_y + 8, tab_w, kTabNames[static_cast<std::size_t>(i)],
                                  col_white);
        } else {
            cv.draw_text_centered(tx, tabs_y + 8, tab_w, kTabNames[static_cast<std::size_t>(i)],
                                  col_muted);
        }
    }

    // 5. Menu item list
    const int content_y = tabs_y + tabs_h + 9;
    const int row_x = px + 14;
    const int row_w = panel_w - 28;
    const int row_h = 22;
    const int row_step = 25;

    auto draw_row_shell = [&](int row_idx, std::string_view label, std::string_view value,
                              bool highlight_value, bool is_slider, int slider_pct) {
        const int ry = content_y + row_idx * row_step;
        const bool selected = (menu.cursor() == static_cast<std::uint32_t>(row_idx));
        if (selected) {
            cv.fill_hgrad(row_x, ry, row_w, row_h, rgba_pack(38, 92, 188, 235),
                          rgba_pack(20, 52, 118, 210));
            cv.stroke_rect(row_x, ry, row_w, row_h, rgba_pack(112, 214, 255, 220));
            cv.fill_rect(row_x, ry, 3, row_h, col_gold);
            cv.draw_diamond(row_x + 11, ry + row_h / 2, 3, col_gold, col_white);
        } else {
            cv.fill_rect(row_x, ry, row_w, row_h, rgba_pack(12, 26, 62, 140));
            cv.stroke_rect(row_x, ry, row_w, row_h, rgba_pack(34, 62, 118, 120));
        }

        const std::uint32_t label_col = selected ? col_white : rgba_pack(206, 222, 246, 255);
        cv.draw_text(row_x + 20, ry + 8, label, label_col);

        if (is_slider) {
            // 10-segment visual audio bar + percentage text
            const int pct_x = row_x + row_w - 10;
            char pbuf[16];
            std::snprintf(pbuf, sizeof(pbuf), "%3d%%", slider_pct);
            cv.draw_text_right(pct_x, ry + 8, pbuf, selected ? col_gold : col_cyan);

            const int seg_count = 10;
            const int seg_w = 7;
            const int seg_gap = 2;
            const int total_bar_w = seg_count * seg_w + (seg_count - 1) * seg_gap;
            const int bar_x = pct_x - 32 - total_bar_w;
            const int bar_y = ry + 6;
            const int filled = std::clamp((slider_pct + 5) / 10, 0, seg_count);
            for (int s = 0; s < seg_count; ++s) {
                const int sx = bar_x + s * (seg_w + seg_gap);
                const bool on = s < filled;
                const std::uint32_t col = on ? (selected ? col_gold : col_cyan)
                                             : rgba_pack(26, 48, 92, 210);
                cv.fill_rect(sx, bar_y, seg_w, 10, col);
                if (on) {
                    cv.fill_rect(sx, bar_y, seg_w, 2, rgba_pack(255, 255, 255, 110));
                }
            }
        } else if (!value.empty()) {
            const std::uint32_t val_col =
                highlight_value ? col_gold : (selected ? col_cyan : col_muted);
            cv.draw_text_right(row_x + row_w - 10, ry + 8, value, val_col);
        }
    };

    switch (menu.active_tab()) {
    case OverlayTab::Display: {
        const std::string iscale_str = std::string("< ") + internal_scale_label(opts.internal_scale) + " >";
        const std::string scale_str = std::string("< ") + window_scale_label(opts.scale) + " >";
        const std::string filter_str = std::string("< ") + scale_filter_label(opts.filter) + " >";
        draw_row_shell(0, "Fullscreen", opts.fullscreen ? "< On >" : "< Off >", opts.fullscreen,
                       false, 0);
        draw_row_shell(1, "Internal Res", iscale_str, opts.internal_scale > 1u, false, 0);
        draw_row_shell(2, "Scale Filter", filter_str, opts.filter == ScaleFilter::SharpBilinear,
                       false, 0);
        draw_row_shell(3, "Window Scale", scale_str, false, false, 0);
        draw_row_shell(4, "Show FPS", opts.show_fps ? "< On >" : "< Off >", false, false, 0);
        break;
    }
    case OverlayTab::Audio: {
        draw_row_shell(0, "Master Volume", "", false, true, clamp_volume(opts.volume));
        draw_row_shell(1, "Mute Audio", opts.muted ? "< On >" : "< Off >", opts.muted, false, 0);
        cv.draw_text(row_x + 4, content_y + 2 * row_step + 8,
                     "Tip: Use Left/Right to adjust volume in 10% steps.", col_subtle);
        break;
    }
    case OverlayTab::Boosts: {
        std::string ff = std::string("< ") + speed_overlay_label(opts.speed) + " >";
        std::string exp_str =
            std::string("< ") + reward_multiplier_label(opts.exp_multiplier) + " >";
        std::string gil_str =
            std::string("< ") + reward_multiplier_label(opts.gil_multiplier) + " >";
        draw_row_shell(0, "Fast-Forward", ff, opts.speed != EmulationSpeed::Normal, false, 0);
        draw_row_shell(1, "Random Encounters", opts.random_encounters ? "< On >" : "< Off >",
                       !opts.random_encounters, false, 0);
        draw_row_shell(2, "EXP Multiplier", exp_str,
                       opts.exp_multiplier != RewardMultiplier::Normal, false, 0);
        draw_row_shell(3, "Gil Multiplier", gil_str,
                       opts.gil_multiplier != RewardMultiplier::Normal, false, 0);
        break;
    }
    case OverlayTab::System: {
        draw_row_shell(0, "Resume Game", "[A / Enter]", false, false, 0);
        draw_row_shell(1, "Take Screenshot", "[F12]", false, false, 0);
        draw_row_shell(2, "Open Saves Folder", "[Explorer]", false, false, 0);
        draw_row_shell(3, "Reset to Authentic PSP", "[Defaults]", false, false, 0);
        draw_row_shell(4, "Quit Lunarian", "[Exit]", false, false, 0);
        break;
    }
    default:
        break;
    }

    // Optional live toast/status line right above the footer (e.g. "Screenshot saved")
    const int footer_h = 20;
    const int footer_y = py + panel_h - 3 - footer_h;
    if (!status.status_notice.empty() && menu.active_tab() != OverlayTab::System) {
        cv.draw_text_centered(px + 10, footer_y - 11, panel_w - 20, status.status_notice, col_gold);
    }

    // 6. Footer bar with controller + keyboard prompts
    cv.fill_rect(px + 3, footer_y - 1, panel_w - 6, 1, col_divider);
    cv.fill_rect(px + 3, footer_y, panel_w - 6, footer_h, rgba_pack(6, 14, 36, 236));
    const std::string_view footer_text =
        (!status.status_notice.empty() && menu.active_tab() == OverlayTab::System)
            ? std::string_view(status.status_notice)
            : std::string_view("LB/RB: Tab  D-Pad: Move/Adjust  A/Enter: Select  B/R3: Close");
    const std::uint32_t footer_col =
        (!status.status_notice.empty() && menu.active_tab() == OverlayTab::System) ? col_gold
                                                                                  : col_muted;
    cv.draw_text_centered(px + 4, footer_y + 7, panel_w - 8, footer_text, footer_col);
}

void render_overlay_rgba(std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height,
                         const OverlayMenu &menu, const HostOptions &opts,
                         const OverlayStatus &status) {
    render_overlay_impl(rgba, width, height, menu, opts, status, false);
}

void render_overlay_layer_rgba(std::vector<std::uint32_t> &rgba, std::uint32_t width, std::uint32_t height,
                               const OverlayMenu &menu, const HostOptions &opts,
                               const OverlayStatus &status) {
    rgba.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0u);
    render_overlay_impl(rgba, width, height, menu, opts, status, true);
}

} // namespace ff4_runner::platform
