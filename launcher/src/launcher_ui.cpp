// Pure-Win32 FF4 midnight-blue crystal launcher UI implementation.
#include "launcher_ui.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#endif

namespace ff4_launcher {
namespace {

using ff4_runner::platform::EmulationSpeed;
using ff4_runner::platform::HostOptions;
using ff4_runner::platform::RewardMultiplier;
using ff4_runner::platform::ScaleFilter;

// BGRA pixel packing for Win32 32-bit DIBSection (0x00RRGGBB in memory as B,G,R,A).
constexpr std::uint32_t bgra(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                             std::uint8_t a = 255u) noexcept {
    return static_cast<std::uint32_t>(b) | (static_cast<std::uint32_t>(g) << 8u) |
           (static_cast<std::uint32_t>(r) << 16u) | (static_cast<std::uint32_t>(a) << 24u);
}

inline std::uint32_t blend_bgra(std::uint32_t dst, std::uint32_t src) noexcept {
    const std::uint32_t a = (src >> 24u) & 0xFFu;
    if (a == 0u) return dst;
    if (a == 255u) return src | 0xFF000000u;
    const std::uint32_t inv = 255u - a;
    const std::uint32_t sb = src & 0xFFu;
    const std::uint32_t sg = (src >> 8u) & 0xFFu;
    const std::uint32_t sr = (src >> 16u) & 0xFFu;
    const std::uint32_t db = dst & 0xFFu;
    const std::uint32_t dg = (dst >> 8u) & 0xFFu;
    const std::uint32_t dr = (dst >> 16u) & 0xFFu;
    const std::uint32_t b = (sb * a + db * inv + 127u) / 255u;
    const std::uint32_t g = (sg * a + dg * inv + 127u) / 255u;
    const std::uint32_t r = (sr * a + dr * inv + 127u) / 255u;
    return 0xFF000000u | b | (g << 8u) | (r << 16u);
}

inline std::uint32_t lerp_bgra(std::uint32_t c0, std::uint32_t c1, int num, int den) noexcept {
    if (den <= 0) return c0;
    num = std::clamp(num, 0, den);
    auto ch = [&](unsigned shift) noexcept -> std::uint8_t {
        const int a = static_cast<int>((c0 >> shift) & 0xFFu);
        const int b = static_cast<int>((c1 >> shift) & 0xFFu);
        return static_cast<std::uint8_t>((a * (den - num) + b * num) / den);
    };
    return bgra(ch(16u), ch(8u), ch(0u), ch(24u));
}

struct RectI {
    int x{0}, y{0}, w{0}, h{0};
    [[nodiscard]] bool contains(int px, int py) const noexcept {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

struct PixelSurface {
    std::uint32_t *px{nullptr};
    int w{0};
    int h{0};

    void put(int x, int y, std::uint32_t col) noexcept {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        std::uint32_t &dst = px[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                static_cast<std::size_t>(x)];
        dst = blend_bgra(dst, col);
    }

    void fill_rect(int x, int y, int rw, int rh, std::uint32_t col) noexcept {
        const int x0 = std::max(0, x);
        const int y0 = std::max(0, y);
        const int x1 = std::min(w, x + rw);
        const int y1 = std::min(h, y + rh);
        if (x0 >= x1 || y0 >= y1) return;
        for (int py = y0; py < y1; ++py) {
            std::uint32_t *row = px + static_cast<std::size_t>(py) * static_cast<std::size_t>(w);
            for (int px_i = x0; px_i < x1; ++px_i) {
                row[px_i] = blend_bgra(row[px_i], col);
            }
        }
    }

    void fill_vgrad(int x, int y, int rw, int rh, std::uint32_t top, std::uint32_t bot) noexcept {
        const int x0 = std::max(0, x);
        const int y0 = std::max(0, y);
        const int x1 = std::min(w, x + rw);
        const int y1 = std::min(h, y + rh);
        if (x0 >= x1 || y0 >= y1) return;
        const int span = std::max(1, rh - 1);
        for (int py = y0; py < y1; ++py) {
            const std::uint32_t c = lerp_bgra(top, bot, py - y, span);
            std::uint32_t *row = px + static_cast<std::size_t>(py) * static_cast<std::size_t>(w);
            for (int px_i = x0; px_i < x1; ++px_i) {
                row[px_i] = blend_bgra(row[px_i], c);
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
        for (int px_i = x0; px_i < x1; ++px_i) {
            const std::uint32_t c = lerp_bgra(left, right, px_i - x, span);
            for (int py = y0; py < y1; ++py) {
                std::uint32_t &dst =
                    px[static_cast<std::size_t>(py) * static_cast<std::size_t>(w) +
                       static_cast<std::size_t>(px_i)];
                dst = blend_bgra(dst, c);
            }
        }
    }

    void stroke_rect(int x, int y, int rw, int rh, std::uint32_t col) noexcept {
        if (rw <= 0 || rh <= 0) return;
        fill_rect(x, y, rw, 1, col);
        fill_rect(x, y + rh - 1, rw, 1, col);
        if (rh > 2) {
            fill_rect(x, y + 1, 1, rh - 2, col);
            fill_rect(x + rw - 1, y + 1, 1, rh - 2, col);
        }
    }

    void draw_diamond(int cx, int cy, int r, std::uint32_t fill, std::uint32_t edge) noexcept {
        for (int dy = -r; dy <= r; ++dy) {
            const int span = r - (dy < 0 ? -dy : dy);
            for (int dx = -span; dx <= span; ++dx) {
                put(cx + dx, cy + dy, (dx == -span || dx == span) ? edge : fill);
            }
        }
    }

    void draw_glass_panel(const RectI &r, std::uint32_t top, std::uint32_t bot,
                          std::uint32_t outer_border, std::uint32_t inner_border) noexcept {
        fill_rect(r.x + 5, r.y + 6, r.w, r.h, bgra(0, 0, 0, 115));
        fill_vgrad(r.x, r.y, r.w, r.h, top, bot);
        fill_hgrad(r.x + 2, r.y + 2, r.w - 4, 1, bgra(130, 195, 255, 65), bgra(220, 240, 255, 165));
        stroke_rect(r.x, r.y, r.w, r.h, outer_border);
        stroke_rect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, inner_border);
    }
};

// Shared layout geometry (used by both renderer and mouse hit-testing)
constexpr std::array<RectI, 5> kHomeButtons = {{
    {44, 116, 316, 62}, // Play
    {44, 190, 316, 54}, // Settings
    {44, 256, 316, 54}, // Select ISO
    {44, 322, 316, 54}, // Open Saves Folder
    {44, 388, 316, 54}, // Exit
}};
constexpr RectI kInfoCard{392, 116, 524, 326};

constexpr RectI kSettingsPanel{44, 108, 872, 376};
constexpr std::array<RectI, 3> kSettingsTabs = {{
    {64, 124, 272, 38},  // Display
    {344, 124, 272, 38}, // Audio
    {624, 124, 272, 38}, // Enhancements
}};
constexpr RectI settings_row_rect(int idx) noexcept {
    return RectI{68, 174 + idx * 46, 824, 38};
}
constexpr RectI kSettingsResetBtn{68, 428, 286, 40};
constexpr RectI kSettingsBackBtn{712, 428, 180, 40};
constexpr RectI kVolumeBarRect{590, 181, 210, 24};

constexpr RectI kSetupModal{150, 98, 660, 350};
constexpr RectI kSetupActionBtn{380, 394, 200, 38};

constexpr EmulationSpeed step_speed(EmulationSpeed cur, int dir) noexcept {
    constexpr std::array<EmulationSpeed, 4> kOrder = {
        EmulationSpeed::Normal,
        EmulationSpeed::Fast2x,
        EmulationSpeed::Fast4x,
        EmulationSpeed::Uncapped,
    };
    int idx = 0;
    for (int i = 0; i < 4; ++i) {
        if (kOrder[static_cast<std::size_t>(i)] == cur) idx = i;
    }
    return kOrder[static_cast<std::size_t>((idx + dir + 4) % 4)];
}

constexpr RewardMultiplier step_mult(RewardMultiplier cur, int dir) noexcept {
    constexpr std::array<RewardMultiplier, 5> kOrder = {
        RewardMultiplier::Zero,
        RewardMultiplier::Half,
        RewardMultiplier::Normal,
        RewardMultiplier::Double,
        RewardMultiplier::Quad,
    };
    int idx = 2;
    for (int i = 0; i < 5; ++i) {
        if (kOrder[static_cast<std::size_t>(i)] == cur) idx = i;
    }
    return kOrder[static_cast<std::size_t>((idx + dir + 5) % 5)];
}

const char *speed_display_name(EmulationSpeed sp) noexcept {
    switch (sp) {
    case EmulationSpeed::Normal: return "Off (1x)";
    case EmulationSpeed::Fast2x: return "2x";
    case EmulationSpeed::Fast4x: return "4x";
    case EmulationSpeed::Uncapped: return "Uncapped";
    }
    return "Off (1x)";
}

std::string shorten_middle(const std::string &s, std::size_t max_chars) {
    if (s.size() <= max_chars || max_chars < 10u) return s;
    const std::size_t left = (max_chars - 3u) / 2u;
    const std::size_t right = max_chars - 3u - left;
    return s.substr(0u, left) + "..." + s.substr(s.size() - right);
}

#if defined(_WIN32)
struct XInputGamepad {
    std::uint16_t buttons;
    std::uint8_t left_trigger;
    std::uint8_t right_trigger;
    std::int16_t lx, ly, rx, ry;
};
struct XInputState {
    std::uint32_t packet;
    XInputGamepad gamepad;
};
using PfnXInputGetState = std::uint32_t(WINAPI *)(std::uint32_t, XInputState *);

PfnXInputGetState load_xinput() noexcept {
    static const PfnXInputGetState fn = []() noexcept -> PfnXInputGetState {
        for (const char *dll : {"xinput1_4.dll", "xinput9_1_0.dll", "xinput1_3.dll"}) {
            if (HMODULE mod = LoadLibraryA(dll)) {
                void *raw = reinterpret_cast<void *>(GetProcAddress(mod, "XInputGetState"));
                if (raw != nullptr) return reinterpret_cast<PfnXInputGetState>(raw);
            }
        }
        return nullptr;
    }();
    return fn;
}

struct FontPack {
    HFONT title{nullptr};
    HFONT subtitle{nullptr};
    HFONT heading{nullptr};
    HFONT button{nullptr};
    HFONT body{nullptr};
    HFONT small{nullptr};

    void create() {
        auto mk = [](int px, int weight, const char *face) -> HFONT {
            return CreateFontA(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_SWISS, face);
        };
        title = mk(28, FW_SEMIBOLD, "Segoe UI");
        subtitle = mk(14, FW_NORMAL, "Segoe UI");
        heading = mk(16, FW_SEMIBOLD, "Segoe UI");
        button = mk(17, FW_SEMIBOLD, "Segoe UI");
        body = mk(15, FW_NORMAL, "Segoe UI");
        small = mk(13, FW_NORMAL, "Segoe UI");
    }

    void destroy() {
        for (HFONT *f : {&title, &subtitle, &heading, &button, &body, &small}) {
            if (*f) {
                DeleteObject(*f);
                *f = nullptr;
            }
        }
    }
};

void draw_text_gdi(HDC hdc, HFONT font, const RectI &r, const std::string &text, COLORREF color,
                   UINT align = DT_LEFT | DT_VCENTER | DT_SINGLELINE, bool shadow = true) {
    if (text.empty()) return;
    const int wlen = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                         nullptr, 0);
    if (wlen <= 0) return;
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), wlen);

    HGDIOBJ prev = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    if (shadow) {
        RECT sr{r.x + 1, r.y + 1, r.x + r.w + 1, r.y + r.h + 1};
        SetTextColor(hdc, RGB(4, 8, 22));
        DrawTextW(hdc, wide.c_str(), wlen, &sr, align | DT_NOPREFIX);
    }
    RECT tr{r.x, r.y, r.x + r.w, r.y + r.h};
    SetTextColor(hdc, color);
    DrawTextW(hdc, wide.c_str(), wlen, &tr, align | DT_NOPREFIX);
    SelectObject(hdc, prev);
}

void draw_backdrop_pixels(PixelSurface &cv, const LauncherModel &model) {
    if (!model.backdrop_pic1.empty() && model.backdrop_pic1.width == static_cast<std::uint32_t>(cv.w) &&
        model.backdrop_pic1.height == static_cast<std::uint32_t>(cv.h)) {
        // Blit user's own PIC1.PNG converted from 0xAABBGGRR -> 0xFFRRGGBB
        const std::size_t n = static_cast<std::size_t>(cv.w) * static_cast<std::size_t>(cv.h);
        for (std::size_t i = 0; i < n; ++i) {
            const std::uint32_t p = model.backdrop_pic1.pixels[i];
            const std::uint8_t r = static_cast<std::uint8_t>(p & 0xFFu);
            const std::uint8_t g = static_cast<std::uint8_t>((p >> 8u) & 0xFFu);
            const std::uint8_t b = static_cast<std::uint8_t>((p >> 16u) & 0xFFu);
            cv.px[i] = bgra(r, g, b, 255u);
        }
        // Rich midnight-blue darkening scrim so crystal UI stays effortlessly readable
        cv.fill_vgrad(0, 0, cv.w, cv.h, bgra(6, 14, 38, 168), bgra(3, 8, 24, 210));
        cv.fill_hgrad(0, 0, 440, cv.h, bgra(4, 10, 28, 120), bgra(4, 10, 28, 0));
    } else {
        // Pure geometric FF4 crystal midnight-blue backdrop (zero copyrighted art)
        cv.fill_vgrad(0, 0, cv.w, cv.h, bgra(14, 34, 84, 255), bgra(4, 10, 28, 255));
        // Subtle radial crystal glow behind right panel
        const double cx = 690.0;
        const double cy = 240.0;
        for (int y = 0; y < cv.h; ++y) {
            const double dy = (static_cast<double>(y) - cy) / 280.0;
            std::uint32_t *row = cv.px + static_cast<std::size_t>(y) * static_cast<std::size_t>(cv.w);
            for (int x = 0; x < cv.w; ++x) {
                const double dx = (static_cast<double>(x) - cx) / 420.0;
                const double d2 = dx * dx + dy * dy;
                if (d2 < 1.0) {
                    const double t = (1.0 - d2) * (1.0 - d2);
                    const auto alpha = static_cast<std::uint8_t>(std::clamp(static_cast<int>(t * 72.0), 0, 255));
                    row[x] = blend_bgra(row[x], bgra(56, 134, 235, alpha));
                }
            }
        }
        // Subtle decorative crystal lattice lines
        for (int i = -cv.h; i < cv.w; i += 64) {
            for (int y = 0; y < cv.h; ++y) {
                const int x1 = i + y;
                const int x2 = i + (cv.h - y);
                if (x1 >= 0 && x1 < cv.w) cv.put(x1, y, bgra(110, 175, 255, 16));
                if (x2 >= 0 && x2 < cv.w) cv.put(x2, y, bgra(110, 175, 255, 12));
            }
        }
    }
}

void render_launcher_onto_dc(HDC hdc, std::uint32_t *dib_pixels, const FontPack &fonts,
                             const LauncherModel &model, int hover_home, int hover_settings_row,
                             int hover_tab, bool hover_reset, bool hover_back) {
    PixelSurface cv{dib_pixels, static_cast<int>(kLauncherWidth), static_cast<int>(kLauncherHeight)};
    draw_backdrop_pixels(cv, model);

    const std::uint32_t col_silver = bgra(196, 220, 252, 235);
    const std::uint32_t col_inner = bgra(72, 122, 198, 200);
    const std::uint32_t col_gold = bgra(255, 214, 108, 255);
    const std::uint32_t col_cyan = bgra(92, 224, 255, 255);
    const std::uint32_t col_white = bgra(248, 252, 255, 255);

    const COLORREF rgb_white = RGB(246, 250, 255);
    const COLORREF rgb_cyan = RGB(126, 226, 255);
    const COLORREF rgb_gold = RGB(255, 214, 108);
    const COLORREF rgb_muted = RGB(164, 190, 228);
    const COLORREF rgb_subtle = RGB(128, 158, 204);
    const COLORREF rgb_green = RGB(118, 240, 176);
    const COLORREF rgb_error = RGB(255, 134, 134);

    // 1. Top Header Bar
    cv.fill_vgrad(0, 0, cv.w, 86, bgra(14, 34, 82, 224), bgra(8, 20, 52, 210));
    cv.fill_hgrad(0, 86, cv.w, 2, bgra(74, 134, 224, 140), bgra(255, 214, 108, 190));

    cv.draw_diamond(58, 43, 14, bgra(64, 196, 255, 255), col_white);
    cv.draw_diamond(58, 43, 7, col_white, col_cyan);

    // Status pill in header
    const bool ready = model.iso_info.valid && model.paths.runner_ready();
    const bool iso_ok = model.iso_info.valid;
    const RectI badge_rect{736, 25, 180, 34};
    std::string badge_text;
    std::uint32_t badge_fill = bgra(30, 56, 110, 215);
    std::uint32_t badge_edge = col_inner;
    COLORREF badge_rgb = rgb_cyan;
    if (ready) {
        badge_text = "READY TO PLAY";
        badge_fill = bgra(14, 68, 52, 220);
        badge_edge = bgra(102, 232, 168, 235);
        badge_rgb = rgb_green;
    } else if (iso_ok) {
        badge_text = "ONE-TIME SETUP";
        badge_fill = bgra(74, 56, 16, 225);
        badge_edge = col_gold;
        badge_rgb = rgb_gold;
    } else {
        badge_text = "SELECT ISO";
        badge_fill = bgra(78, 46, 18, 225);
        badge_edge = bgra(255, 176, 86, 235);
        badge_rgb = RGB(255, 194, 112);
    }
    cv.fill_rect(badge_rect.x, badge_rect.y, badge_rect.w, badge_rect.h, badge_fill);
    cv.stroke_rect(badge_rect.x, badge_rect.y, badge_rect.w, badge_rect.h, badge_edge);

    // 2. Main Screen Body (pixels first, then GDI text after pixels are done!)
    if (model.screen == LauncherScreen::Home) {
        // Left navigation buttons
        for (int i = 0; i < 5; ++i) {
            const RectI &br = kHomeButtons[static_cast<std::size_t>(i)];
            const bool active = (model.screen == LauncherScreen::Home) &&
                                (model.home_cursor == i || hover_home == i);
            const bool primary = (i == 0);
            if (active) {
                cv.fill_hgrad(br.x, br.y, br.w, br.h,
                              primary ? bgra(42, 108, 214, 242) : bgra(34, 84, 176, 236),
                              primary ? bgra(24, 66, 148, 232) : bgra(16, 44, 104, 224));
                cv.stroke_rect(br.x, br.y, br.w, br.h, primary ? col_gold : col_cyan);
                cv.fill_rect(br.x, br.y, 4, br.h, col_gold);
                cv.draw_diamond(br.x + 22, br.y + br.h / 2, 5, col_gold, col_white);
            } else {
                cv.fill_vgrad(br.x, br.y, br.w, br.h,
                              primary ? bgra(24, 62, 138, 224) : bgra(14, 30, 72, 206),
                              primary ? bgra(14, 38, 92, 224) : bgra(8, 18, 46, 206));
                cv.stroke_rect(br.x, br.y, br.w, br.h, primary ? col_silver : col_inner);
                if (primary) {
                    cv.fill_rect(br.x, br.y, 4, br.h, col_cyan);
                    cv.draw_diamond(br.x + 22, br.y + br.h / 2, 5, col_cyan, col_white);
                } else {
                    cv.draw_diamond(br.x + 22, br.y + br.h / 2, 3, bgra(116, 162, 222, 220), col_silver);
                }
            }
        }

        // Right frosted overview card
        cv.draw_glass_panel(kInfoCard, bgra(14, 32, 78, 222), bgra(6, 15, 40, 232), col_silver,
                            col_inner);
        cv.fill_rect(kInfoCard.x + 20, kInfoCard.y + 106, kInfoCard.w - 40, 1, bgra(56, 98, 168, 180));
        cv.fill_rect(kInfoCard.x + 20, kInfoCard.y + 194, kInfoCard.w - 40, 1, bgra(56, 98, 168, 180));
    } else if (model.screen == LauncherScreen::Settings) {
        cv.draw_glass_panel(kSettingsPanel, bgra(14, 34, 82, 232), bgra(6, 16, 44, 240), col_silver,
                            col_inner);
        // Tab bar
        for (int t = 0; t < 3; ++t) {
            const RectI &tr = kSettingsTabs[static_cast<std::size_t>(t)];
            const bool active = (static_cast<int>(model.settings_tab) == t);
            const bool hovered = (hover_tab == t);
            if (active) {
                cv.fill_vgrad(tr.x, tr.y, tr.w, tr.h, bgra(38, 90, 182, 242), bgra(22, 54, 122, 240));
                cv.fill_rect(tr.x, tr.y + tr.h - 3, tr.w, 3, col_cyan);
                cv.fill_rect(tr.x + tr.w / 4, tr.y + tr.h - 3, tr.w / 2, 3, col_gold);
            } else {
                cv.fill_rect(tr.x, tr.y, tr.w, tr.h,
                             hovered ? bgra(22, 50, 108, 200) : bgra(10, 22, 54, 195));
                cv.stroke_rect(tr.x, tr.y, tr.w, tr.h, bgra(44, 78, 142, 160));
            }
        }
        cv.fill_rect(kSettingsPanel.x + 18, 168, kSettingsPanel.w - 36, 1, bgra(58, 102, 174, 190));

        // Setting rows
        const int rows = settings_row_count(model.settings_tab);
        for (int r = 0; r < rows; ++r) {
            const RectI rr = settings_row_rect(r);
            const bool sel = (model.settings_cursor == r || hover_settings_row == r);
            if (sel) {
                cv.fill_hgrad(rr.x, rr.y, rr.w, rr.h, bgra(38, 94, 190, 234), bgra(18, 48, 114, 212));
                cv.stroke_rect(rr.x, rr.y, rr.w, rr.h, bgra(112, 216, 255, 225));
                cv.fill_rect(rr.x, rr.y, 4, rr.h, col_gold);
                cv.draw_diamond(rr.x + 18, rr.y + rr.h / 2, 4, col_gold, col_white);
            } else {
                cv.fill_rect(rr.x, rr.y, rr.w, rr.h, bgra(12, 26, 62, 155));
                cv.stroke_rect(rr.x, rr.y, rr.w, rr.h, bgra(36, 66, 124, 140));
            }
            // Volume 10-segment visual bar on Audio row 0
            if (model.settings_tab == SettingsTab::Audio && r == 0) {
                const int segs = 10;
                const int sw = 17;
                const int gap = 4;
                const int filled = std::clamp((model.opts.volume + 5) / 10, 0, segs);
                for (int s = 0; s < segs; ++s) {
                    const int sx = kVolumeBarRect.x + s * (sw + gap);
                    const bool on = s < filled;
                    cv.fill_rect(sx, kVolumeBarRect.y + 3, sw, 18,
                                 on ? (sel ? col_gold : col_cyan) : bgra(24, 46, 88, 215));
                    if (on) cv.fill_rect(sx, kVolumeBarRect.y + 3, sw, 3, bgra(255, 255, 255, 110));
                }
            }
        }

        // Bottom Reset & Back buttons
        const bool reset_sel = hover_reset || (model.settings_cursor == rows);
        const bool back_sel = hover_back || (model.settings_cursor == rows + 1);
        cv.fill_rect(kSettingsResetBtn.x, kSettingsResetBtn.y, kSettingsResetBtn.w,
                     kSettingsResetBtn.h,
                     reset_sel ? bgra(76, 58, 18, 232) : bgra(18, 36, 78, 200));
        cv.stroke_rect(kSettingsResetBtn.x, kSettingsResetBtn.y, kSettingsResetBtn.w,
                       kSettingsResetBtn.h, reset_sel ? col_gold : col_inner);

        cv.fill_rect(kSettingsBackBtn.x, kSettingsBackBtn.y, kSettingsBackBtn.w, kSettingsBackBtn.h,
                     back_sel ? bgra(36, 86, 178, 236) : bgra(18, 36, 78, 200));
        cv.stroke_rect(kSettingsBackBtn.x, kSettingsBackBtn.y, kSettingsBackBtn.w, kSettingsBackBtn.h,
                       back_sel ? col_cyan : col_silver);
    }

    // 3. Footer Bar
    cv.fill_rect(0, 496, cv.w, 48, bgra(5, 12, 32, 232));
    cv.fill_rect(0, 495, cv.w, 1, bgra(58, 102, 174, 195));

    // 4. Setup Modal (drawn over dimmed home screen)
    if (model.screen == LauncherScreen::Setup) {
        cv.fill_rect(0, 0, cv.w, cv.h, bgra(2, 6, 18, 160));
        cv.draw_glass_panel(kSetupModal, bgra(16, 38, 92, 244), bgra(7, 18, 48, 246), col_silver,
                            col_inner);
        // Progress bar track
        const RectI bar{kSetupModal.x + 36, kSetupModal.y + 230, kSetupModal.w - 72, 20};
        cv.fill_rect(bar.x, bar.y, bar.w, bar.h, bgra(10, 22, 54, 240));
        cv.stroke_rect(bar.x, bar.y, bar.w, bar.h, col_inner);
        const int fill_w = (bar.w - 4) * std::clamp(model.setup_progress.percent, 0, 100) / 100;
        if (fill_w > 0) {
            cv.fill_hgrad(bar.x + 2, bar.y + 2, fill_w, bar.h - 4, col_cyan, col_gold);
        }
        // Cancel / Close button
        cv.fill_rect(kSetupActionBtn.x, kSetupActionBtn.y, kSetupActionBtn.w, kSetupActionBtn.h,
                     bgra(32, 68, 144, 225));
        cv.stroke_rect(kSetupActionBtn.x, kSetupActionBtn.y, kSetupActionBtn.w, kSetupActionBtn.h,
                       col_silver);
    }

    // Flush pixel writes before GDI text rendering on the DIBSection DC
    GdiFlush();

    // 5. Crisp ClearType Segoe UI Typography
    draw_text_gdi(hdc, fonts.title, {88, 14, 580, 36}, "LUNARIAN", rgb_white);
    draw_text_gdi(hdc, fonts.subtitle, {90, 50, 620, 24},
                  "Final Fantasy IV: The Complete Collection — Native PC Recompilation", rgb_cyan);
    draw_text_gdi(hdc, fonts.small, badge_rect, badge_text, badge_rgb,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (model.screen == LauncherScreen::Home) {
        const std::array<std::string, 5> labels = {
            ready ? "PLAY GAME" : (iso_ok ? "SETUP & PLAY" : "SELECT ISO & PLAY"),
            "SETTINGS",
            "SELECT ISO",
            "OPEN SAVES FOLDER",
            "EXIT",
        };
        for (int i = 0; i < 5; ++i) {
            const RectI &br = kHomeButtons[static_cast<std::size_t>(i)];
            const bool active = (model.screen == LauncherScreen::Home) &&
                                (model.home_cursor == i || hover_home == i);
            draw_text_gdi(hdc, fonts.button, {br.x + 42, br.y, br.w - 54, br.h},
                          labels[static_cast<std::size_t>(i)],
                          (i == 0 && active) ? rgb_gold : (active ? rgb_white : RGB(214, 228, 248)));
        }

        // Right Info Card
        draw_text_gdi(hdc, fonts.heading, {kInfoCard.x + 22, kInfoCard.y + 16, 480, 24},
                      "GAME SOURCE", rgb_cyan);
        if (model.iso_info.valid) {
            const std::string title_line =
                model.iso_info.title.empty() ? "FINAL FANTASY IV Complete Collection" : model.iso_info.title;
            draw_text_gdi(hdc, fonts.body, {kInfoCard.x + 22, kInfoCard.y + 44, 480, 22},
                          title_line + "  [" + model.iso_info.disc_id + "]", rgb_white);
            const std::string fname =
                shorten_middle(std::filesystem::path(model.opts.iso_path).filename().string(), 56u);
            draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 22, kInfoCard.y + 70, 480, 20},
                          fname + (ready ? "  •  Local runner built" : "  •  Ready for one-time setup"),
                          ready ? rgb_green : rgb_gold);
        } else {
            draw_text_gdi(hdc, fonts.body, {kInfoCard.x + 22, kInfoCard.y + 44, 480, 22},
                          "No ULUS-10560 PSP ISO selected yet", rgb_gold);
            draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 22, kInfoCard.y + 70, 480, 20},
                          "Click Play or Select ISO to pick your own legally dumped ISO.", rgb_muted);
        }

        // Active Profile section
        draw_text_gdi(hdc, fonts.heading, {kInfoCard.x + 22, kInfoCard.y + 116, 480, 24},
                      "ACTIVE PROFILE", rgb_cyan);
        char disp_line[180];
        std::snprintf(disp_line, sizeof(disp_line), "Display: %s (%s IR, %s %s)   •   Audio: %s",
                      model.opts.fullscreen ? "Fullscreen" : "Windowed",
                      ff4_runner::platform::internal_scale_short_label(model.opts.internal_scale),
                      ff4_runner::platform::window_scale_short_label(model.opts.scale),
                      ff4_runner::platform::scale_filter_label(model.opts.filter),
                      model.opts.muted ? "Muted" : (std::to_string(model.opts.volume) + "%").c_str());
        draw_text_gdi(hdc, fonts.body, {kInfoCard.x + 22, kInfoCard.y + 144, 480, 22}, disp_line,
                      rgb_white);

        std::string boost_line;
        if (!model.opts.has_active_boosts()) {
            boost_line = "Enhancements: 100% Authentic PSP Defaults (Encounters On, 1x EXP, 1x Gil)";
        } else {
            boost_line = "Enhancements: ";
            boost_line += model.opts.random_encounters ? "Encounters On" : "No Encounters";
            boost_line += ", EXP ";
            boost_line += ff4_runner::platform::reward_multiplier_label(model.opts.exp_multiplier);
            boost_line += ", Gil ";
            boost_line += ff4_runner::platform::reward_multiplier_label(model.opts.gil_multiplier);
            if (model.opts.speed != EmulationSpeed::Normal) {
                boost_line += ", Speed ";
                boost_line += ff4_runner::platform::emulation_speed_label(model.opts.speed);
            }
        }
        draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 22, kInfoCard.y + 168, 480, 20}, boost_line,
                      model.opts.has_active_boosts() ? rgb_gold : rgb_muted);

        // Quick Controls section
        draw_text_gdi(hdc, fonts.heading, {kInfoCard.x + 22, kInfoCard.y + 206, 480, 24},
                      "IN-GAME CONTROLS", rgb_cyan);
        draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 22, kInfoCard.y + 236, 240, 20},
                      "R3 / F10      System Overlay Menu", rgb_white);
        draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 272, kInfoCard.y + 236, 236, 20},
                      "F11 / Alt+Enter   Fullscreen", rgb_white);
        draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 22, kInfoCard.y + 260, 240, 20},
                      "F3            Cycle Speed (1x/2x/4x)", rgb_white);
        draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 272, kInfoCard.y + 260, 236, 20},
                      "F12               Screenshot", rgb_white);
        draw_text_gdi(hdc, fonts.small, {kInfoCard.x + 22, kInfoCard.y + 286, 480, 20},
                      "Supports XInput controllers and keyboard (Arrows/WASD, Z/Enter, X/Backspace).",
                      rgb_subtle);
    } else if (model.screen == LauncherScreen::Settings) {
        constexpr std::array<const char *, 3> kTabLabels = {"DISPLAY", "AUDIO", "ENHANCEMENTS"};
        for (int t = 0; t < 3; ++t) {
            const bool active = (static_cast<int>(model.settings_tab) == t);
            draw_text_gdi(hdc, fonts.heading, kSettingsTabs[static_cast<std::size_t>(t)],
                          kTabLabels[static_cast<std::size_t>(t)], active ? rgb_white : rgb_muted,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        auto draw_row_text = [&](int idx, const std::string &label, const std::string &val,
                                 bool gold_val) {
            const RectI rr = settings_row_rect(idx);
            const bool sel = (model.settings_cursor == idx || hover_settings_row == idx);
            draw_text_gdi(hdc, fonts.body, {rr.x + 34, rr.y, 440, rr.h}, label,
                          sel ? rgb_white : RGB(212, 226, 248));
            if (!val.empty()) {
                draw_text_gdi(hdc, fonts.heading, {rr.x + 480, rr.y, rr.w - 504, rr.h}, val,
                              gold_val ? rgb_gold : (sel ? rgb_cyan : rgb_muted),
                              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
        };

        if (model.settings_tab == SettingsTab::Display) {
            const std::string ir_str =
                std::string("<  ") + ff4_runner::platform::internal_scale_label(model.opts.internal_scale) + "  >";
            const std::string scale_str =
                std::string("<  ") + ff4_runner::platform::window_scale_label(model.opts.scale) + "  >";
            const char *filter_desc =
                (model.opts.filter == ScaleFilter::SharpBilinear)
                    ? "<  Sharp AA (Recommended)  >"
                    : (model.opts.filter == ScaleFilter::Linear ? "<  Linear (Smooth)  >"
                                                                : "<  Nearest (Crisp)  >");
            draw_row_text(0, "Fullscreen", model.opts.fullscreen ? "<  On  >" : "<  Off  >",
                          model.opts.fullscreen);
            draw_row_text(1, "Internal Resolution", ir_str, model.opts.internal_scale >= 4u);
            draw_row_text(2, "Window Scale", scale_str, false);
            draw_row_text(3, "Scale Filter", filter_desc,
                          model.opts.filter == ScaleFilter::SharpBilinear);
            draw_row_text(4, "Show FPS Counter", model.opts.show_fps ? "<  On  >" : "<  Off  >",
                          false);
        } else if (model.settings_tab == SettingsTab::Audio) {
            char vbuf[24];
            std::snprintf(vbuf, sizeof(vbuf), "%d%%", model.opts.volume);
            draw_row_text(0, "Master Volume", vbuf, false);
            draw_row_text(1, "Mute Audio", model.opts.muted ? "<  On  >" : "<  Off  >",
                          model.opts.muted);
            draw_text_gdi(hdc, fonts.small, {80, 294, 780, 24},
                          "Click the volume bar or use Left/Right to adjust in 10% steps.", rgb_subtle);
        } else {
            draw_row_text(0, "Fast-Forward (F3)",
                          std::string("<  ") + speed_display_name(model.opts.speed) + "  >",
                          model.opts.speed != EmulationSpeed::Normal);
            draw_row_text(1, "Random Encounters",
                          model.opts.random_encounters ? "<  On  >" : "<  Off  >",
                          !model.opts.random_encounters);
            draw_row_text(
                2, "EXP Multiplier",
                std::string("<  ") +
                    ff4_runner::platform::reward_multiplier_label(model.opts.exp_multiplier) + "  >",
                model.opts.exp_multiplier != RewardMultiplier::Normal);
            draw_row_text(
                3, "Gil Multiplier",
                std::string("<  ") +
                    ff4_runner::platform::reward_multiplier_label(model.opts.gil_multiplier) + "  >",
                model.opts.gil_multiplier != RewardMultiplier::Normal);
        }

        draw_text_gdi(hdc, fonts.small, kSettingsResetBtn, "Reset to Authentic PSP Defaults",
                      rgb_gold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        draw_text_gdi(hdc, fonts.button, kSettingsBackBtn, "Back", rgb_white,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    if (model.screen == LauncherScreen::Setup) {
        draw_text_gdi(hdc, fonts.heading, {kSetupModal.x + 28, kSetupModal.y + 18, 600, 26},
                      "ONE-TIME LOCAL SETUP", rgb_cyan);
        const std::array<const char *, 5> steps = {
            "1. Prepare portable build tools",
            "2. Extract EBOOT.BIN from your ISO",
            "3. Decrypt PSP executable (decrypt-prx.exe)",
            "4. Static recompilation (psp_recomp.exe)",
            "5. Compile and link local lunarian_runtime.exe",
        };
        for (int s = 0; s < 5; ++s) {
            const bool done = model.setup_progress.stage_index > s || model.setup_progress.succeeded;
            const bool cur = model.setup_progress.running && model.setup_progress.stage_index == s;
            const std::string prefix = done ? "[OK]  " : (cur ? "[>>]  " : "[  ]  ");
            draw_text_gdi(hdc, fonts.body, {kSetupModal.x + 38, kSetupModal.y + 54 + s * 28, 580, 24},
                          prefix + steps[static_cast<std::size_t>(s)],
                          done ? rgb_green : (cur ? rgb_gold : rgb_muted));
        }

        const std::string detail = !model.setup_progress.error.empty()
                                       ? model.setup_progress.error
                                       : (model.setup_progress.stage_title + "  —  " +
                                          model.setup_progress.detail);
        draw_text_gdi(hdc, fonts.small, {kSetupModal.x + 36, kSetupModal.y + 258, kSetupModal.w - 72, 22},
                      shorten_middle(detail, 86u),
                      model.setup_progress.error.empty() ? rgb_white : rgb_error);

        char pct_buf[16];
        std::snprintf(pct_buf, sizeof(pct_buf), "%d%%", model.setup_progress.percent);
        draw_text_gdi(hdc, fonts.small, {kSetupModal.x + 36, kSetupModal.y + 206, kSetupModal.w - 72, 20},
                      pct_buf, rgb_cyan, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        draw_text_gdi(hdc, fonts.button, kSetupActionBtn,
                      model.setup_progress.running ? "Cancel" : "Back", rgb_white,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // Footer text
    const std::string left_footer =
        model.status_banner.empty()
            ? "Settings saved to " + shorten_middle(model.paths.ini_path.string(), 48u)
            : shorten_middle(model.status_banner, 58u);
    draw_text_gdi(hdc, fonts.small, {24, 502, 500, 36}, left_footer,
                  model.status_is_error ? rgb_error : rgb_muted);
    draw_text_gdi(hdc, fonts.small, {530, 502, 406, 36},
                  "Mouse / D-Pad: Move  •  A / Click: Select  •  B / Esc: Back", rgb_subtle,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

bool pick_iso_file_dialog(HWND owner, std::filesystem::path &out_path) {
    wchar_t file_buf[4096]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"PSP ISO Images (*.iso)\0*.iso\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = static_cast<DWORD>(std::size(file_buf));
    ofn.lpstrTitle = L"Select Final Fantasy IV Complete Collection (USA ULUS-10560) ISO";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ofn)) return false;
    out_path = std::filesystem::path(file_buf);
    return true;
}

void open_saves_folder_explorer(HWND owner, const LauncherPaths &paths) {
    const auto save_dir = paths.ms0_dir / "PSP/SAVEDATA";
    std::error_code ec;
    std::filesystem::create_directories(save_dir, ec);
    ShellExecuteW(owner, L"open", save_dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
#endif

} // namespace

int settings_row_count(SettingsTab tab) noexcept {
    switch (tab) {
    case SettingsTab::Display: return 5;
    case SettingsTab::Audio: return 2;
    case SettingsTab::Enhancements: return 4;
    default: return 0;
    }
}

void load_iso_into_model(LauncherModel &model, const std::filesystem::path &iso_path,
                         bool persist_ini) {
    model.iso_info = inspect_ff4_iso(iso_path);
    model.backdrop_pic1 = {};
    if (!model.iso_info.valid) {
        model.status_banner = model.iso_info.error;
        model.status_is_error = true;
        return;
    }

    model.opts.iso_path = iso_path.string();
    if (persist_ini && !model.paths.ini_path.empty()) {
        (void)ff4_runner::platform::save_host_options_file(model.paths.ini_path, model.opts);
    }

    if (model.iso_info.has_pic1) {
        std::vector<std::uint8_t> png_bytes;
        if (extract_iso_file_bytes(iso_path, "PSP_GAME/PIC1.PNG", png_bytes)) {
            RgbaImage decoded{};
            if (decode_png_rgba_wic(png_bytes, decoded)) {
                model.backdrop_pic1 = resize_rgba_bilinear(decoded, kLauncherWidth, kLauncherHeight);
            }
        }
    }

    model.status_banner = "Verified " + model.iso_info.disc_id + " ISO" +
                          (!model.backdrop_pic1.empty() ? " (PIC1.PNG backdrop loaded)" : "");
    model.status_is_error = false;
}

void adjust_setting_row(LauncherModel &model, int row, int dir, bool is_confirm) {
    auto &o = model.opts;
    bool changed = false;

    if (model.settings_tab == SettingsTab::Display) {
        switch (row) {
        case 0:
            o.fullscreen = !o.fullscreen;
            changed = true;
            break;
        case 1:
            o.internal_scale = ff4_runner::platform::step_internal_scale(o.internal_scale, dir < 0 ? -1 : 1);
            changed = true;
            break;
        case 2: {
            int s = static_cast<int>(ff4_runner::platform::clamp_window_scale(o.scale));
            constexpr int kMin = static_cast<int>(ff4_runner::platform::kMinWindowScale);
            constexpr int kMax = static_cast<int>(ff4_runner::platform::kMaxWindowScale);
            s = (dir < 0) ? (s <= kMin ? kMax : s - 1) : (s >= kMax ? kMin : s + 1);
            o.scale = static_cast<std::uint32_t>(s);
            changed = true;
            break;
        }
        case 3:
            o.filter = ff4_runner::platform::step_scale_filter(o.filter, dir < 0 ? -1 : 1);
            changed = true;
            break;
        case 4:
            o.show_fps = !o.show_fps;
            changed = true;
            break;
        default:
            break;
        }
    } else if (model.settings_tab == SettingsTab::Audio) {
        switch (row) {
        case 0: {
            const std::int32_t rounded = ((o.volume + 5) / 10) * 10;
            if (dir < 0) {
                o.volume = ff4_runner::platform::clamp_volume(rounded - 10);
            } else if (is_confirm && rounded >= 100) {
                o.volume = 0;
            } else {
                o.volume = ff4_runner::platform::clamp_volume(rounded + 10);
                if (o.volume > 0) o.muted = false;
            }
            changed = true;
            break;
        }
        case 1:
            o.muted = !o.muted;
            changed = true;
            break;
        default:
            break;
        }
    } else if (model.settings_tab == SettingsTab::Enhancements) {
        switch (row) {
        case 0:
            o.speed = step_speed(o.speed, dir < 0 ? -1 : 1);
            if (o.speed != EmulationSpeed::Normal) o.last_fast_speed = o.speed;
            changed = true;
            break;
        case 1:
            o.random_encounters = !o.random_encounters;
            changed = true;
            break;
        case 2:
            o.exp_multiplier = step_mult(o.exp_multiplier, dir < 0 ? -1 : 1);
            changed = true;
            break;
        case 3:
            o.gil_multiplier = step_mult(o.gil_multiplier, dir < 0 ? -1 : 1);
            changed = true;
            break;
        default:
            break;
        }
    }

    if (changed) {
        o.sanitize();
        if (!model.paths.ini_path.empty()) {
            (void)ff4_runner::platform::save_host_options_file(model.paths.ini_path, o);
        }
        model.status_banner = "Saved settings to lunarian.ini";
        model.status_is_error = false;
    }
}

bool render_launcher_frame_rgba(const LauncherModel &model, std::vector<std::uint32_t> &out_rgba) {
#if !defined(_WIN32)
    (void)model;
    out_rgba.clear();
    return false;
#else
    HDC screen_dc = GetDC(nullptr);
    HDC mem_dc = CreateCompatibleDC(screen_dc);
    ReleaseDC(nullptr, screen_dc);
    if (!mem_dc) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = static_cast<LONG>(kLauncherWidth);
    bmi.bmiHeader.biHeight = -static_cast<LONG>(kLauncherHeight);
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0u);
    if (!bmp || !bits) {
        DeleteDC(mem_dc);
        return false;
    }
    HGDIOBJ prev_bmp = SelectObject(mem_dc, bmp);

    FontPack fonts;
    fonts.create();
    render_launcher_onto_dc(mem_dc, static_cast<std::uint32_t *>(bits), fonts, model, -1, -1, -1,
                            false, false);
    fonts.destroy();

    const std::size_t n = static_cast<std::size_t>(kLauncherWidth) * kLauncherHeight;
    out_rgba.resize(n);
    const auto *src = static_cast<const std::uint32_t *>(bits);
    for (std::size_t i = 0; i < n; ++i) {
        // DIBSection BGRA -> 0xAABBGGRR RGBA (force opaque alpha for PNG output)
        const std::uint32_t p = src[i];
        const std::uint32_t b = p & 0xFFu;
        const std::uint32_t g = (p >> 8u) & 0xFFu;
        const std::uint32_t r = (p >> 16u) & 0xFFu;
        out_rgba[i] = 0xFF000000u | r | (g << 8u) | (b << 16u);
    }

    SelectObject(mem_dc, prev_bmp);
    DeleteObject(bmp);
    DeleteDC(mem_dc);
    return true;
#endif
}

int run_launcher_window(LauncherModel &model) {
#if !defined(_WIN32)
    (void)model;
    return 1;
#else
    struct WindowApp {
        LauncherModel *model{nullptr};
        SetupPipeline pipeline;
        FontPack fonts;
        HDC mem_dc{nullptr};
        HBITMAP dib_bmp{nullptr};
        HGDIOBJ prev_bmp{nullptr};
        std::uint32_t *dib_bits{nullptr};

        int hover_home{-1};
        int hover_settings_row{-1};
        int hover_tab{-1};
        bool hover_reset{false};
        bool hover_back{false};
        bool launch_after_setup{false};

        std::uint16_t prev_pad{0u};
        int prev_stick_dir{0};

        void redraw(HWND hwnd) {
            if (!mem_dc || !dib_bits) return;
            render_launcher_onto_dc(mem_dc, dib_bits, fonts, *model, hover_home, hover_settings_row,
                                    hover_tab, hover_reset, hover_back);
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        void trigger_play(HWND hwnd) {
            if (!model->iso_info.valid) {
                std::filesystem::path chosen;
                if (!pick_iso_file_dialog(hwnd, chosen)) return;
                load_iso_into_model(*model, chosen, true);
                if (!model->iso_info.valid) {
                    redraw(hwnd);
                    return;
                }
            }
            if (model->paths.runner_ready()) {
                std::string err;
                if (launch_runner_process(model->paths, model->opts.iso_path, err)) {
                    PostMessageA(hwnd, WM_CLOSE, 0, 0);
                } else {
                    model->status_banner = err;
                    model->status_is_error = true;
                    redraw(hwnd);
                }
                return;
            }
            // Start one-time setup!
            launch_after_setup = true;
            model->screen = LauncherScreen::Setup;
            pipeline.start(model->paths, model->opts.iso_path);
            model->setup_progress = pipeline.snapshot();
            redraw(hwnd);
        }

        void activate_home_item(HWND hwnd, int idx) {
            switch (idx) {
            case 0:
                trigger_play(hwnd);
                break;
            case 1:
                model->screen = LauncherScreen::Settings;
                model->settings_cursor = 0;
                redraw(hwnd);
                break;
            case 2: {
                std::filesystem::path chosen;
                if (pick_iso_file_dialog(hwnd, chosen)) {
                    load_iso_into_model(*model, chosen, true);
                    redraw(hwnd);
                }
                break;
            }
            case 3:
                open_saves_folder_explorer(hwnd, model->paths);
                model->status_banner = "Opened saves folder";
                model->status_is_error = false;
                redraw(hwnd);
                break;
            case 4:
                PostMessageA(hwnd, WM_CLOSE, 0, 0);
                break;
            default:
                break;
            }
        }

        void handle_nav(HWND hwnd, int dy, int dx, int tab_delta, bool confirm, bool cancel) {
            if (model->screen == LauncherScreen::Setup) {
                if (cancel || confirm) {
                    if (model->setup_progress.running) {
                        pipeline.cancel();
                    } else {
                        model->screen = LauncherScreen::Home;
                        redraw(hwnd);
                    }
                }
                return;
            }

            if (model->screen == LauncherScreen::Home) {
                if (dy != 0) {
                    model->home_cursor = (model->home_cursor + dy + 5) % 5;
                    redraw(hwnd);
                } else if (confirm) {
                    activate_home_item(hwnd, model->home_cursor);
                } else if (cancel) {
                    PostMessageA(hwnd, WM_CLOSE, 0, 0);
                }
                return;
            }

            // Settings screen
            if (cancel) {
                model->screen = LauncherScreen::Home;
                redraw(hwnd);
                return;
            }
            if (tab_delta != 0) {
                const int next = (static_cast<int>(model->settings_tab) + tab_delta + 3) % 3;
                model->settings_tab = static_cast<SettingsTab>(next);
                model->settings_cursor = 0;
                redraw(hwnd);
                return;
            }
            const int rows = settings_row_count(model->settings_tab);
            const int total_items = rows + 2; // rows + Reset + Back
            if (dy != 0) {
                model->settings_cursor = (model->settings_cursor + dy + total_items) % total_items;
                redraw(hwnd);
                return;
            }
            if (model->settings_cursor < rows && (dx != 0 || confirm)) {
                adjust_setting_row(*model, model->settings_cursor, dx != 0 ? dx : 1, confirm);
                redraw(hwnd);
            } else if (model->settings_cursor == rows && confirm) {
                model->opts.reset_authentic_defaults();
                if (!model->paths.ini_path.empty()) {
                    (void)ff4_runner::platform::save_host_options_file(model->paths.ini_path,
                                                                       model->opts);
                }
                model->status_banner = "Restored authentic PSP defaults";
                model->status_is_error = false;
                redraw(hwnd);
            } else if (model->settings_cursor == rows + 1 && confirm) {
                model->screen = LauncherScreen::Home;
                redraw(hwnd);
            }
        }

        void poll_xinput_tick(HWND hwnd) {
            if (GetForegroundWindow() != hwnd) return;
            auto xget = load_xinput();
            if (!xget) return;
            XInputState st{};
            if (xget(0u, &st) != 0u) return;

            const std::uint16_t b = st.gamepad.buttons;
            const std::uint16_t edge = static_cast<std::uint16_t>(b & ~prev_pad);
            prev_pad = b;

            int stick = 0;
            if (st.gamepad.ly > 18000) stick = 1;
            else if (st.gamepad.ly < -18000) stick = 2;
            else if (st.gamepad.lx < -18000) stick = 3;
            else if (st.gamepad.lx > 18000) stick = 4;
            const int stick_edge = (stick != prev_stick_dir) ? stick : 0;
            prev_stick_dir = stick;

            int dy = 0;
            int dx = 0;
            int tab = 0;
            if ((edge & 0x0001u) || stick_edge == 1) dy = -1;
            if ((edge & 0x0002u) || stick_edge == 2) dy = 1;
            if ((edge & 0x0004u) || stick_edge == 3) dx = -1;
            if ((edge & 0x0008u) || stick_edge == 4) dx = 1;
            if (edge & 0x0100u) tab = -1;
            if (edge & 0x0200u) tab = 1;
            const bool confirm = (edge & 0x1000u) != 0u;
            const bool cancel = (edge & 0x2000u) != 0u;
            if (dy != 0 || dx != 0 || tab != 0 || confirm || cancel) {
                handle_nav(hwnd, dy, dx, tab, confirm, cancel);
            }
        }

        static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
            auto *app = reinterpret_cast<WindowApp *>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
            switch (msg) {
            case WM_NCCREATE: {
                auto *cs = reinterpret_cast<CREATESTRUCTA *>(lp);
                SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
                return DefWindowProcA(hwnd, msg, wp, lp);
            }
            case WM_TIMER:
                if (app) {
                    app->poll_xinput_tick(hwnd);
                    if (app->model->screen == LauncherScreen::Setup) {
                        const auto snap = app->pipeline.snapshot();
                        const bool changed = snap.percent != app->model->setup_progress.percent ||
                                             snap.stage_index != app->model->setup_progress.stage_index ||
                                             snap.detail != app->model->setup_progress.detail ||
                                             snap.finished != app->model->setup_progress.finished ||
                                             snap.error != app->model->setup_progress.error;
                        app->model->setup_progress = snap;
                        if (changed) app->redraw(hwnd);
                        if (snap.finished && snap.succeeded && app->launch_after_setup) {
                            app->launch_after_setup = false;
                            std::string err;
                            if (launch_runner_process(app->model->paths, app->model->opts.iso_path,
                                                      err)) {
                                PostMessageA(hwnd, WM_CLOSE, 0, 0);
                            } else {
                                app->model->setup_progress.error = err;
                                app->redraw(hwnd);
                            }
                        }
                    }
                }
                return 0;
            case WM_MOUSEMOVE:
                if (app) {
                    const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    const int prev_h = app->hover_home;
                    const int prev_sr = app->hover_settings_row;
                    const int prev_t = app->hover_tab;
                    const bool prev_rst = app->hover_reset;
                    const bool prev_bk = app->hover_back;

                    app->hover_home = -1;
                    app->hover_settings_row = -1;
                    app->hover_tab = -1;
                    app->hover_reset = false;
                    app->hover_back = false;

                    if (app->model->screen == LauncherScreen::Home) {
                        for (int i = 0; i < 5; ++i) {
                            if (kHomeButtons[static_cast<std::size_t>(i)].contains(mx, my)) {
                                app->hover_home = i;
                                app->model->home_cursor = i;
                                break;
                            }
                        }
                    } else if (app->model->screen == LauncherScreen::Settings) {
                        for (int t = 0; t < 3; ++t) {
                            if (kSettingsTabs[static_cast<std::size_t>(t)].contains(mx, my)) {
                                app->hover_tab = t;
                                break;
                            }
                        }
                        const int rows = settings_row_count(app->model->settings_tab);
                        for (int r = 0; r < rows; ++r) {
                            if (settings_row_rect(r).contains(mx, my)) {
                                app->hover_settings_row = r;
                                app->model->settings_cursor = r;
                                break;
                            }
                        }
                        app->hover_reset = kSettingsResetBtn.contains(mx, my);
                        app->hover_back = kSettingsBackBtn.contains(mx, my);
                    }
                    if (prev_h != app->hover_home || prev_sr != app->hover_settings_row ||
                        prev_t != app->hover_tab || prev_rst != app->hover_reset ||
                        prev_bk != app->hover_back) {
                        app->redraw(hwnd);
                    }
                }
                return 0;
            case WM_LBUTTONDOWN:
                if (app) {
                    const int mx = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int my = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    if (app->model->screen == LauncherScreen::Home) {
                        for (int i = 0; i < 5; ++i) {
                            if (kHomeButtons[static_cast<std::size_t>(i)].contains(mx, my)) {
                                app->model->home_cursor = i;
                                app->activate_home_item(hwnd, i);
                                break;
                            }
                        }
                    } else if (app->model->screen == LauncherScreen::Settings) {
                        for (int t = 0; t < 3; ++t) {
                            if (kSettingsTabs[static_cast<std::size_t>(t)].contains(mx, my)) {
                                app->model->settings_tab = static_cast<SettingsTab>(t);
                                app->model->settings_cursor = 0;
                                app->redraw(hwnd);
                                return 0;
                            }
                        }
                        const int rows = settings_row_count(app->model->settings_tab);
                        for (int r = 0; r < rows; ++r) {
                            const RectI rr = settings_row_rect(r);
                            if (rr.contains(mx, my)) {
                                app->model->settings_cursor = r;
                                if (app->model->settings_tab == SettingsTab::Audio && r == 0 &&
                                    kVolumeBarRect.contains(mx, my)) {
                                    const int pct =
                                        std::clamp(((mx - kVolumeBarRect.x) * 100) / kVolumeBarRect.w + 5,
                                                   0, 100);
                                    app->model->opts.volume = ((pct + 5) / 10) * 10;
                                    if (app->model->opts.volume > 0) app->model->opts.muted = false;
                                    if (!app->model->paths.ini_path.empty()) {
                                        (void)ff4_runner::platform::save_host_options_file(
                                            app->model->paths.ini_path, app->model->opts);
                                    }
                                    app->model->status_banner = "Saved settings to lunarian.ini";
                                    app->model->status_is_error = false;
                                } else {
                                    const int dir = (mx < rr.x + rr.w - 130 && mx > rr.x + rr.w - 240)
                                                        ? -1
                                                        : 1;
                                    adjust_setting_row(*app->model, r, dir, true);
                                }
                                app->redraw(hwnd);
                                return 0;
                            }
                        }
                        if (kSettingsResetBtn.contains(mx, my)) {
                            app->model->opts.reset_authentic_defaults();
                            if (!app->model->paths.ini_path.empty()) {
                                (void)ff4_runner::platform::save_host_options_file(
                                    app->model->paths.ini_path, app->model->opts);
                            }
                            app->model->status_banner = "Restored authentic PSP defaults";
                            app->model->status_is_error = false;
                            app->redraw(hwnd);
                        } else if (kSettingsBackBtn.contains(mx, my)) {
                            app->model->screen = LauncherScreen::Home;
                            app->redraw(hwnd);
                        }
                    } else if (app->model->screen == LauncherScreen::Setup) {
                        if (kSetupActionBtn.contains(mx, my)) {
                            if (app->model->setup_progress.running) {
                                app->pipeline.cancel();
                            } else {
                                app->model->screen = LauncherScreen::Home;
                                app->redraw(hwnd);
                            }
                        }
                    }
                }
                return 0;
            case WM_KEYDOWN:
                if (app) {
                    if (wp == VK_UP || wp == 'W') app->handle_nav(hwnd, -1, 0, 0, false, false);
                    else if (wp == VK_DOWN || wp == 'S') app->handle_nav(hwnd, 1, 0, 0, false, false);
                    else if (wp == VK_LEFT || wp == 'A') app->handle_nav(hwnd, 0, -1, 0, false, false);
                    else if (wp == VK_RIGHT || wp == 'D') app->handle_nav(hwnd, 0, 1, 0, false, false);
                    else if (wp == 'Q') app->handle_nav(hwnd, 0, 0, -1, false, false);
                    else if (wp == 'E') app->handle_nav(hwnd, 0, 0, 1, false, false);
                    else if (wp == VK_RETURN || wp == VK_SPACE || wp == 'Z')
                        app->handle_nav(hwnd, 0, 0, 0, true, false);
                    else if (wp == VK_ESCAPE || wp == VK_BACK || wp == 'X')
                        app->handle_nav(hwnd, 0, 0, 0, false, true);
                    return 0;
                }
                break;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                if (app && app->mem_dc) {
                    BitBlt(hdc, 0, 0, static_cast<int>(kLauncherWidth),
                           static_cast<int>(kLauncherHeight), app->mem_dc, 0, 0, SRCCOPY);
                }
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_DESTROY:
                KillTimer(hwnd, 1u);
                PostQuitMessage(0);
                return 0;
            default:
                break;
            }
            return DefWindowProcA(hwnd, msg, wp, lp);
        }
    };

    WindowApp app;
    app.model = &model;

    HINSTANCE hinst = GetModuleHandleA(nullptr);
    WNDCLASSA wc{};
    wc.lpfnWndProc = &WindowApp::wnd_proc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.lpszClassName = "FF4RecompLauncherWindow";
    RegisterClassA(&wc);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc{0, 0, static_cast<LONG>(kLauncherWidth), static_cast<LONG>(kLauncherHeight)};
    AdjustWindowRect(&rc, style, FALSE);
    const int win_w = rc.right - rc.left;
    const int win_h = rc.bottom - rc.top;
    const int sx = std::max(0, (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2);
    const int sy = std::max(0, (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2);

    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "Lunarian", style, sx, sy, win_w,
                                win_h, nullptr, nullptr, hinst, &app);
    if (!hwnd) return 1;

    HDC screen_dc = GetDC(hwnd);
    app.mem_dc = CreateCompatibleDC(screen_dc);
    ReleaseDC(hwnd, screen_dc);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = static_cast<LONG>(kLauncherWidth);
    bmi.bmiHeader.biHeight = -static_cast<LONG>(kLauncherHeight);
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    app.dib_bmp = CreateDIBSection(app.mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0u);
    app.dib_bits = static_cast<std::uint32_t *>(bits);
    app.prev_bmp = SelectObject(app.mem_dc, app.dib_bmp);
    app.fonts.create();

    app.redraw(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetTimer(hwnd, 1u, 16u, nullptr);

    MSG msg{};
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    app.pipeline.cancel();
    app.pipeline.wait();
    app.fonts.destroy();
    if (app.mem_dc) {
        if (app.prev_bmp) SelectObject(app.mem_dc, app.prev_bmp);
        if (app.dib_bmp) DeleteObject(app.dib_bmp);
        DeleteDC(app.mem_dc);
    }
    return 0;
#endif
}

} // namespace ff4_launcher
