// Windows Media Foundation H.264 decoder implementation for PSP PSMF movies.
//
// MF MFT NAL-unit feeding and BT.601 NV12 conversion informed by
// external/framework-4/src/rt/h264_mf.c (no external DLLs; uses Windows built-in MF).
#include "movie/h264_decoder.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <iostream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mftransform.h>
#include <objbase.h>
#endif

namespace ff4_runner::movie {
namespace {

[[nodiscard]] std::uint8_t clamp8(int v) noexcept {
    return static_cast<std::uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

#if defined(_WIN32)
// Local GUID definitions avoid missing-symbol issues across MinGW mfuuid versions.
constexpr GUID kClsidMsH264Decoder = {0x62CE7E72, 0x4C71, 0x4D20, {0xB1, 0x5D, 0x45, 0x28, 0x31, 0xA8, 0x7D, 0x9D}};
constexpr GUID kIidImfTransform = {0xBF94C121, 0x5B05, 0x4E6F, {0x80, 0x00, 0xBA, 0x59, 0x89, 0x61, 0x41, 0x4D}};
constexpr GUID kMfMediaTypeVideo = {0x73646976, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
constexpr GUID kMfVideoFormatH264 = {0x34363248, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
constexpr GUID kMfVideoFormatNv12 = {0x3231564E, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
constexpr GUID kMfMtMajorType = {0x48EBA18E, 0xF8C9, 0x4687, {0xBF, 0x11, 0x0A, 0x74, 0xC9, 0xF9, 0x6A, 0x8F}};
constexpr GUID kMfMtSubtype = {0xF7E34C9A, 0x42E8, 0x4714, {0xB7, 0x4B, 0xCB, 0x29, 0xD7, 0x2C, 0x35, 0xE5}};
constexpr GUID kMfMtFrameSize = {0x1652C33D, 0xD6B2, 0x4012, {0xB8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xA3, 0x7D}};
constexpr GUID kMfMtFrameRate = {0xC459A2E8, 0x3D2C, 0x4E44, {0xB1, 0x32, 0xFE, 0xE5, 0x15, 0x6C, 0x7B, 0xB0}};
constexpr GUID kMfMtDefaultStride = {0x644B4E48, 0x1E02, 0x4516, {0xB0, 0xEB, 0xC0, 0x1C, 0xA9, 0xD4, 0x9A, 0xC6}};
constexpr GUID kMfSampleExtCleanPoint = {0x9CDF01D8, 0xA0F0, 0x43BA, {0xB0, 0x77, 0xEA, 0xA0, 0x6C, 0xBD, 0x72, 0x8A}};

bool ensure_mf_started() {
    static const bool ok = []() -> bool {
        const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(com_hr) && com_hr != RPC_E_CHANGED_MODE) return false;
        if (FAILED(MFStartup(0x00020070u, MFSTARTUP_LITE))) return false;
        return true;
    }();
    return ok;
}

bool find_nal_start(const std::uint8_t *data, std::size_t len, std::size_t from, std::size_t &offset,
                    std::size_t &header) noexcept {
    for (std::size_t i = from; i + 3u < len; ++i) {
        if (data[i] != 0u || data[i + 1u] != 0u) continue;
        if (data[i + 2u] == 1u) {
            offset = i;
            header = i + 3u;
            return true;
        }
        if (i + 4u < len && data[i + 2u] == 0u && data[i + 3u] == 1u) {
            offset = i;
            header = i + 4u;
            return true;
        }
    }
    return false;
}
#endif

} // namespace

bool convert_nv12_to_psp(const DecodedPicture &pic, std::uint8_t *dst, std::uint32_t dst_stride_px,
                         std::uint32_t max_height, std::uint32_t pixel_mode) noexcept {
    if (dst == nullptr || pic.width == 0u || pic.height == 0u || pic.stride == 0u || dst_stride_px == 0u)
        return false;
    const std::size_t needed = static_cast<std::size_t>(pic.stride) * pic.height * 3u / 2u;
    if (pic.nv12.size() < needed) return false;

    const std::uint32_t w = std::min(pic.width, dst_stride_px);
    const std::uint32_t h = std::min(pic.height, max_height);
    const std::uint8_t *yp = pic.nv12.data();
    const std::uint8_t *uvp = pic.nv12.data() + static_cast<std::size_t>(pic.stride) * pic.height;

    for (std::uint32_t y = 0u; y < h; ++y) {
        const std::uint8_t *yr = yp + static_cast<std::size_t>(y) * pic.stride;
        const std::uint8_t *uv = uvp + static_cast<std::size_t>(y >> 1u) * pic.stride;
        std::uint8_t *o8 = dst + static_cast<std::size_t>(y) * dst_stride_px * 4u;
        auto *o16 = reinterpret_cast<std::uint16_t *>(dst + static_cast<std::size_t>(y) * dst_stride_px * 2u);
        for (std::uint32_t x = 0u; x < w; ++x) {
            const int c = static_cast<int>(yr[x]) - 16;
            const int d = static_cast<int>(uv[x & ~1u]) - 128;
            const int e = static_cast<int>(uv[(x & ~1u) + 1u]) - 128;
            const int r = clamp8((298 * c + 409 * e + 128) >> 8);
            const int g = clamp8((298 * c - 100 * d - 208 * e + 128) >> 8);
            const int b = clamp8((298 * c + 516 * d + 128) >> 8);
            switch (pixel_mode) {
            case 0u: // 5650
                o16[x] = static_cast<std::uint16_t>((r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11));
                break;
            case 1u: // 5551
                o16[x] = static_cast<std::uint16_t>((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000u);
                break;
            case 2u: // 4444
                o16[x] = static_cast<std::uint16_t>((r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | 0xF000u);
                break;
            default: // 8888 (R,G,B,A)
                o8[x * 4u + 0u] = static_cast<std::uint8_t>(r);
                o8[x * 4u + 1u] = static_cast<std::uint8_t>(g);
                o8[x * 4u + 2u] = static_cast<std::uint8_t>(b);
                o8[x * 4u + 3u] = 0xFFu;
                break;
            }
        }
    }
    return true;
}

struct H264Decoder::Impl {
#if defined(_WIN32)
    IMFTransform *xf{nullptr};
    std::uint32_t out_w{480u};
    std::uint32_t out_h{272u};
    std::uint32_t out_stride{480u};
    bool sps_set{false};
    bool pps_set{false};
    LONGLONG fake_time{0};
    std::deque<std::int64_t> pending_pts;

    bool negotiate_output() {
        if (xf == nullptr) return false;
        for (DWORD i = 0u;; ++i) {
            IMFMediaType *t = nullptr;
            if (FAILED(xf->GetOutputAvailableType(0u, i, &t)) || t == nullptr) break;
            GUID sub{};
            if (SUCCEEDED(t->GetGUID(kMfMtSubtype, &sub)) && IsEqualGUID(sub, kMfVideoFormatNv12) &&
                SUCCEEDED(xf->SetOutputType(0u, t, 0u))) {
                UINT64 fs = 0u;
                if (SUCCEEDED(t->GetUINT64(kMfMtFrameSize, &fs))) {
                    out_w = static_cast<std::uint32_t>(fs >> 32u);
                    out_h = static_cast<std::uint32_t>(fs & 0xFFFFFFFFu);
                }
                UINT32 st = 0u;
                out_stride = (SUCCEEDED(t->GetUINT32(kMfMtDefaultStride, &st)) && static_cast<std::int32_t>(st) > 0)
                                 ? static_cast<std::uint32_t>(st)
                                 : out_w;
                t->Release();
                return true;
            }
            t->Release();
        }
        return false;
    }

    void pump_outputs(std::vector<DecodedPicture> &out_frames) {
        if (xf == nullptr) return;
        for (int iter = 0; iter < 32; ++iter) {
            MFT_OUTPUT_STREAM_INFO si{};
            if (FAILED(xf->GetOutputStreamInfo(0u, &si))) break;
            const bool provides_samples = (si.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) != 0u;
            IMFSample *provided_sample = nullptr;
            IMFMediaBuffer *provided_buf = nullptr;
            if (!provides_samples) {
                const DWORD cb = si.cbSize != 0u ? si.cbSize : static_cast<DWORD>(std::max(out_w, 512u) * std::max(out_h, 288u) * 3u / 2u + 4096u);
                if (FAILED(MFCreateSample(&provided_sample))) break;
                if (FAILED(MFCreateMemoryBuffer(cb, &provided_buf))) {
                    provided_sample->Release();
                    break;
                }
                if (FAILED(provided_sample->AddBuffer(provided_buf))) {
                    provided_buf->Release();
                    provided_sample->Release();
                    break;
                }
            }

            MFT_OUTPUT_DATA_BUFFER ob{};
            ob.pSample = provided_sample;
            DWORD status = 0u;
            const HRESULT hr = xf->ProcessOutput(0u, 1u, &ob, &status);
            if (ob.pEvents != nullptr) ob.pEvents->Release();

            auto release_all = [&]() {
                if (ob.pSample != nullptr && ob.pSample != provided_sample) ob.pSample->Release();
                if (provided_sample != nullptr) provided_sample->Release();
                if (provided_buf != nullptr) provided_buf->Release();
            };

            if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
                release_all();
                if (!negotiate_output()) break;
                continue;
            }
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT || FAILED(hr) || ob.pSample == nullptr) {
                release_all();
                break;
            }

            IMFMediaBuffer *contig = nullptr;
            if (SUCCEEDED(ob.pSample->ConvertToContiguousBuffer(&contig)) && contig != nullptr) {
                BYTE *ptr = nullptr;
                DWORD cur_len = 0u;
                if (SUCCEEDED(contig->Lock(&ptr, nullptr, &cur_len)) && ptr != nullptr) {
                    const std::size_t expected = static_cast<std::size_t>(out_stride) * out_h * 3u / 2u;
                    if (cur_len >= expected && out_w > 0u && out_h > 0u) {
                        DecodedPicture pic{};
                        pic.width = out_w;
                        pic.height = out_h;
                        pic.stride = out_stride;
                        if (!pending_pts.empty()) {
                            pic.pts = pending_pts.front();
                            pending_pts.pop_front();
                        }
                        pic.nv12.assign(ptr, ptr + expected);
                        out_frames.push_back(std::move(pic));
                    }
                    contig->Unlock();
                }
                contig->Release();
            }
            release_all();
        }
    }

    bool submit_nal(const std::uint8_t *nal, std::size_t len, std::uint8_t nal_type, std::int64_t pts,
                    std::vector<DecodedPicture> &out_frames) {
        if (xf == nullptr || len == 0u) return false;
        const bool is_vcl = (nal_type == 1u || nal_type == 5u);
        if (nal_type == 9u || (nal_type == 8u && !sps_set) ||
            ((nal_type != 7u && nal_type != 8u) && (!sps_set || !pps_set))) {
            return true;
        }

        IMFMediaBuffer *mb = nullptr;
        if (FAILED(MFCreateMemoryBuffer(static_cast<DWORD>(len), &mb)) || mb == nullptr) return false;
        BYTE *base = nullptr;
        if (FAILED(mb->Lock(&base, nullptr, nullptr))) {
            mb->Release();
            return false;
        }
        std::memcpy(base, nal, len);
        mb->Unlock();
        mb->SetCurrentLength(static_cast<DWORD>(len));

        IMFSample *smp = nullptr;
        if (FAILED(MFCreateSample(&smp)) || smp == nullptr) {
            mb->Release();
            return false;
        }
        smp->AddBuffer(mb);
        smp->SetSampleTime(fake_time);
        smp->SetSampleDuration(333667);
        if (nal_type == 5u) smp->SetUINT32(kMfSampleExtCleanPoint, TRUE);

        HRESULT hr = xf->ProcessInput(0u, smp, 0u);
        if (hr == MF_E_NOTACCEPTING) {
            pump_outputs(out_frames);
            hr = xf->ProcessInput(0u, smp, 0u);
        }
        smp->Release();
        mb->Release();

        if (SUCCEEDED(hr)) {
            if (nal_type == 7u) sps_set = true;
            if (nal_type == 8u) pps_set = true;
            if (is_vcl) {
                fake_time += 333667;
                pending_pts.push_back(pts);
            }
            pump_outputs(out_frames);
            return true;
        }
        return false;
    }
#endif
};

H264Decoder::H264Decoder() : impl_(std::make_unique<Impl>()) {}
H264Decoder::~H264Decoder() { close(); }

bool H264Decoder::open() {
    close();
#if defined(_WIN32)
    if (!ensure_mf_started()) return false;
    HRESULT hr = CoCreateInstance(kClsidMsH264Decoder, nullptr, CLSCTX_INPROC_SERVER, kIidImfTransform,
                                  reinterpret_cast<void **>(&impl_->xf));
    if (FAILED(hr) || impl_->xf == nullptr) return false;

    IMFMediaType *mt = nullptr;
    if (FAILED(MFCreateMediaType(&mt)) || mt == nullptr) {
        close();
        return false;
    }
    mt->SetGUID(kMfMtMajorType, kMfMediaTypeVideo);
    mt->SetGUID(kMfMtSubtype, kMfVideoFormatH264);
    mt->SetUINT64(kMfMtFrameSize, (static_cast<UINT64>(480u) << 32u) | 272u);
    mt->SetUINT64(kMfMtFrameRate, (static_cast<UINT64>(30000u) << 32u) | 1001u);
    hr = impl_->xf->SetInputType(0u, mt, 0u);
    mt->Release();
    if (FAILED(hr)) {
        close();
        return false;
    }
    (void)impl_->negotiate_output();
    impl_->xf->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0u);
    impl_->xf->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0u);
    impl_->sps_set = false;
    impl_->pps_set = false;
    impl_->fake_time = 0;
    impl_->pending_pts.clear();
    return true;
#else
    return false;
#endif
}

void H264Decoder::close() noexcept {
#if defined(_WIN32)
    if (impl_ && impl_->xf != nullptr) {
        impl_->xf->Release();
        impl_->xf = nullptr;
    }
    if (impl_) {
        impl_->sps_set = false;
        impl_->pps_set = false;
        impl_->pending_pts.clear();
    }
#endif
}

bool H264Decoder::available() const noexcept {
#if defined(_WIN32)
    return impl_ && impl_->xf != nullptr;
#else
    return false;
#endif
}

void H264Decoder::decode_access_unit(std::span<const std::uint8_t> annexb, std::int64_t pts,
                                     std::vector<DecodedPicture> &out_frames) {
#if defined(_WIN32)
    if (!available() || annexb.empty()) return;
    std::size_t pos = 0u;
    std::size_t begin = 0u;
    std::size_t hdr = 0u;
    while (find_nal_start(annexb.data(), annexb.size(), pos, begin, hdr)) {
        std::size_t next_begin = annexb.size();
        std::size_t next_hdr = 0u;
        if (!find_nal_start(annexb.data(), annexb.size(), hdr + 1u, next_begin, next_hdr)) {
            next_begin = annexb.size();
        }
        if (next_begin > begin && hdr < annexb.size()) {
            const std::uint8_t nal_type = annexb[hdr] & 0x1Fu;
            (void)impl_->submit_nal(annexb.data() + begin, next_begin - begin, nal_type, pts, out_frames);
        }
        pos = next_begin;
    }
#else
    (void)annexb;
    (void)pts;
    (void)out_frames;
#endif
}

void H264Decoder::drain(std::vector<DecodedPicture> &out_frames) {
#if defined(_WIN32)
    if (!available()) return;
    impl_->xf->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0u);
    impl_->pump_outputs(out_frames);
#else
    (void)out_frames;
#endif
}

} // namespace ff4_runner::movie
