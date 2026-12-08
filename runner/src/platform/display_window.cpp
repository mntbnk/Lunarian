// Optional native Win32 presentation window, live Options menu bar, and
// keyboard/XInput polling for FF4-Recomp.
// Adapted from VCS's MIT-licensed display window
// (external/framework-1/profiles/vcs/host/display_window.cpp, MIT License).
#include "display_window.hpp"

#include "platform/overlay_menu.hpp"
#include "platform/sharp_scaler.hpp"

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
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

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
constexpr UINT kMsgApplyOptions = WM_APP + 3u;

constexpr WPARAM kApplyFullscreenBit = 1u << 0u;
constexpr WPARAM kApplyScaleBit = 1u << 1u;

enum MenuCommand : UINT {
    kCmdDisplayFullscreen = 1001,
    kCmdDisplayScale1 = 1011,
    kCmdDisplayScale2 = 1012,
    kCmdDisplayScale3 = 1013,
    kCmdDisplayScale4 = 1014,
    kCmdDisplayScale1440p = 1015,
    kCmdDisplayScale4K = 1016,
    kCmdDisplayIntScale1 = 1041,
    kCmdDisplayIntScale2 = 1042,
    kCmdDisplayIntScale3 = 1043,
    kCmdDisplayIntScale4 = 1044,
    kCmdDisplayIntScale5 = 1045,
    kCmdDisplayIntScale8 = 1046,
    kCmdDisplayFilterNearest = 1020,
    kCmdDisplayFilterSharp = 1021,
    kCmdDisplayFilterLinear = 1022,
    kCmdDisplayShowFps = 1030,

    kCmdAudioMute = 1101,
    kCmdAudioVol25 = 1111,
    kCmdAudioVol50 = 1112,
    kCmdAudioVol75 = 1113,
    kCmdAudioVol100 = 1114,
    kCmdAudioVolDown = 1120,
    kCmdAudioVolUp = 1121,

    kCmdBoostRandomEncounters = 1150,
    kCmdBoostExp0 = 1160,
    kCmdBoostExpHalf = 1161,
    kCmdBoostExp1 = 1162,
    kCmdBoostExp2 = 1163,
    kCmdBoostExp4 = 1164,
    kCmdBoostGil0 = 1170,
    kCmdBoostGilHalf = 1171,
    kCmdBoostGil1 = 1172,
    kCmdBoostGil2 = 1173,
    kCmdBoostGil4 = 1174,
    kCmdBoostResetDefaults = 1190,

    kCmdEmuOverlayMenu = 1200,
    kCmdEmuPause = 1201,
    kCmdEmuSpeed1x = 1211,
    kCmdEmuSpeed2x = 1212,
    kCmdEmuSpeed4x = 1213,
    kCmdEmuSpeedUncapped = 1214,
    kCmdEmuFastToggle = 1215,
    kCmdEmuScreenshot = 1220,
    kCmdEmuCaptureGe = 1221,
    kCmdEmuOpenSaves = 1222,
    kCmdEmuExit = 1299,
};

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

// Opt into Windows Per-Monitor-V2 DPI awareness so 1440p/4K displays render true 1:1 native
// pixels without Windows DPI bitmap stretching or window clipping.
void enable_process_dpi_awareness() noexcept {
    static std::atomic<bool> done{false};
    if (done.exchange(true, std::memory_order_acq_rel)) return;

    if (HMODULE user32 = GetModuleHandleA("user32.dll")) {
        using PfnSetProcessDpiAwarenessContext = BOOL(WINAPI *)(HANDLE);
        void *raw = reinterpret_cast<void *>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (raw != nullptr) {
            auto fn = reinterpret_cast<PfnSetProcessDpiAwarenessContext>(raw);
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (DPI_AWARENESS_CONTEXT)-4
            if (fn(reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-4)))) return;
            // Fallback: DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE = (DPI_AWARENESS_CONTEXT)-3
            if (fn(reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-3)))) return;
        }
        using PfnSetProcessDPIAware = BOOL(WINAPI *)();
        void *raw_legacy = reinterpret_cast<void *>(GetProcAddress(user32, "SetProcessDPIAware"));
        if (raw_legacy != nullptr) {
            (void)reinterpret_cast<PfnSetProcessDPIAware>(raw_legacy)();
        }
    }
}

void compute_clamped_window_rect(std::uint32_t scale, DWORD style, bool has_menu, const RECT &work,
                                 int &out_x, int &out_y, int &out_w, int &out_h) noexcept {
    const WindowDimensions dims = window_scale_dimensions(scale);
    RECT rc{0, 0, static_cast<LONG>(dims.width), static_cast<LONG>(dims.height)};
    AdjustWindowRect(&rc, style, has_menu ? TRUE : FALSE);
    const int req_w = static_cast<int>(rc.right - rc.left);
    const int req_h = static_cast<int>(rc.bottom - rc.top);
    const int work_w = std::max<int>(320, static_cast<int>(work.right - work.left));
    const int work_h = std::max<int>(200, static_cast<int>(work.bottom - work.top));

    out_w = std::min(req_w, work_w);
    out_h = std::min(req_h, work_h);
    out_x = static_cast<int>(work.left) + (work_w - out_w) / 2;
    out_y = static_cast<int>(work.top) + (work_h - out_h) / 2;
}

template <typename T>
void safe_release(T *&ptr) noexcept {
    if (ptr != nullptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

constexpr GUID kIidID3D11Texture2D = {
    0x6f15aaf2u, 0xd208u, 0x4e89u, {0x9au, 0xb4u, 0x48u, 0x95u, 0x35u, 0xd3u, 0x4fu, 0x9cu}};
constexpr GUID kIidIDXGIFactory = {
    0x7b7166ecu, 0x21c7u, 0x44aeu, {0xb2u, 0x1au, 0xc9u, 0xaeu, 0x32u, 0x1au, 0xe3u, 0x69u}};

struct alignas(16) SharpShaderParams {
    float src_w{480.0f};
    float src_h{272.0f};
    float dst_w{960.0f};
    float dst_h{544.0f};
    std::uint32_t filter_mode{2u}; // 0=Nearest, 1=Linear, 2=SharpBilinear
    std::uint32_t pad[3]{0u, 0u, 0u};
};

// Lightweight single-threaded D3D11 presenter dynamically loaded from Windows system DLLs
// (zero external dependencies). Renders SharpBilinear, true hardware Linear, and Nearest
// in < 0.2 ms even at 4K, and falls back cleanly to CPU SharpBilinearScaler + DIBSection if unavailable.
class D3D11Presenter {
public:
    bool init(HWND hwnd, int init_w, int init_h) {
        shutdown();
        if (!hwnd) return false;

        HMODULE d3d11_mod = LoadLibraryA("d3d11.dll");
        HMODULE compiler_mod = LoadLibraryA("d3dcompiler_47.dll");
        if (!d3d11_mod || !compiler_mod) return false;

        using PfnCreate = HRESULT(WINAPI *)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT,
                                            const D3D_FEATURE_LEVEL *, UINT, UINT,
                                            const DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **,
                                            ID3D11Device **, D3D_FEATURE_LEVEL *,
                                            ID3D11DeviceContext **);
        using PfnCompile = HRESULT(WINAPI *)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *,
                                             ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT,
                                             ID3DBlob **, ID3DBlob **);

        void *raw_create = reinterpret_cast<void *>(GetProcAddress(d3d11_mod, "D3D11CreateDeviceAndSwapChain"));
        void *raw_compile = reinterpret_cast<void *>(GetProcAddress(compiler_mod, "D3DCompile"));
        if (!raw_create || !raw_compile) return false;
        auto create_fn = reinterpret_cast<PfnCreate>(raw_create);
        auto compile_fn = reinterpret_cast<PfnCompile>(raw_compile);

        DXGI_SWAP_CHAIN_DESC scd{};
        scd.BufferCount = 1u;
        scd.BufferDesc.Width = static_cast<UINT>(std::max(1, init_w));
        scd.BufferDesc.Height = static_cast<UINT>(std::max(1, init_h));
        scd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.OutputWindow = hwnd;
        scd.SampleDesc.Count = 1u;
        scd.Windowed = TRUE;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        static constexpr D3D_FEATURE_LEVEL kLevels[] = {
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0,
        };
        D3D_FEATURE_LEVEL chosen{};
        HRESULT hr = create_fn(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_SINGLETHREADED,
                               kLevels, 3u, D3D11_SDK_VERSION, &scd, &swapchain_, &device_, &chosen, &ctx_);
        if (FAILED(hr) || !device_ || !ctx_ || !swapchain_) {
            shutdown();
            return false;
        }

        // Prevent DXGI from intercepting Alt+Enter; DisplayWindow manages borderless fullscreen directly.
        IDXGIFactory *factory = nullptr;
        if (SUCCEEDED(swapchain_->GetParent(kIidIDXGIFactory, reinterpret_cast<void **>(&factory))) && factory) {
            (void)factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
            factory->Release();
        }

        static constexpr const char kVsSrc[] = R"(
            struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
            VSOut main(uint id : SV_VertexID) {
                VSOut o;
                float2 uv = float2((id << 1) & 2, id & 2);
                o.uv = uv;
                o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
                return o;
            }
        )";
        static constexpr const char kPsSrc[] = R"(
            Texture2D srcTex : register(t0);
            SamplerState linearSamp : register(s0);
            SamplerState pointSamp : register(s1);
            cbuffer Params : register(b0) {
                float2 src_size;
                float2 dst_size;
                uint filter_mode;
                uint3 pad;
            };
            float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
                if (filter_mode == 0u) {
                    return float4(srcTex.Sample(pointSamp, uv).rgb, 1.0);
                }
                if (filter_mode == 1u) {
                    return float4(srcTex.Sample(linearSamp, uv).rgb, 1.0);
                }
                float2 texel = uv * src_size - 0.5;
                float2 i0 = floor(texel);
                float2 frac_t = texel - i0;
                float2 scale = max(dst_size / src_size, float2(1.0, 1.0));
                float2 sharp = saturate((frac_t - 0.5) * scale + 0.5);
                float2 sample_uv = (i0 + 0.5 + sharp) / src_size;
                return float4(srcTex.Sample(linearSamp, sample_uv).rgb, 1.0);
            }
        )";

        ID3DBlob *vs_blob = nullptr;
        ID3DBlob *ps_blob = nullptr;
        ID3DBlob *err_blob = nullptr;
        hr = compile_fn(kVsSrc, std::strlen(kVsSrc), nullptr, nullptr, nullptr, "main", "vs_4_0", 0u, 0u,
                        &vs_blob, &err_blob);
        safe_release(err_blob);
        if (FAILED(hr) || !vs_blob) {
            shutdown();
            return false;
        }
        hr = compile_fn(kPsSrc, std::strlen(kPsSrc), nullptr, nullptr, nullptr, "main", "ps_4_0", 0u, 0u,
                        &ps_blob, &err_blob);
        safe_release(err_blob);
        if (FAILED(hr) || !ps_blob) {
            safe_release(vs_blob);
            shutdown();
            return false;
        }

        hr = device_->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &vs_);
        safe_release(vs_blob);
        if (FAILED(hr)) {
            safe_release(ps_blob);
            shutdown();
            return false;
        }
        hr = device_->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &ps_);
        safe_release(ps_blob);
        if (FAILED(hr)) {
            shutdown();
            return false;
        }

        D3D11_SAMPLER_DESC sdesc{};
        sdesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sdesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sdesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sdesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sdesc.MaxLOD = D3D11_FLOAT32_MAX;
        sdesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        if (FAILED(device_->CreateSamplerState(&sdesc, &samp_linear_))) {
            shutdown();
            return false;
        }
        sdesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        if (FAILED(device_->CreateSamplerState(&sdesc, &samp_point_))) {
            shutdown();
            return false;
        }

        D3D11_BUFFER_DESC cbd{};
        cbd.ByteWidth = sizeof(SharpShaderParams);
        cbd.Usage = D3D11_USAGE_DYNAMIC;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateBuffer(&cbd, nullptr, &cbuffer_))) {
            shutdown();
            return false;
        }

        if (!recreate_rtv(std::max(1, init_w), std::max(1, init_h))) {
            shutdown();
            return false;
        }
        ready_ = true;
        return true;
    }

    [[nodiscard]] bool ready() const noexcept { return ready_; }

    bool render(const std::uint32_t *bgra, std::uint32_t sw, std::uint32_t sh, int cw, int ch,
                int dx, int dy, int dw, int dh, ScaleFilter filter) {
        if (!ready_ || cw <= 0 || ch <= 0) return false;
        if (cw != rt_w_ || ch != rt_h_) {
            safe_release(rtv_);
            if (FAILED(swapchain_->ResizeBuffers(0u, static_cast<UINT>(cw), static_cast<UINT>(ch),
                                                 DXGI_FORMAT_UNKNOWN, 0u)) ||
                !recreate_rtv(cw, ch)) {
                shutdown();
                return false;
            }
        }

        static constexpr float kBlack[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        ctx_->OMSetRenderTargets(1u, &rtv_, nullptr);
        ctx_->ClearRenderTargetView(rtv_, kBlack);

        if (bgra != nullptr && sw > 0u && sh > 0u && dw > 0 && dh > 0) {
            if (!ensure_source_texture(sw, sh)) {
                shutdown();
                return false;
            }
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx_->Map(src_tex_, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &mapped))) {
                shutdown();
                return false;
            }
            const std::size_t row_bytes = static_cast<std::size_t>(sw) * sizeof(std::uint32_t);
            auto *dst_bytes = static_cast<std::uint8_t *>(mapped.pData);
            const auto *src_bytes = reinterpret_cast<const std::uint8_t *>(bgra);
            for (std::uint32_t y = 0u; y < sh; ++y) {
                std::memcpy(dst_bytes + static_cast<std::size_t>(y) * mapped.RowPitch,
                            src_bytes + static_cast<std::size_t>(y) * row_bytes, row_bytes);
            }
            ctx_->Unmap(src_tex_, 0u);

            D3D11_MAPPED_SUBRESOURCE cb_map{};
            if (SUCCEEDED(ctx_->Map(cbuffer_, 0u, D3D11_MAP_WRITE_DISCARD, 0u, &cb_map))) {
                SharpShaderParams params{};
                params.src_w = static_cast<float>(sw);
                params.src_h = static_cast<float>(sh);
                params.dst_w = static_cast<float>(dw);
                params.dst_h = static_cast<float>(dh);
                params.filter_mode = (filter == ScaleFilter::Nearest)
                                         ? 0u
                                         : (filter == ScaleFilter::Linear ? 1u : 2u);
                std::memcpy(cb_map.pData, &params, sizeof(params));
                ctx_->Unmap(cbuffer_, 0u);
            }

            D3D11_VIEWPORT vp{};
            vp.TopLeftX = static_cast<float>(dx);
            vp.TopLeftY = static_cast<float>(dy);
            vp.Width = static_cast<float>(dw);
            vp.Height = static_cast<float>(dh);
            vp.MinDepth = 0.0f;
            vp.MaxDepth = 1.0f;
            ctx_->RSSetViewports(1u, &vp);
            ctx_->IASetInputLayout(nullptr);
            ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx_->VSSetShader(vs_, nullptr, 0u);
            ctx_->PSSetShader(ps_, nullptr, 0u);
            ctx_->PSSetConstantBuffers(0u, 1u, &cbuffer_);
            ctx_->PSSetShaderResources(0u, 1u, &src_srv_);
            ID3D11SamplerState *samps[2] = {samp_linear_, samp_point_};
            ctx_->PSSetSamplers(0u, 2u, samps);
            ctx_->Draw(3u, 0u);
            ID3D11ShaderResourceView *null_srv = nullptr;
            ctx_->PSSetShaderResources(0u, 1u, &null_srv);
        }

        const HRESULT phr = swapchain_->Present(0u, 0u);
        if (phr == DXGI_ERROR_DEVICE_REMOVED || phr == DXGI_ERROR_DEVICE_RESET) {
            shutdown();
            return false;
        }
        return true;
    }

    void shutdown() noexcept {
        ready_ = false;
        safe_release(src_srv_);
        safe_release(src_tex_);
        safe_release(cbuffer_);
        safe_release(samp_point_);
        safe_release(samp_linear_);
        safe_release(ps_);
        safe_release(vs_);
        safe_release(rtv_);
        safe_release(swapchain_);
        safe_release(ctx_);
        safe_release(device_);
        rt_w_ = 0;
        rt_h_ = 0;
        tex_w_ = 0u;
        tex_h_ = 0u;
    }

private:
    bool recreate_rtv(int w, int h) {
        ID3D11Texture2D *backbuf = nullptr;
        if (FAILED(swapchain_->GetBuffer(0u, kIidID3D11Texture2D, reinterpret_cast<void **>(&backbuf))) ||
            !backbuf) {
            return false;
        }
        const HRESULT hr = device_->CreateRenderTargetView(backbuf, nullptr, &rtv_);
        backbuf->Release();
        if (FAILED(hr) || !rtv_) return false;
        rt_w_ = w;
        rt_h_ = h;
        return true;
    }

    bool ensure_source_texture(std::uint32_t sw, std::uint32_t sh) {
        if (src_tex_ && src_srv_ && tex_w_ == sw && tex_h_ == sh) return true;
        safe_release(src_srv_);
        safe_release(src_tex_);

        D3D11_TEXTURE2D_DESC td{};
        td.Width = sw;
        td.Height = sh;
        td.MipLevels = 1u;
        td.ArraySize = 1u;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1u;
        td.Usage = D3D11_USAGE_DYNAMIC;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateTexture2D(&td, nullptr, &src_tex_)) || !src_tex_) return false;
        if (FAILED(device_->CreateShaderResourceView(src_tex_, nullptr, &src_srv_)) || !src_srv_) {
            safe_release(src_tex_);
            return false;
        }
        tex_w_ = sw;
        tex_h_ = sh;
        return true;
    }

    ID3D11Device *device_{nullptr};
    ID3D11DeviceContext *ctx_{nullptr};
    IDXGISwapChain *swapchain_{nullptr};
    ID3D11RenderTargetView *rtv_{nullptr};
    ID3D11VertexShader *vs_{nullptr};
    ID3D11PixelShader *ps_{nullptr};
    ID3D11SamplerState *samp_linear_{nullptr};
    ID3D11SamplerState *samp_point_{nullptr};
    ID3D11Buffer *cbuffer_{nullptr};
    ID3D11Texture2D *src_tex_{nullptr};
    ID3D11ShaderResourceView *src_srv_{nullptr};
    int rt_w_{0};
    int rt_h_{0};
    std::uint32_t tex_w_{0u};
    std::uint32_t tex_h_{0u};
    bool ready_{false};
};

// Cached DIBSection software blitter used as fallback when D3D11 is unavailable.
class SoftwareDibPresenter {
public:
    void present(HDC hdc, const std::uint32_t *bgra, std::uint32_t sw, std::uint32_t sh,
                 int dx, int dy, int dw, int dh, ScaleFilter filter) {
        if (!bgra || sw == 0u || sh == 0u || dw <= 0 || dh <= 0) return;
        if (!ensure_dib(hdc, dw, dh)) return;
        scaler_.scale(bgra, sw, sh, dib_bits_, static_cast<std::uint32_t>(dw),
                      static_cast<std::uint32_t>(dh), static_cast<std::uint32_t>(dw), filter);
        GdiFlush();
        BitBlt(hdc, dx, dy, dw, dh, mem_dc_, 0, 0, SRCCOPY);
    }

    void shutdown() noexcept {
        if (mem_dc_) {
            if (prev_bmp_) SelectObject(mem_dc_, prev_bmp_);
            if (dib_bmp_) DeleteObject(dib_bmp_);
            DeleteDC(mem_dc_);
        }
        mem_dc_ = nullptr;
        dib_bmp_ = nullptr;
        prev_bmp_ = nullptr;
        dib_bits_ = nullptr;
        dib_w_ = 0;
        dib_h_ = 0;
    }

private:
    bool ensure_dib(HDC hdc, int w, int h) {
        if (mem_dc_ && dib_bits_ && dib_w_ == w && dib_h_ == h) return true;
        shutdown();
        mem_dc_ = CreateCompatibleDC(hdc);
        if (!mem_dc_) return false;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void *bits = nullptr;
        dib_bmp_ = CreateDIBSection(mem_dc_, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0u);
        if (!dib_bmp_ || !bits) {
            shutdown();
            return false;
        }
        prev_bmp_ = SelectObject(mem_dc_, dib_bmp_);
        dib_bits_ = static_cast<std::uint32_t *>(bits);
        dib_w_ = w;
        dib_h_ = h;
        return true;
    }

    SharpBilinearScaler scaler_;
    HDC mem_dc_{nullptr};
    HBITMAP dib_bmp_{nullptr};
    HGDIOBJ prev_bmp_{nullptr};
    std::uint32_t *dib_bits_{nullptr};
    int dib_w_{0};
    int dib_h_{0};
};

HMENU create_menu_bar() {
    HMENU bar = CreateMenu();

    HMENU disp = CreatePopupMenu();
    AppendMenuA(disp, MF_STRING, kCmdDisplayFullscreen, "&Fullscreen\tF11 / Alt+Enter");
    AppendMenuA(disp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(disp, MF_STRING, kCmdDisplayScale1, "Scale &1x (480x272)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayScale2, "Scale &2x (960x544)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayScale3, "Scale &3x (1440x816)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayScale4, "Scale &4x (1920x1088)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayScale1440p, "Resolution: 1&440p (2560x1440)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayScale4K, "Resolution: 4&K (3840x2160)");
    AppendMenuA(disp, MF_SEPARATOR, 0, nullptr);
    HMENU int_res = CreatePopupMenu();
    AppendMenuA(int_res, MF_STRING, kCmdDisplayIntScale1, "&1x (PSP Native 480x272)");
    AppendMenuA(int_res, MF_STRING, kCmdDisplayIntScale2, "&2x (960x544)");
    AppendMenuA(int_res, MF_STRING, kCmdDisplayIntScale3, "&3x (1440x816)");
    AppendMenuA(int_res, MF_STRING, kCmdDisplayIntScale4, "&4x (1920x1088, Recommended)");
    AppendMenuA(int_res, MF_STRING, kCmdDisplayIntScale5, "&5x (1440p / 2400x1360)");
    AppendMenuA(int_res, MF_STRING, kCmdDisplayIntScale8, "&8x (4K / 3840x2176)");
    AppendMenuA(disp, MF_POPUP, reinterpret_cast<UINT_PTR>(int_res), "&Internal Resolution");
    AppendMenuA(disp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(disp, MF_STRING, kCmdDisplayFilterSharp, "Filter: &Sharp AA (Recommended)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayFilterNearest, "Filter: &Nearest (Crisp)");
    AppendMenuA(disp, MF_STRING, kCmdDisplayFilterLinear, "Filter: &Linear (Smooth)");
    AppendMenuA(disp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(disp, MF_STRING, kCmdDisplayShowFps, "Show &FPS");
    AppendMenuA(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(disp), "&Display");

    HMENU audio = CreatePopupMenu();
    AppendMenuA(audio, MF_STRING, kCmdAudioMute, "&Mute\tF1");
    AppendMenuA(audio, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(audio, MF_STRING, kCmdAudioVol25, "Volume &25%");
    AppendMenuA(audio, MF_STRING, kCmdAudioVol50, "Volume &50%");
    AppendMenuA(audio, MF_STRING, kCmdAudioVol75, "Volume &75%");
    AppendMenuA(audio, MF_STRING, kCmdAudioVol100, "Volume 100%");
    AppendMenuA(audio, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(audio, MF_STRING, kCmdAudioVolDown, "Volume &Down (-10%)\t-");
    AppendMenuA(audio, MF_STRING, kCmdAudioVolUp, "Volume &Up (+10%)\t+");
    AppendMenuA(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(audio), "&Audio");

    HMENU boosts = CreatePopupMenu();
    AppendMenuA(boosts, MF_STRING, kCmdBoostRandomEncounters, "&Random Encounters");
    AppendMenuA(boosts, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(boosts, MF_STRING, kCmdBoostExp0, "EXP Multiplier: 0x");
    AppendMenuA(boosts, MF_STRING, kCmdBoostExpHalf, "EXP Multiplier: 0.5x");
    AppendMenuA(boosts, MF_STRING, kCmdBoostExp1, "EXP Multiplier: 1x (Authentic)");
    AppendMenuA(boosts, MF_STRING, kCmdBoostExp2, "EXP Multiplier: 2x");
    AppendMenuA(boosts, MF_STRING, kCmdBoostExp4, "EXP Multiplier: 4x");
    AppendMenuA(boosts, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(boosts, MF_STRING, kCmdBoostGil0, "Gil Multiplier: 0x");
    AppendMenuA(boosts, MF_STRING, kCmdBoostGilHalf, "Gil Multiplier: 0.5x");
    AppendMenuA(boosts, MF_STRING, kCmdBoostGil1, "Gil Multiplier: 1x (Authentic)");
    AppendMenuA(boosts, MF_STRING, kCmdBoostGil2, "Gil Multiplier: 2x");
    AppendMenuA(boosts, MF_STRING, kCmdBoostGil4, "Gil Multiplier: 4x");
    AppendMenuA(boosts, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(boosts, MF_STRING, kCmdBoostResetDefaults, "Reset to &Authentic PSP Defaults");
    AppendMenuA(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(boosts), "&Boosts");

    HMENU emu = CreatePopupMenu();
    AppendMenuA(emu, MF_STRING, kCmdEmuOverlayMenu, "&Overlay Menu\tF10 / R3");
    AppendMenuA(emu, MF_STRING, kCmdEmuPause, "&Pause / Resume\tF2");
    AppendMenuA(emu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(emu, MF_STRING, kCmdEmuSpeed1x, "Speed: &1x (Normal)");
    AppendMenuA(emu, MF_STRING, kCmdEmuSpeed2x, "Speed: &2x");
    AppendMenuA(emu, MF_STRING, kCmdEmuSpeed4x, "Speed: &4x");
    AppendMenuA(emu, MF_STRING, kCmdEmuSpeedUncapped, "Speed: &Uncapped");
    AppendMenuA(emu, MF_STRING, kCmdEmuFastToggle, "Cycle &Speed (1x/2x/4x)\tF3");
    AppendMenuA(emu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(emu, MF_STRING, kCmdEmuScreenshot, "Save &Screenshot\tF12");
    AppendMenuA(emu, MF_STRING, kCmdEmuOpenSaves, "Open &Saves Folder");
    AppendMenuA(emu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(emu, MF_STRING, kCmdEmuExit, "E&xit\tEsc");
    AppendMenuA(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(emu), "&Emulation");

    return bar;
}

} // namespace

struct DisplayWindow::Impl {
    std::thread ui_thread;
    mutable std::mutex mutex;
    std::condition_variable ready_cv;
    std::vector<std::uint32_t> bgra_pixels; // 0x00RRGGBB top-down for StretchDIBits
    std::uint32_t width{480u};
    std::uint32_t height{272u};
    std::string title;
    HostOptions opts{};

    HMENU menu_bar{nullptr};
    bool is_fullscreen{false};
    WINDOWPLACEMENT windowed_placement{};
    DWORD windowed_style{WS_OVERLAPPEDWINDOW};
    D3D11Presenter d3d;
    SoftwareDibPresenter sw_presenter;
    bool external_d3d11{false};
    ExternalRepaintCallback external_repaint;

    std::atomic<HWND> hwnd{nullptr};
    std::atomic<bool> ready{false};
    std::atomic<bool> focused{false};
    std::atomic<bool> close_req{false};
    std::atomic<bool> overlay_open{false};
    std::atomic<bool> input_suppressed{false};
    std::atomic<bool> ge_capture_enabled{false};
    std::atomic<std::uint64_t> opts_version{1u};
    std::atomic<bool> persistent_dirty{false};
    std::atomic<std::uint32_t> screenshot_requests{0u};
    std::atomic<std::uint32_t> open_saves_requests{0u};
    std::atomic<std::uint32_t> ge_capture_requests{0u};
    std::atomic<std::uint32_t> overlay_toggle_requests{0u};
    std::atomic<std::uint32_t> overlay_cancel_requests{0u};

    void sync_menu_checks_locked() const {
        if (!menu_bar) return;
        CheckMenuItem(menu_bar, kCmdDisplayFullscreen,
                      MF_BYCOMMAND | (opts.fullscreen ? MF_CHECKED : MF_UNCHECKED));
        const UINT scale_id = kCmdDisplayScale1 + (clamp_window_scale(opts.scale) - 1u);
        CheckMenuRadioItem(menu_bar, kCmdDisplayScale1, kCmdDisplayScale4K, scale_id, MF_BYCOMMAND);
        UINT int_id = kCmdDisplayIntScale4;
        switch (clamp_internal_scale(opts.internal_scale)) {
        case 1u: int_id = kCmdDisplayIntScale1; break;
        case 2u: int_id = kCmdDisplayIntScale2; break;
        case 3u: int_id = kCmdDisplayIntScale3; break;
        case 4u: int_id = kCmdDisplayIntScale4; break;
        case 5u: int_id = kCmdDisplayIntScale5; break;
        case 8u: int_id = kCmdDisplayIntScale8; break;
        default: break;
        }
        CheckMenuRadioItem(menu_bar, kCmdDisplayIntScale1, kCmdDisplayIntScale8, int_id, MF_BYCOMMAND);
        UINT filter_id = kCmdDisplayFilterSharp;
        if (opts.filter == ScaleFilter::Nearest) filter_id = kCmdDisplayFilterNearest;
        else if (opts.filter == ScaleFilter::Linear) filter_id = kCmdDisplayFilterLinear;
        CheckMenuRadioItem(menu_bar, kCmdDisplayFilterNearest, kCmdDisplayFilterLinear, filter_id,
                           MF_BYCOMMAND);
        CheckMenuItem(menu_bar, kCmdDisplayShowFps,
                      MF_BYCOMMAND | (opts.show_fps ? MF_CHECKED : MF_UNCHECKED));

        CheckMenuItem(menu_bar, kCmdAudioMute, MF_BYCOMMAND | (opts.muted ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(menu_bar, kCmdAudioVol25, MF_BYCOMMAND | (opts.volume == 25 ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(menu_bar, kCmdAudioVol50, MF_BYCOMMAND | (opts.volume == 50 ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(menu_bar, kCmdAudioVol75, MF_BYCOMMAND | (opts.volume == 75 ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(menu_bar, kCmdAudioVol100, MF_BYCOMMAND | (opts.volume == 100 ? MF_CHECKED : MF_UNCHECKED));

        CheckMenuItem(menu_bar, kCmdBoostRandomEncounters,
                      MF_BYCOMMAND | (opts.random_encounters ? MF_CHECKED : MF_UNCHECKED));
        const UINT exp_id = kCmdBoostExp0 + static_cast<UINT>(opts.exp_multiplier);
        CheckMenuRadioItem(menu_bar, kCmdBoostExp0, kCmdBoostExp4, exp_id, MF_BYCOMMAND);
        const UINT gil_id = kCmdBoostGil0 + static_cast<UINT>(opts.gil_multiplier);
        CheckMenuRadioItem(menu_bar, kCmdBoostGil0, kCmdBoostGil4, gil_id, MF_BYCOMMAND);

        CheckMenuItem(menu_bar, kCmdEmuPause, MF_BYCOMMAND | (opts.paused ? MF_CHECKED : MF_UNCHECKED));
        UINT speed_id = kCmdEmuSpeed1x;
        if (opts.speed == EmulationSpeed::Fast2x) speed_id = kCmdEmuSpeed2x;
        else if (opts.speed == EmulationSpeed::Fast4x) speed_id = kCmdEmuSpeed4x;
        else if (opts.speed == EmulationSpeed::Uncapped) speed_id = kCmdEmuSpeedUncapped;
        CheckMenuRadioItem(menu_bar, kCmdEmuSpeed1x, kCmdEmuSpeedUncapped, speed_id, MF_BYCOMMAND);
    }

    void apply_fullscreen(HWND win, bool enable) {
        if (!win || is_fullscreen == enable) return;
        if (enable) {
            windowed_placement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(win, &windowed_placement);
            windowed_style = static_cast<DWORD>(GetWindowLongPtrA(win, GWL_STYLE));
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoA(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &mi)) {
                SetMenu(win, nullptr);
                SetWindowLongPtrA(win, GWL_STYLE, (windowed_style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
                SetWindowPos(win, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                             mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                             SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
                is_fullscreen = true;
            }
        } else {
            SetWindowLongPtrA(win, GWL_STYLE, windowed_style | WS_OVERLAPPEDWINDOW);
            if (menu_bar) SetMenu(win, menu_bar);
            SetWindowPlacement(win, &windowed_placement);
            SetWindowPos(win, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            is_fullscreen = false;
        }
        InvalidateRect(win, nullptr, FALSE);
    }

    void resize_to_scale(HWND win, std::uint32_t scale) {
        if (!win) return;
        if (is_fullscreen) apply_fullscreen(win, false);
        const std::uint32_t s = clamp_window_scale(scale);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoA(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &mi)) {
            work = mi.rcWork;
        }
        int wx = 0, wy = 0, ww = 0, wh = 0;
        compute_clamped_window_rect(s, WS_OVERLAPPEDWINDOW, menu_bar != nullptr, work, wx, wy, ww, wh);
        SetWindowPos(win, nullptr, wx, wy, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(win, nullptr, FALSE);
    }

    void handle_command(HWND win, UINT cmd) {
        bool persist_changed = false;
        bool options_changed = false;
        bool want_fullscreen_toggle = false;
        bool target_fullscreen = false;
        std::uint32_t target_scale = 0u;

        {
            std::lock_guard<std::mutex> lock(mutex);
            switch (cmd) {
            case kCmdDisplayFullscreen:
                opts.fullscreen = !opts.fullscreen;
                want_fullscreen_toggle = true;
                target_fullscreen = opts.fullscreen;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayScale1:
            case kCmdDisplayScale2:
            case kCmdDisplayScale3:
            case kCmdDisplayScale4:
            case kCmdDisplayScale1440p:
            case kCmdDisplayScale4K:
                opts.scale = (cmd - kCmdDisplayScale1) + 1u;
                opts.fullscreen = false;
                target_scale = opts.scale;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayIntScale1:
                opts.internal_scale = 1u;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayIntScale2:
                opts.internal_scale = 2u;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayIntScale3:
                opts.internal_scale = 3u;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayIntScale4:
                opts.internal_scale = 4u;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayIntScale5:
                opts.internal_scale = 5u;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayIntScale8:
                opts.internal_scale = 8u;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayFilterNearest:
                opts.filter = ScaleFilter::Nearest;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayFilterSharp:
                opts.filter = ScaleFilter::SharpBilinear;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayFilterLinear:
                opts.filter = ScaleFilter::Linear;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdDisplayShowFps:
                opts.show_fps = !opts.show_fps;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioMute:
                opts.muted = !opts.muted;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioVol25:
                opts.volume = 25;
                opts.muted = false;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioVol50:
                opts.volume = 50;
                opts.muted = false;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioVol75:
                opts.volume = 75;
                opts.muted = false;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioVol100:
                opts.volume = 100;
                opts.muted = false;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioVolDown:
                opts.volume = clamp_volume(opts.volume - 10);
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdAudioVolUp:
                opts.volume = clamp_volume(opts.volume + 10);
                if (opts.volume > 0) opts.muted = false;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdBoostRandomEncounters:
                opts.random_encounters = !opts.random_encounters;
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdBoostExp0:
            case kCmdBoostExpHalf:
            case kCmdBoostExp1:
            case kCmdBoostExp2:
            case kCmdBoostExp4:
                opts.exp_multiplier = static_cast<RewardMultiplier>(cmd - kCmdBoostExp0);
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdBoostGil0:
            case kCmdBoostGilHalf:
            case kCmdBoostGil1:
            case kCmdBoostGil2:
            case kCmdBoostGil4:
                opts.gil_multiplier = static_cast<RewardMultiplier>(cmd - kCmdBoostGil0);
                persist_changed = true;
                options_changed = true;
                break;
            case kCmdBoostResetDefaults: {
                const bool prev_fs = opts.fullscreen;
                const std::uint32_t prev_scale = opts.scale;
                opts.reset_authentic_defaults();
                if (opts.fullscreen != prev_fs) {
                    want_fullscreen_toggle = true;
                    target_fullscreen = opts.fullscreen;
                }
                if (opts.scale != prev_scale) {
                    target_scale = opts.scale;
                }
                persist_changed = true;
                options_changed = true;
                break;
            }
            case kCmdEmuOverlayMenu:
                overlay_toggle_requests.fetch_add(1u, std::memory_order_acq_rel);
                break;
            case kCmdEmuPause:
                opts.paused = !opts.paused;
                options_changed = true;
                break;
            case kCmdEmuSpeed1x:
                opts.speed = EmulationSpeed::Normal;
                options_changed = true;
                break;
            case kCmdEmuSpeed2x:
                opts.speed = EmulationSpeed::Fast2x;
                opts.last_fast_speed = EmulationSpeed::Fast2x;
                options_changed = true;
                break;
            case kCmdEmuSpeed4x:
                opts.speed = EmulationSpeed::Fast4x;
                opts.last_fast_speed = EmulationSpeed::Fast4x;
                options_changed = true;
                break;
            case kCmdEmuSpeedUncapped:
                opts.speed = EmulationSpeed::Uncapped;
                opts.last_fast_speed = EmulationSpeed::Uncapped;
                options_changed = true;
                break;
            case kCmdEmuFastToggle:
                opts.speed = cycle_emulation_speed(opts.speed);
                if (opts.speed != EmulationSpeed::Normal) {
                    opts.last_fast_speed = opts.speed;
                }
                options_changed = true;
                break;
            case kCmdEmuScreenshot:
                screenshot_requests.fetch_add(1u, std::memory_order_relaxed);
                break;
            case kCmdEmuOpenSaves:
                open_saves_requests.fetch_add(1u, std::memory_order_relaxed);
                break;
            case kCmdEmuCaptureGe:
                ge_capture_requests.fetch_add(1u, std::memory_order_relaxed);
                break;
            case kCmdEmuExit:
                close_req.store(true, std::memory_order_relaxed);
                PostMessageA(win, WM_CLOSE, 0, 0);
                break;
            default:
                break;
            }
            if (options_changed) {
                opts.sanitize();
                sync_menu_checks_locked();
            }
        }

        if (want_fullscreen_toggle) {
            apply_fullscreen(win, target_fullscreen);
        }
        if (target_scale != 0u) {
            resize_to_scale(win, target_scale);
        } else if (options_changed) {
            InvalidateRect(win, nullptr, FALSE);
        }

        if (persist_changed) persistent_dirty.store(true, std::memory_order_release);
        if (options_changed) opts_version.fetch_add(1u, std::memory_order_release);
    }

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
        case WM_COMMAND:
            if (self) {
                self->handle_command(hwnd, LOWORD(wp));
                return 0;
            }
            break;
        case WM_SYSKEYDOWN: {
            const bool repeat = (lp & (1LL << 30)) != 0;
            const bool alt = (lp & (1LL << 29)) != 0;
            if (self && alt && wp == VK_RETURN && !repeat) {
                self->handle_command(hwnd, kCmdDisplayFullscreen);
                return 0;
            }
            // F10 is delivered via WM_SYSKEYDOWN on Windows; intercept so it toggles
            // our translucent PSP overlay instead of activating the Win32 menu bar.
            if (self && wp == VK_F10) {
                if (!repeat) {
                    self->overlay_toggle_requests.fetch_add(1u, std::memory_order_acq_rel);
                }
                return 0;
            }
            break;
        }
        case WM_SYSKEYUP:
            if (wp == VK_F10) return 0;
            break;
        case WM_SYSCHAR:
            if (wp == VK_RETURN || wp == VK_F10) return 0; // Suppress Windows beep / menu focus
            break;
        case WM_KEYDOWN: {
            if (!self) break;
            const bool repeat = (lp & (1LL << 30)) != 0;
            if (wp == VK_ESCAPE) {
                if (self->overlay_open.load(std::memory_order_acquire)) {
                    if (!repeat) {
                        self->overlay_cancel_requests.fetch_add(1u, std::memory_order_acq_rel);
                    }
                    return 0;
                }
                if (self->is_fullscreen) {
                    self->handle_command(hwnd, kCmdDisplayFullscreen);
                } else {
                    self->close_req.store(true, std::memory_order_relaxed);
                    DestroyWindow(hwnd);
                }
                return 0;
            }
            if (!repeat) {
                if (wp == VK_F10) {
                    self->overlay_toggle_requests.fetch_add(1u, std::memory_order_acq_rel);
                    return 0;
                }
                if (wp == VK_F11) {
                    self->handle_command(hwnd, kCmdDisplayFullscreen);
                    return 0;
                }
                if (wp == VK_F12) { self->handle_command(hwnd, kCmdEmuScreenshot); return 0; }
                if (!self->overlay_open.load(std::memory_order_acquire)) {
                    if (wp == VK_F1) { self->handle_command(hwnd, kCmdAudioMute); return 0; }
                    if (wp == VK_F2) { self->handle_command(hwnd, kCmdEmuPause); return 0; }
                    if (wp == VK_F3) { self->handle_command(hwnd, kCmdEmuFastToggle); return 0; }
                    if (wp == VK_F9 && self->ge_capture_enabled.load(std::memory_order_acquire)) {
                        self->handle_command(hwnd, kCmdEmuCaptureGe);
                        return 0;
                    }
                }
            }
            if (!self->overlay_open.load(std::memory_order_acquire)) {
                if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) {
                    self->handle_command(hwnd, kCmdAudioVolDown);
                    return 0;
                }
                if (wp == VK_OEM_PLUS || wp == VK_ADD) {
                    self->handle_command(hwnd, kCmdAudioVolUp);
                    return 0;
                }
            }
            break;
        }
        case WM_CLOSE:
            if (self) self->close_req.store(true, std::memory_order_relaxed);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (self) {
                self->close_req.store(true, std::memory_order_relaxed);
                self->d3d.shutdown();
                self->sw_presenter.shutdown();
                if (self->menu_bar && self->is_fullscreen) {
                    DestroyMenu(self->menu_bar);
                    self->menu_bar = nullptr;
                }
            }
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
        case kMsgApplyOptions:
            if (self) {
                bool want_fs = false;
                std::uint32_t want_scale = 2u;
                {
                    std::lock_guard<std::mutex> lock(self->mutex);
                    self->sync_menu_checks_locked();
                    want_fs = self->opts.fullscreen;
                    want_scale = self->opts.scale;
                }
                if (wp & kApplyFullscreenBit) {
                    self->apply_fullscreen(hwnd, want_fs);
                }
                if (wp & kApplyScaleBit) {
                    self->resize_to_scale(hwnd, want_scale);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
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
                ExternalRepaintCallback ext_cb;
                ScaleFilter filter = ScaleFilter::SharpBilinear;
                int dx = 0, dy = 0, dw = cw, dh = ch;
                bool use_ext = false;
                {
                    std::lock_guard<std::mutex> lock(self->mutex);
                    filter = self->opts.filter;
                    if (self->external_repaint) {
                        ext_cb = self->external_repaint;
                        use_ext = true;
                        const int sw = static_cast<int>(self->width > 0u ? self->width : 480u);
                        const int sh = static_cast<int>(self->height > 0u ? self->height : 272u);
                        if (static_cast<std::int64_t>(cw) * sh > static_cast<std::int64_t>(ch) * sw) {
                            dh = ch;
                            dw = std::max<int>(1, static_cast<int>((static_cast<std::int64_t>(ch) * sw) / sh));
                        } else {
                            dw = cw;
                            dh = std::max<int>(1, static_cast<int>((static_cast<std::int64_t>(cw) * sh) / sw));
                        }
                        dx = (cw - dw) / 2;
                        dy = (ch - dh) / 2;
                    }
                }
                bool presented = false;
                if (use_ext && ext_cb) {
                    presented = ext_cb(cw, ch, dx, dy, dw, dh, filter);
                }
                if (!presented) {
                    std::lock_guard<std::mutex> lock(self->mutex);
                    const bool has_frame = !self->bgra_pixels.empty() && self->width > 0u && self->height > 0u;
                    dx = 0; dy = 0; dw = cw; dh = ch;
                    if (has_frame) {
                        const int sw = static_cast<int>(self->width);
                        const int sh = static_cast<int>(self->height);
                        // Aspect-preserving 480:272 letterboxing/pillarboxing inside resizable window.
                        if (static_cast<std::int64_t>(cw) * sh > static_cast<std::int64_t>(ch) * sw) {
                            dh = ch;
                            dw = std::max<int>(1, static_cast<int>((static_cast<std::int64_t>(ch) * sw) / sh));
                        } else {
                            dw = cw;
                            dh = std::max<int>(1, static_cast<int>((static_cast<std::int64_t>(cw) * sh) / sw));
                        }
                        dx = (cw - dw) / 2;
                        dy = (ch - dh) / 2;
                    }

                    if (!self->external_d3d11 && self->d3d.ready()) {
                        presented = self->d3d.render(has_frame ? self->bgra_pixels.data() : nullptr,
                                                     self->width, self->height, cw, ch, dx, dy, dw, dh,
                                                     self->opts.filter);
                    }
                    if (!presented) {
                        HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
                        if (has_frame) {
                            if (dy > 0) {
                                RECT top{0, 0, cw, dy};
                                RECT bot{0, dy + dh, cw, ch};
                                FillRect(hdc, &top, black);
                                FillRect(hdc, &bot, black);
                            }
                            if (dx > 0) {
                                RECT left{0, dy, dx, dy + dh};
                                RECT right{dx + dw, dy, cw, dy + dh};
                                FillRect(hdc, &left, black);
                                FillRect(hdc, &right, black);
                            }
                            self->sw_presenter.present(hdc, self->bgra_pixels.data(), self->width, self->height,
                                                       dx, dy, dw, dh, self->opts.filter);
                        } else {
                            FillRect(hdc, &client, black);
                        }
                    }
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
        enable_process_dpi_awareness();

        HINSTANCE hinst = GetModuleHandleA(nullptr);
        WNDCLASSA wc{};
        wc.lpfnWndProc = &Impl::wnd_proc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = "FF4RecompDisplayWindow";
        RegisterClassA(&wc);

        menu_bar = create_menu_bar();
        std::uint32_t init_scale = 2u;
        bool init_fullscreen = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            opts.sanitize();
            init_scale = opts.scale;
            init_fullscreen = opts.fullscreen;
            sync_menu_checks_locked();
        }

        const DWORD style = WS_OVERLAPPEDWINDOW;
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoA(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            work = mi.rcWork;
        }
        int wx = CW_USEDEFAULT, wy = CW_USEDEFAULT, ww = 960, wh = 544;
        compute_clamped_window_rect(init_scale, style, menu_bar != nullptr, work, wx, wy, ww, wh);

        HWND win = CreateWindowExA(0, wc.lpszClassName, title.c_str(), style, wx, wy,
                                   ww, wh, nullptr, menu_bar, hinst, this);
        hwnd.store(win, std::memory_order_release);
        if (win != nullptr) {
            if (!external_d3d11) {
                RECT client{};
                GetClientRect(win, &client);
                (void)d3d.init(win, std::max<int>(1, client.right - client.left),
                               std::max<int>(1, client.bottom - client.top));
            }
            ShowWindow(win, SW_SHOW);
            UpdateWindow(win);
            if (init_fullscreen) apply_fullscreen(win, true);
            focused.store(GetForegroundWindow() == win, std::memory_order_relaxed);
        } else {
            if (menu_bar) {
                DestroyMenu(menu_bar);
                menu_bar = nullptr;
            }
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

bool DisplayWindow::start(const HostOptions &initial_options, const std::string &title,
                          bool external_d3d11_presenter) {
    shutdown();
    impl_ = new Impl();
    impl_->opts = initial_options;
    impl_->opts.sanitize();
    impl_->title = title;
    impl_->external_d3d11 = external_d3d11_presenter;
    impl_->ui_thread = std::thread([this]() { impl_->run_loop(); });
    std::unique_lock<std::mutex> lock(impl_->mutex);
    impl_->ready_cv.wait(lock, [this]() { return impl_->ready.load(std::memory_order_acquire); });
    return impl_->hwnd.load(std::memory_order_acquire) != nullptr;
}

bool DisplayWindow::start(std::uint32_t scale, const std::string &title) {
    HostOptions opts{};
    opts.scale = clamp_window_scale(scale);
    return start(opts, title, false);
}

void *DisplayWindow::native_hwnd() const noexcept {
    return impl_ ? static_cast<void *>(impl_->hwnd.load(std::memory_order_acquire)) : nullptr;
}

bool DisplayWindow::get_viewport_rect(std::uint32_t src_w, std::uint32_t src_h, int &client_w,
                                      int &client_h, int &dst_x, int &dst_y, int &dst_w,
                                      int &dst_h) const noexcept {
    if (!impl_) return false;
    HWND win = impl_->hwnd.load(std::memory_order_acquire);
    if (!win) return false;
    RECT client{};
    if (!GetClientRect(win, &client)) return false;
    client_w = std::max<int>(1, client.right - client.left);
    client_h = std::max<int>(1, client.bottom - client.top);
    const int sw = static_cast<int>(src_w > 0u ? src_w : 480u);
    const int sh = static_cast<int>(src_h > 0u ? src_h : 272u);
    if (static_cast<std::int64_t>(client_w) * sh > static_cast<std::int64_t>(client_h) * sw) {
        dst_h = client_h;
        dst_w = std::max<int>(1, static_cast<int>((static_cast<std::int64_t>(client_h) * sw) / sh));
    } else {
        dst_w = client_w;
        dst_h = std::max<int>(1, static_cast<int>((static_cast<std::int64_t>(client_w) * sh) / sw));
    }
    dst_x = (client_w - dst_w) / 2;
    dst_y = (client_h - dst_h) / 2;
    return true;
}

void DisplayWindow::set_external_repaint_callback(ExternalRepaintCallback cb) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->external_repaint = std::move(cb);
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
            impl_->bgra_pixels[i] = 0xFF000000u | (r << 16u) | (g << 8u) | b; // Win32/DXGI B8G8R8A8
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

HostOptions DisplayWindow::options() const {
    if (!impl_) return HostOptions{};
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->opts;
}

std::uint64_t DisplayWindow::options_version() const noexcept {
    return impl_ ? impl_->opts_version.load(std::memory_order_acquire) : 0u;
}

void DisplayWindow::apply_options(const HostOptions &opts, bool persist_dirty,
                                  bool apply_fullscreen_change, bool apply_scale_change) {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->opts = opts;
        impl_->opts.sanitize();
    }
    if (persist_dirty) {
        impl_->persistent_dirty.store(true, std::memory_order_release);
    }
    impl_->opts_version.fetch_add(1u, std::memory_order_release);
    if (HWND win = impl_->hwnd.load(std::memory_order_acquire)) {
        WPARAM flags = 0u;
        if (apply_fullscreen_change) flags |= kApplyFullscreenBit;
        if (apply_scale_change) flags |= kApplyScaleBit;
        PostMessageA(win, kMsgApplyOptions, flags, 0);
    }
}

void DisplayWindow::set_overlay_open(bool open) noexcept {
    if (impl_) impl_->overlay_open.store(open, std::memory_order_release);
}

void DisplayWindow::set_input_suppressed(bool suppressed) noexcept {
    if (impl_) impl_->input_suppressed.store(suppressed, std::memory_order_release);
}

void DisplayWindow::set_ge_capture_enabled(bool enabled) noexcept {
    if (impl_) impl_->ge_capture_enabled.store(enabled, std::memory_order_release);
}

void DisplayWindow::request_close() {
    if (!impl_) return;
    impl_->close_req.store(true, std::memory_order_release);
    if (HWND win = impl_->hwnd.load(std::memory_order_acquire)) {
        PostMessageA(win, WM_CLOSE, 0, 0);
    }
}

bool DisplayWindow::consume_persistent_dirty() noexcept {
    return impl_ && impl_->persistent_dirty.exchange(false, std::memory_order_acq_rel);
}

bool DisplayWindow::consume_screenshot_request() noexcept {
    if (!impl_) return false;
    std::uint32_t cur = impl_->screenshot_requests.load(std::memory_order_acquire);
    while (cur > 0u) {
        if (impl_->screenshot_requests.compare_exchange_weak(cur, cur - 1u, std::memory_order_acq_rel)) {
            return true;
        }
    }
    return false;
}

bool DisplayWindow::consume_open_saves_request() noexcept {
    if (!impl_) return false;
    std::uint32_t cur = impl_->open_saves_requests.load(std::memory_order_acquire);
    while (cur > 0u) {
        if (impl_->open_saves_requests.compare_exchange_weak(cur, cur - 1u, std::memory_order_acq_rel)) {
            return true;
        }
    }
    return false;
}

bool DisplayWindow::consume_ge_capture_request() noexcept {
    if (!impl_) return false;
    std::uint32_t cur = impl_->ge_capture_requests.load(std::memory_order_acquire);
    while (cur > 0u) {
        if (impl_->ge_capture_requests.compare_exchange_weak(cur, cur - 1u, std::memory_order_acq_rel)) {
            return true;
        }
    }
    return false;
}

bool DisplayWindow::consume_overlay_toggle_request() noexcept {
    if (!impl_) return false;
    std::uint32_t cur = impl_->overlay_toggle_requests.load(std::memory_order_acquire);
    while (cur > 0u) {
        if (impl_->overlay_toggle_requests.compare_exchange_weak(cur, cur - 1u,
                                                                 std::memory_order_acq_rel)) {
            return true;
        }
    }
    return false;
}

bool DisplayWindow::consume_overlay_cancel_request() noexcept {
    if (!impl_) return false;
    std::uint32_t cur = impl_->overlay_cancel_requests.load(std::memory_order_acquire);
    while (cur > 0u) {
        if (impl_->overlay_cancel_requests.compare_exchange_weak(cur, cur - 1u,
                                                                 std::memory_order_acq_rel)) {
            return true;
        }
    }
    return false;
}

LiveInput DisplayWindow::poll_input() const noexcept {
    LiveInput out{};
    if (!impl_ || !impl_->focused.load(std::memory_order_relaxed)) return out;
    if (impl_->overlay_open.load(std::memory_order_acquire) ||
        impl_->input_suppressed.load(std::memory_order_acquire)) {
        return out;
    }

    const bool alt_down = key_down(VK_MENU);
    if (key_down(VK_UP) || key_down('W')) out.buttons |= kPspUp;
    if (key_down(VK_DOWN) || key_down('S')) out.buttons |= kPspDown;
    if (key_down(VK_LEFT) || key_down('A')) out.buttons |= kPspLeft;
    if (key_down(VK_RIGHT) || key_down('D')) out.buttons |= kPspRight;
    if (key_down('Z') || (!alt_down && key_down(VK_RETURN)) || key_down(VK_SPACE)) out.buttons |= kPspCross;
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

std::uint32_t DisplayWindow::poll_overlay_raw_buttons() const noexcept {
    std::uint32_t mask = OverlayInput::kNone;
    if (!impl_ || !impl_->focused.load(std::memory_order_relaxed)) return mask;

    const bool alt_down = key_down(VK_MENU);
    if (key_down(VK_UP) || key_down('W')) mask |= OverlayInput::kUp;
    if (key_down(VK_DOWN) || key_down('S')) mask |= OverlayInput::kDown;
    if (key_down(VK_LEFT) || key_down('A')) mask |= OverlayInput::kLeft;
    if (key_down(VK_RIGHT) || key_down('D')) mask |= OverlayInput::kRight;
    if ((!alt_down && key_down(VK_RETURN)) || key_down('Z') || key_down(VK_SPACE)) {
        mask |= OverlayInput::kConfirm;
    }
    if (key_down('X') || key_down(VK_BACK)) mask |= OverlayInput::kCancel;
    if (key_down('Q')) mask |= OverlayInput::kPrevTab;
    if (key_down('E')) mask |= OverlayInput::kNextTab;

    if (auto xget = load_xinput()) {
        XInputState st{};
        if (xget(0u, &st) == 0u) {
            const auto b = st.gamepad.buttons;
            if ((b & 0x0001u) || st.gamepad.ly > 16000) mask |= OverlayInput::kUp;
            if ((b & 0x0002u) || st.gamepad.ly < -16000) mask |= OverlayInput::kDown;
            if ((b & 0x0004u) || st.gamepad.lx < -16000) mask |= OverlayInput::kLeft;
            if ((b & 0x0008u) || st.gamepad.lx > 16000) mask |= OverlayInput::kRight;
            if (b & 0x0100u) mask |= OverlayInput::kPrevTab;
            if (b & 0x0200u) mask |= OverlayInput::kNextTab;
            if (b & 0x1000u) mask |= OverlayInput::kConfirm;
            if (b & 0x2000u) mask |= OverlayInput::kCancel;
        }
    }
    return mask;
}

bool DisplayWindow::poll_r3_pressed() const noexcept {
    if (!impl_ || !impl_->focused.load(std::memory_order_relaxed)) return false;
    if (auto xget = load_xinput()) {
        XInputState st{};
        if (xget(0u, &st) == 0u) {
            return (st.gamepad.buttons & 0x0080u) != 0u; // XINPUT_GAMEPAD_RIGHT_THUMB
        }
    }
    return false;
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
bool DisplayWindow::start(const HostOptions &, const std::string &, bool) { return false; }
bool DisplayWindow::start(std::uint32_t, const std::string &) { return false; }
void DisplayWindow::present_rgba(const std::vector<std::uint32_t> &, std::uint32_t, std::uint32_t) {}
void DisplayWindow::set_title(const std::string &) {}
void *DisplayWindow::native_hwnd() const noexcept { return nullptr; }
bool DisplayWindow::get_viewport_rect(std::uint32_t, std::uint32_t, int &, int &, int &, int &, int &, int &) const noexcept { return false; }
void DisplayWindow::set_external_repaint_callback(ExternalRepaintCallback) {}
HostOptions DisplayWindow::options() const { return HostOptions{}; }
std::uint64_t DisplayWindow::options_version() const noexcept { return 0u; }
void DisplayWindow::apply_options(const HostOptions &, bool, bool, bool) {}
void DisplayWindow::set_overlay_open(bool) noexcept {}
void DisplayWindow::set_input_suppressed(bool) noexcept {}
void DisplayWindow::set_ge_capture_enabled(bool) noexcept {}
void DisplayWindow::request_close() {}
bool DisplayWindow::consume_persistent_dirty() noexcept { return false; }
bool DisplayWindow::consume_screenshot_request() noexcept { return false; }
bool DisplayWindow::consume_open_saves_request() noexcept { return false; }
bool DisplayWindow::consume_ge_capture_request() noexcept { return false; }
bool DisplayWindow::consume_overlay_toggle_request() noexcept { return false; }
bool DisplayWindow::consume_overlay_cancel_request() noexcept { return false; }
LiveInput DisplayWindow::poll_input() const noexcept { return {}; }
std::uint32_t DisplayWindow::poll_overlay_raw_buttons() const noexcept { return 0u; }
bool DisplayWindow::poll_r3_pressed() const noexcept { return false; }
bool DisplayWindow::close_requested() const noexcept { return false; }
bool DisplayWindow::active() const noexcept { return false; }
void DisplayWindow::shutdown() {}
} // namespace ff4_runner::platform

#endif
