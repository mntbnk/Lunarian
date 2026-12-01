// Headless PSP VRAM framebuffer decoder and zero-dependency PNG capture.
#include "framebuffer_capture.hpp"
#include "texture_decode.hpp"

#include <algorithm>
#include <array>
#include <fstream>

namespace ff4_runner::gpu {
namespace {

void push_be32(std::vector<std::uint8_t> &out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

std::uint32_t crc32_bytes(const std::uint8_t *data, std::size_t len) noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) crc = (crc >> 1u) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

std::uint32_t adler32_bytes(const std::uint8_t *data, std::size_t len) noexcept {
    std::uint32_t s1 = 1u;
    std::uint32_t s2 = 0u;
    for (std::size_t i = 0; i < len; ++i) {
        s1 = (s1 + data[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    return (s2 << 16u) | s1;
}

void write_png_chunk(std::vector<std::uint8_t> &out, const char type[4],
                     const std::vector<std::uint8_t> &payload) {
    push_be32(out, static_cast<std::uint32_t>(payload.size()));
    const std::size_t type_pos = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), payload.begin(), payload.end());
    const std::uint32_t crc = crc32_bytes(out.data() + type_pos, 4u + payload.size());
    push_be32(out, crc);
}

} // namespace

void decode_framebuffer_rgba_into(const psprecomp::GuestMemory &memory, const FramebufferDesc &desc,
                                  std::vector<std::uint32_t> &rgba) {
    const std::size_t count = static_cast<std::size_t>(desc.width) * desc.height;
    rgba.resize(count);
    if (desc.address == 0u || desc.stride == 0u || count == 0u) {
        std::fill(rgba.begin(), rgba.end(), 0xFF000000u);
        return;
    }
    const std::uint32_t bpp = desc.format == 3u ? 4u : 2u;
    const std::size_t row_span = static_cast<std::size_t>(desc.stride) * bpp;
    const std::size_t total_bytes =
        static_cast<std::size_t>(desc.height - 1u) * row_span + static_cast<std::size_t>(desc.width) * bpp;
    const std::uint8_t *raw_base = memory.raw_pointer(desc.address, total_bytes);

    if (raw_base != nullptr) {
        if (desc.format == 3u) {
            for (std::uint32_t y = 0u; y < desc.height; ++y) {
                const auto *src = reinterpret_cast<const std::uint32_t *>(raw_base + static_cast<std::size_t>(y) * row_span);
                std::uint32_t *dst = rgba.data() + static_cast<std::size_t>(y) * desc.width;
                for (std::uint32_t x = 0u; x < desc.width; ++x) dst[x] = src[x] | 0xFF000000u;
            }
        } else if (desc.format == 0u) {
            for (std::uint32_t y = 0u; y < desc.height; ++y) {
                const auto *src = reinterpret_cast<const std::uint16_t *>(raw_base + static_cast<std::size_t>(y) * row_span);
                std::uint32_t *dst = rgba.data() + static_cast<std::size_t>(y) * desc.width;
                for (std::uint32_t x = 0u; x < desc.width; ++x) dst[x] = expand_5650(src[x]);
            }
        } else if (desc.format == 1u) {
            for (std::uint32_t y = 0u; y < desc.height; ++y) {
                const auto *src = reinterpret_cast<const std::uint16_t *>(raw_base + static_cast<std::size_t>(y) * row_span);
                std::uint32_t *dst = rgba.data() + static_cast<std::size_t>(y) * desc.width;
                for (std::uint32_t x = 0u; x < desc.width; ++x) dst[x] = expand_5551(src[x]) | 0xFF000000u;
            }
        } else {
            for (std::uint32_t y = 0u; y < desc.height; ++y) {
                const auto *src = reinterpret_cast<const std::uint16_t *>(raw_base + static_cast<std::size_t>(y) * row_span);
                std::uint32_t *dst = rgba.data() + static_cast<std::size_t>(y) * desc.width;
                for (std::uint32_t x = 0u; x < desc.width; ++x) dst[x] = expand_4444(src[x]) | 0xFF000000u;
            }
        }
        return;
    }

    std::fill(rgba.begin(), rgba.end(), 0xFF000000u);
    for (std::uint32_t y = 0u; y < desc.height; ++y) {
        const std::uint32_t row_addr = desc.address + y * desc.stride * bpp;
        if (!memory.contains(row_addr, static_cast<std::size_t>(desc.width) * bpp)) break;
        std::uint32_t *dst = rgba.data() + static_cast<std::size_t>(y) * desc.width;
        for (std::uint32_t x = 0u; x < desc.width; ++x) {
            if (desc.format == 3u) {
                dst[x] = memory.load32(row_addr + x * 4u) | 0xFF000000u;
            } else {
                const std::uint16_t raw = memory.load16(row_addr + x * 2u);
                if (desc.format == 0u) dst[x] = expand_5650(raw);
                else if (desc.format == 1u) dst[x] = expand_5551(raw) | 0xFF000000u;
                else dst[x] = expand_4444(raw) | 0xFF000000u;
            }
        }
    }
}

std::vector<std::uint32_t> decode_framebuffer_rgba(const psprecomp::GuestMemory &memory,
                                                   const FramebufferDesc &desc) {
    std::vector<std::uint32_t> rgba;
    decode_framebuffer_rgba_into(memory, desc, rgba);
    return rgba;
}

FrameSummary summarize_rgba(const std::vector<std::uint32_t> &rgba) noexcept {
    FrameSummary summary{};
    std::uint64_t hash = 14695981039346656037ull;
    for (const std::uint32_t px : rgba) {
        const std::uint32_t rgb = px & 0x00FFFFFFu;
        if (rgb != 0u) ++summary.non_black_pixels;
        hash ^= rgb;
        hash *= 1099511628211ull;
    }
    summary.fnv1a_hash = hash;
    return summary;
}

bool write_png_rgba(const std::filesystem::path &path, const std::vector<std::uint32_t> &rgba,
                    std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u || rgba.size() < static_cast<std::size_t>(width) * height) return false;
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);

    // Raw scanlines: filter byte (0) + 3 bytes RGB per pixel (24-bit RGB PNG).
    const std::size_t row_bytes = 1u + static_cast<std::size_t>(width) * 3u;
    std::vector<std::uint8_t> raw;
    raw.reserve(row_bytes * height);
    for (std::uint32_t y = 0u; y < height; ++y) {
        raw.push_back(0u);
        const std::uint32_t *row = rgba.data() + static_cast<std::size_t>(y) * width;
        for (std::uint32_t x = 0u; x < width; ++x) {
            const std::uint32_t px = row[x];
            raw.push_back(static_cast<std::uint8_t>(px & 0xFFu));         // R
            raw.push_back(static_cast<std::uint8_t>((px >> 8u) & 0xFFu)); // G
            raw.push_back(static_cast<std::uint8_t>((px >> 16u) & 0xFFu));// B
        }
    }

    // Wrap raw scanlines in zlib stored (non-compressed) DEFLATE blocks.
    std::vector<std::uint8_t> zlib;
    zlib.reserve(raw.size() + (raw.size() / 65535u + 1u) * 5u + 6u);
    zlib.push_back(0x78u);
    zlib.push_back(0x01u);
    std::size_t pos = 0u;
    while (pos < raw.size()) {
        const std::uint16_t chunk = static_cast<std::uint16_t>(std::min<std::size_t>(65535u, raw.size() - pos));
        const bool last = (pos + chunk) >= raw.size();
        zlib.push_back(last ? 0x01u : 0x00u);
        zlib.push_back(static_cast<std::uint8_t>(chunk & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>((chunk >> 8u) & 0xFFu));
        const std::uint16_t nchunk = static_cast<std::uint16_t>(~chunk);
        zlib.push_back(static_cast<std::uint8_t>(nchunk & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>((nchunk >> 8u) & 0xFFu));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos),
                    raw.begin() + static_cast<std::ptrdiff_t>(pos + chunk));
        pos += chunk;
    }
    push_be32(zlib, adler32_bytes(raw.data(), raw.size()));

    std::vector<std::uint8_t> png;
    static constexpr std::uint8_t kSig[8]{137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    png.insert(png.end(), kSig, kSig + 8);

    std::vector<std::uint8_t> ihdr;
    push_be32(ihdr, width);
    push_be32(ihdr, height);
    ihdr.push_back(8u); // bit depth
    ihdr.push_back(2u); // color type: RGB
    ihdr.push_back(0u); // compression
    ihdr.push_back(0u); // filter
    ihdr.push_back(0u); // interlace
    write_png_chunk(png, "IHDR", ihdr);
    write_png_chunk(png, "IDAT", zlib);
    write_png_chunk(png, "IEND", {});

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(reinterpret_cast<const char *>(png.data()), static_cast<std::streamsize>(png.size()));
    return static_cast<bool>(file);
}

} // namespace ff4_runner::gpu
