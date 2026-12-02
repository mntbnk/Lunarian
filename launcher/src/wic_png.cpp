// Built-in Windows Imaging Component (WIC) in-memory PNG decoder and bilinear scaler.
#include "wic_png.hpp"

#include <algorithm>
#include <cmath>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#endif

namespace ff4_launcher {

bool decode_png_rgba_wic(std::span<const std::uint8_t> png_bytes, RgbaImage &out) {
    out = {};
#if defined(_WIN32)
    if (png_bytes.empty()) return false;

    const HRESULT co_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool did_init = SUCCEEDED(co_hr);

    IWICImagingFactory *factory = nullptr;
    IWICStream *stream = nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *conv = nullptr;
    bool ok = false;

    auto cleanup = [&]() {
        if (conv) conv->Release();
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        if (stream) stream->Release();
        if (factory) factory->Release();
        if (did_init) CoUninitialize();
    };

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        !factory) {
        cleanup();
        return false;
    }
    if (FAILED(factory->CreateStream(&stream)) || !stream) {
        cleanup();
        return false;
    }
    if (FAILED(stream->InitializeFromMemory(const_cast<BYTE *>(png_bytes.data()),
                                            static_cast<DWORD>(png_bytes.size())))) {
        cleanup();
        return false;
    }
    if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad,
                                                &decoder)) ||
        !decoder) {
        cleanup();
        return false;
    }
    if (FAILED(decoder->GetFrame(0u, &frame)) || !frame) {
        cleanup();
        return false;
    }
    UINT w = 0u;
    UINT h = 0u;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0u || h == 0u || w > 4096u || h > 4096u) {
        cleanup();
        return false;
    }
    if (FAILED(factory->CreateFormatConverter(&conv)) || !conv) {
        cleanup();
        return false;
    }
    if (FAILED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        cleanup();
        return false;
    }

    out.width = static_cast<std::uint32_t>(w);
    out.height = static_cast<std::uint32_t>(h);
    out.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    const UINT stride = w * 4u;
    const UINT buf_bytes = stride * h;
    if (SUCCEEDED(conv->CopyPixels(nullptr, stride, buf_bytes,
                                   reinterpret_cast<BYTE *>(out.pixels.data())))) {
        ok = true;
    } else {
        out = {};
    }
    cleanup();
    return ok;
#else
    (void)png_bytes;
    return false;
#endif
}

bool write_png_rgba_wic(const std::filesystem::path &path, const std::vector<std::uint32_t> &rgba,
                        std::uint32_t width, std::uint32_t height) {
#if defined(_WIN32)
    if (width == 0u || height == 0u ||
        rgba.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        return false;
    }
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    const HRESULT co_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool did_init = SUCCEEDED(co_hr);

    IWICImagingFactory *factory = nullptr;
    IWICStream *stream = nullptr;
    IWICBitmapEncoder *encoder = nullptr;
    IWICBitmapFrameEncode *frame = nullptr;
    bool ok = false;

    auto cleanup = [&]() {
        if (frame) frame->Release();
        if (encoder) encoder->Release();
        if (stream) stream->Release();
        if (factory) factory->Release();
        if (did_init) CoUninitialize();
    };

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        !factory) {
        cleanup();
        return false;
    }
    if (FAILED(factory->CreateStream(&stream)) || !stream ||
        FAILED(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE))) {
        cleanup();
        return false;
    }
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) || !encoder ||
        FAILED(encoder->Initialize(stream, WICBitmapEncoderNoCache))) {
        cleanup();
        return false;
    }
    if (FAILED(encoder->CreateNewFrame(&frame, nullptr)) || !frame ||
        FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize(width, height))) {
        cleanup();
        return false;
    }
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&fmt))) {
        cleanup();
        return false;
    }
    // Convert 0xAABBGGRR -> 0xAARRGGBB (BGRA bytes) for WIC PNG encoder
    std::vector<std::uint32_t> bgra_buf(static_cast<std::size_t>(width) * height);
    for (std::size_t i = 0; i < bgra_buf.size(); ++i) {
        const std::uint32_t p = rgba[i];
        const std::uint32_t r = p & 0xFFu;
        const std::uint32_t g = (p >> 8u) & 0xFFu;
        const std::uint32_t b = (p >> 16u) & 0xFFu;
        const std::uint32_t a = (p >> 24u) & 0xFFu;
        bgra_buf[i] = b | (g << 8u) | (r << 16u) | (a << 24u);
    }
    const UINT stride = width * 4u;
    const UINT buf_bytes = stride * height;
    if (SUCCEEDED(frame->WritePixels(height, stride, buf_bytes,
                                     reinterpret_cast<BYTE *>(bgra_buf.data()))) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit())) {
        ok = true;
    }
    cleanup();
    return ok;
#else
    (void)path;
    (void)rgba;
    (void)width;
    (void)height;
    return false;
#endif
}

RgbaImage resize_rgba_bilinear(const RgbaImage &src, std::uint32_t dst_w, std::uint32_t dst_h) {
    RgbaImage dst{};
    if (src.empty() || dst_w == 0u || dst_h == 0u) return dst;
    dst.width = dst_w;
    dst.height = dst_h;
    dst.pixels.resize(static_cast<std::size_t>(dst_w) * static_cast<std::size_t>(dst_h));

    const double sx_scale = static_cast<double>(src.width) / static_cast<double>(dst_w);
    const double sy_scale = static_cast<double>(src.height) / static_cast<double>(dst_h);

    auto sample = [&](int x, int y) noexcept -> std::uint32_t {
        x = std::clamp(x, 0, static_cast<int>(src.width) - 1);
        y = std::clamp(y, 0, static_cast<int>(src.height) - 1);
        return src.pixels[static_cast<std::size_t>(y) * src.width + static_cast<std::size_t>(x)];
    };

    for (std::uint32_t y = 0u; y < dst_h; ++y) {
        const double fy = (static_cast<double>(y) + 0.5) * sy_scale - 0.5;
        const int y0 = static_cast<int>(std::floor(fy));
        const double ty = std::clamp(fy - static_cast<double>(y0), 0.0, 1.0);
        for (std::uint32_t x = 0u; x < dst_w; ++x) {
            const double fx = (static_cast<double>(x) + 0.5) * sx_scale - 0.5;
            const int x0 = static_cast<int>(std::floor(fx));
            const double tx = std::clamp(fx - static_cast<double>(x0), 0.0, 1.0);

            const std::uint32_t p00 = sample(x0, y0);
            const std::uint32_t p10 = sample(x0 + 1, y0);
            const std::uint32_t p01 = sample(x0, y0 + 1);
            const std::uint32_t p11 = sample(x0 + 1, y0 + 1);

            auto bilerp = [&](unsigned shift) noexcept -> std::uint32_t {
                const double c00 = static_cast<double>((p00 >> shift) & 0xFFu);
                const double c10 = static_cast<double>((p10 >> shift) & 0xFFu);
                const double c01 = static_cast<double>((p01 >> shift) & 0xFFu);
                const double c11 = static_cast<double>((p11 >> shift) & 0xFFu);
                const double top = c00 + (c10 - c00) * tx;
                const double bot = c01 + (c11 - c01) * tx;
                const double val = top + (bot - top) * ty;
                return static_cast<std::uint32_t>(std::clamp(static_cast<int>(val + 0.5), 0, 255));
            };

            const std::uint32_t r = bilerp(0u);
            const std::uint32_t g = bilerp(8u);
            const std::uint32_t b = bilerp(16u);
            dst.pixels[static_cast<std::size_t>(y) * dst_w + x] =
                0xFF000000u | r | (g << 8u) | (b << 16u);
        }
    }
    return dst;
}

} // namespace ff4_launcher
