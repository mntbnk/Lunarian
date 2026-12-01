// Optional native Win32 presentation window & live keyboard/XInput polling.
// Adapted from VCS's MIT-licensed display window
// (external/framework-1/profiles/vcs/host/display_window.cpp, MIT License).
#include "display_window.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ff4_runner::platform {
namespace {

constexpr std::uint32_t kPspSelect = 0x000001u;
constexpr std::uint32_t kPspStart = 0x000008u;
constexpr std::uint32_t kPspUp = 0x000010u;
constexpr std::uint32_t kPspRight = 0x000020u;
constexpr std::uint32_t kPspDown = 0x000040u;
constexpr std::uint32_t kPspLeft = 0x000080u;
constexpr std::uint32_t kPspLTrigger = 0x000100u;
constexpr std::uint32_t kPspRTrigger = 0x000200u;
constexpr std::uint32_t kPspTriangle = 0x001000u;
constexpr std::uint32_t kPspCircle = 0x002000u;
constexpr std::uint32_t kPspCross = 0x004000u;
constexpr std::uint32_t kPspSquare = 0x008000u;

constexpr UINT kMsgPresent = WM_APP + 1u;
constexpr UINT kMsgTitle = WM_APP + 2u;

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

bool key_down(int vk) noexcept { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

} // namespace

struct DisplayWindow::Impl {
    std::thread ui_thread;
    std::mutex mutex;
    std::condition_variable ready_cv;
    std::vector<std::uint32_t> bgra_pixels; // 0x00RRGGBB top-down for StretchDIBits
    std::uint32_t width{480u};
    std::uint32_t height{272u};
    std::uint32_t scale{2u};
    std::string title;
    std::atomic<HWND> hwnd{nullptr};
    std::atomic<bool> ready{false};
    std::atomic<bool> focused{false};
    std::atomic<bool> close_req{false};

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        switch (msg) {
        case WM_NCCREATE: {
            auto *cs = reinterpret_cast<CREATESTRUCTA *>(lp);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcA(hwnd, msg, wp, lp);
        }
        case WM_SETFOCUS:
            if (self) self->focused.store(true, std::memory_order_relaxed);
            return 0;
        case WM_KILLFOCUS:
            if (self) self->focused.store(false, std::memory_order_relaxed);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && self) {
                self->close_req.store(true, std::memory_order_relaxed);
                PostQuitMessage(0);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (self) self->close_req.store(true, std::memory_order_relaxed);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (self) self->close_req.store(true, std::memory_order_relaxed);
            PostQuitMessage(0);
            return 0;
        case kMsgPresent:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case kMsgTitle:
            if (self) {
                std::lock_guard<std::mutex> lock(self->mutex);
                SetWindowTextA(hwnd, self->title.c_str());
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT client{};
            GetClientRect(hwnd, &client);
            const int cw = std::max<int>(1, client.right - client.left);
            const int ch = std::max<int>(1, client.bottom - client.top);
            if (self) {
                std::lock_guard<std::mutex> lock(self->mutex);
                if (!self->bgra_pixels.empty()) {
                    BITMAPINFO bmi{};
                    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                    bmi.bmiHeader.biWidth = static_cast<LONG>(self->width);
                    bmi.bmiHeader.biHeight = -static_cast<LONG>(self->height); // top-down
                    bmi.bmiHeader.biPlanes = 1;
                    bmi.bmiHeader.biBitCount = 32;
                    bmi.bmiHeader.biCompression = BI_RGB;
                    SetStretchBltMode(hdc, COLORONCOLOR);
                    StretchDIBits(hdc, 0, 0, cw, ch, 0, 0, static_cast<int>(self->width),
                                  static_cast<int>(self->height), self->bgra_pixels.data(), &bmi,
                                  DIB_RGB_COLORS, SRCCOPY);
                } else {
                    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
                    FillRect(hdc, &client, black);
                }
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        default:
            break;
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    }

    void run_loop() {
        HINSTANCE hinst = GetModuleHandleA(nullptr);
        WNDCLASSA wc{};
        wc.lpfnWndProc = &Impl::wnd_proc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = "FF4RecompDisplayWindow";
        RegisterClassA(&wc);

        const int w = static_cast<int>(480u * scale);
        const int h = static_cast<int>(272u * scale);
        RECT rc{0, 0, w, h};
        const DWORD style = WS_OVERLAPPEDWINDOW;
        AdjustWindowRect(&rc, style, FALSE);

        HWND win = CreateWindowExA(0, wc.lpszClassName, title.c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT,
                                   rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hinst, this);
        hwnd.store(win, std::memory_order_release);
        if (win != nullptr) {
            ShowWindow(win, SW_SHOW);
            UpdateWindow(win);
            focused.store(GetForegroundWindow() == win, std::memory_order_relaxed);
        } else {
            close_req.store(true, std::memory_order_relaxed);
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            ready.store(true, std::memory_order_release);
        }
        ready_cv.notify_all();

        MSG msg{};
        while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        hwnd.store(nullptr, std::memory_order_release);
    }
};

DisplayWindow::~DisplayWindow() { shutdown(); }

bool DisplayWindow::start(std::uint32_t scale, const std::string &title) {
    shutdown();
    impl_ = new Impl();
    impl_->scale = std::clamp<std::uint32_t>(scale, 1u, 6u);
    impl_->title = title;
    impl_->ui_thread = std::thread([this]() { impl_->run_loop(); });
    std::unique_lock<std::mutex> lock(impl_->mutex);
    impl_->ready_cv.wait(lock, [this]() { return impl_->ready.load(std::memory_order_acquire); });
    return impl_->hwnd.load(std::memory_order_acquire) != nullptr;
}

void DisplayWindow::present_rgba(const std::vector<std::uint32_t> &rgba, std::uint32_t width,
                                 std::uint32_t height) {
    if (!impl_) return;
    HWND win = impl_->hwnd.load(std::memory_order_acquire);
    if (!win) return;
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->width = width;
        impl_->height = height;
        impl_->bgra_pixels.resize(rgba.size());
        for (std::size_t i = 0; i < rgba.size(); ++i) {
            const std::uint32_t p = rgba[i]; // 0xAABBGGRR
            const std::uint32_t r = p & 0xFFu;
            const std::uint32_t g = (p >> 8u) & 0xFFu;
            const std::uint32_t b = (p >> 16u) & 0xFFu;
            impl_->bgra_pixels[i] = (r << 16u) | (g << 8u) | b; // Win32 0x00RRGGBB
        }
    }
    PostMessageA(win, kMsgPresent, 0, 0);
}

void DisplayWindow::set_title(const std::string &title) {
    if (!impl_) return;
    HWND win = impl_->hwnd.load(std::memory_order_acquire);
    if (!win) return;
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->title = title;
    }
    PostMessageA(win, kMsgTitle, 0, 0);
}

LiveInput DisplayWindow::poll_input() const noexcept {
    LiveInput out{};
    if (!impl_ || !impl_->focused.load(std::memory_order_relaxed)) return out;

    if (key_down(VK_UP) || key_down('W')) out.buttons |= kPspUp;
    if (key_down(VK_DOWN) || key_down('S')) out.buttons |= kPspDown;
    if (key_down(VK_LEFT) || key_down('A')) out.buttons |= kPspLeft;
    if (key_down(VK_RIGHT) || key_down('D')) out.buttons |= kPspRight;
    if (key_down('Z') || key_down(VK_RETURN) || key_down(VK_SPACE)) out.buttons |= kPspCross;
    if (key_down('X') || key_down(VK_BACK)) out.buttons |= kPspCircle;
    if (key_down('C')) out.buttons |= kPspSquare;
    if (key_down('V')) out.buttons |= kPspTriangle;
    if (key_down('Q')) out.buttons |= kPspLTrigger;
    if (key_down('E')) out.buttons |= kPspRTrigger;
    if (key_down(VK_TAB)) out.buttons |= kPspSelect;
    if (key_down('P') || key_down(VK_SHIFT)) out.buttons |= kPspStart;

    if (auto xget = load_xinput()) {
        XInputState st{};
        if (xget(0u, &st) == 0u) {
            const auto b = st.gamepad.buttons;
            if (b & 0x0001u) out.buttons |= kPspUp;
            if (b & 0x0002u) out.buttons |= kPspDown;
            if (b & 0x0004u) out.buttons |= kPspLeft;
            if (b & 0x0008u) out.buttons |= kPspRight;
            if (b & 0x0010u) out.buttons |= kPspStart;
            if (b & 0x0020u) out.buttons |= kPspSelect;
            if (b & 0x0100u) out.buttons |= kPspLTrigger;
            if (b & 0x0200u) out.buttons |= kPspRTrigger;
            if (b & 0x1000u) out.buttons |= kPspCross;
            if (b & 0x2000u) out.buttons |= kPspCircle;
            if (b & 0x4000u) out.buttons |= kPspSquare;
            if (b & 0x8000u) out.buttons |= kPspTriangle;
            const auto axis = [](std::int16_t raw, bool invert) noexcept -> std::uint8_t {
                int v = static_cast<int>(raw);
                if (std::abs(v) < 6000) return 128u;
                if (invert) v = -v;
                return static_cast<std::uint8_t>(std::clamp((v + 32768) >> 8, 0, 255));
            };
            out.lx = axis(st.gamepad.lx, false);
            out.ly = axis(st.gamepad.ly, true);
        }
    }
    return out;
}

bool DisplayWindow::close_requested() const noexcept {
    return impl_ != nullptr && impl_->close_req.load(std::memory_order_relaxed);
}

bool DisplayWindow::active() const noexcept {
    return impl_ != nullptr && impl_->hwnd.load(std::memory_order_acquire) != nullptr;
}

void DisplayWindow::shutdown() {
    if (!impl_) return;
    if (HWND win = impl_->hwnd.load(std::memory_order_acquire)) PostMessageA(win, WM_CLOSE, 0, 0);
    if (impl_->ui_thread.joinable()) impl_->ui_thread.join();
    delete impl_;
    impl_ = nullptr;
}

} // namespace ff4_runner::platform

#else

namespace ff4_runner::platform {
struct DisplayWindow::Impl {};
DisplayWindow::~DisplayWindow() = default;
bool DisplayWindow::start(std::uint32_t, const std::string &) { return false; }
void DisplayWindow::present_rgba(const std::vector<std::uint32_t> &, std::uint32_t, std::uint32_t) {}
void DisplayWindow::set_title(const std::string &) {}
LiveInput DisplayWindow::poll_input() const noexcept { return {}; }
bool DisplayWindow::close_requested() const noexcept { return false; }
bool DisplayWindow::active() const noexcept { return false; }
void DisplayWindow::shutdown() {}
} // namespace ff4_runner::platform

#endif
