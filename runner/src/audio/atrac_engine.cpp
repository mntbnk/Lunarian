// Standalone ATRAC3 / ATRAC3+ decoder engine backed by at3_standalone.
//
// RIFF header / loop / warm-up handling informed by FF4's scripts/atrac-riff-info.hpp,
// external/yakumo/profiles/mhp3rd/host/hle/hle_atrac.cpp (MIT), and
// external/framework-4/src/rt/atrac_decode.cpp.
#include "audio/atrac_engine.hpp"

#include "at3_decoders.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ff4_runner::audio {
namespace {

constexpr std::uint16_t kWaveFmtAtrac3 = 0x0270u;
constexpr std::uint16_t kWaveFmtExtensible = 0xFFFEu;
constexpr std::uint32_t kAtrac3Delay = 69u;
constexpr std::uint32_t kAtrac3PlusDelay = 368u; // 0x170

[[nodiscard]] std::uint16_t rd16(const std::uint8_t *p, std::size_t off) noexcept {
    return static_cast<std::uint16_t>(p[off] | (static_cast<std::uint16_t>(p[off + 1u]) << 8u));
}

[[nodiscard]] std::uint32_t rd32(const std::uint8_t *p, std::size_t off) noexcept {
    return static_cast<std::uint32_t>(p[off]) | (static_cast<std::uint32_t>(p[off + 1u]) << 8u) |
           (static_cast<std::uint32_t>(p[off + 2u]) << 16u) | (static_cast<std::uint32_t>(p[off + 3u]) << 24u);
}

[[nodiscard]] std::int16_t float_to_s16(float sample) noexcept {
    if (!std::isfinite(sample)) return 0;
    if (sample >= 1.0f) return 32767;
    if (sample <= -1.0f) return -32767;
    return static_cast<std::int16_t>(sample * 32767.0f);
}

} // namespace

std::optional<std::uint32_t> parse_atrac_riff_header(const std::uint8_t *data, std::size_t size,
                                                     AtracTrackHeader &out) {
    out = AtracTrackHeader{};
    if (data == nullptr || size < 12u) return atrac_error::kSizeTooSmall;
    if (std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
        return atrac_error::kUnknownFormat;
    }
    out.file_size = rd32(data, 4u) + 8u;

    bool have_fmt = false;
    std::optional<std::uint32_t> fact_samples;
    std::uint32_t encoder_offset = 0u;
    std::uint32_t loop_offset = 0u;
    bool have_loop_offset = false;
    std::optional<std::pair<std::uint32_t, std::uint32_t>> raw_loop;

    std::size_t off = 12u;
    while (off + 8u <= size) {
        const std::uint32_t id = rd32(data, off);
        const std::uint32_t chunk_len = rd32(data, off + 4u);
        const std::size_t body = off + 8u;

        if (id == 0x61746164u) { // "data"
            out.data_offset = static_cast<std::uint32_t>(body);
            out.data_size = chunk_len;
            break;
        }
        if (body + chunk_len > size) return atrac_error::kSizeTooSmall;

        if (id == 0x20746D66u && chunk_len >= 16u) { // "fmt "
            const std::uint16_t tag = rd16(data, body);
            out.channels = rd16(data, body + 2u);
            out.block_align = rd16(data, body + 12u);
            if (tag == kWaveFmtAtrac3) {
                out.codec = kCodecAtrac3;
                out.frame_samples = 1024u;
                if (chunk_len >= 32u) {
                    out.extradata.assign(data + body + 18u, data + body + 32u);
                }
            } else if (tag == kWaveFmtExtensible) {
                out.codec = kCodecAtrac3Plus;
                out.frame_samples = 2048u;
            } else {
                return atrac_error::kBadCodecType;
            }
            have_fmt = true;
        } else if (id == 0x74636166u && chunk_len >= 4u) { // "fact"
            fact_samples = rd32(data, body);
            if (chunk_len >= 8u) encoder_offset = rd32(data, body + 4u);
            if (chunk_len >= 12u) {
                loop_offset = rd32(data, body + 8u);
                have_loop_offset = true;
            }
        } else if (id == 0x6C706D73u && chunk_len >= 36u) { // "smpl"
            const std::uint32_t loops = rd32(data, body + 28u);
            if (loops > 0u && chunk_len >= 60u) {
                raw_loop = {rd32(data, body + 44u), rd32(data, body + 48u)};
            }
        }

        off = body + chunk_len + (chunk_len & 1u);
    }

    if (!have_fmt || out.data_offset == 0u) return atrac_error::kUnknownFormat;
    if (out.channels == 0u || out.channels > 2u || out.block_align == 0u) return atrac_error::kBadCodecParam;

    const std::uint32_t decoder_delay = (out.codec == kCodecAtrac3) ? kAtrac3Delay : kAtrac3PlusDelay;
    out.leading_skip = encoder_offset + decoder_delay;

    const std::uint64_t total_decoded =
        static_cast<std::uint64_t>(out.data_size / out.block_align) * out.frame_samples;
    const std::uint64_t playable = total_decoded > out.leading_skip ? total_decoded - out.leading_skip : 0u;
    const std::uint64_t samples = fact_samples ? std::min<std::uint64_t>(*fact_samples, playable) : playable;
    if (samples == 0u) return atrac_error::kUnknownFormat;
    out.end_sample = static_cast<std::int32_t>(samples - 1u);

    if (raw_loop) {
        const std::uint32_t origin = have_loop_offset ? loop_offset : encoder_offset;
        if (raw_loop->first >= origin && raw_loop->second >= raw_loop->first) {
            out.loop_start = static_cast<std::int32_t>(raw_loop->first - origin);
            out.loop_end = std::min(static_cast<std::int32_t>(raw_loop->second - origin), out.end_sample);
        }
    }

    return std::nullopt;
}

AtracSlot::AtracSlot(std::uint32_t codec) : codec_(codec) {}

AtracSlot::~AtracSlot() { free_decoder(); }

void AtracSlot::free_decoder() noexcept {
    if (at3_ != nullptr) {
        atrac3_free(at3_);
        at3_ = nullptr;
    }
    if (at3p_ != nullptr) {
        atrac3p_free(at3p_);
        at3p_ = nullptr;
    }
}

void AtracSlot::flush_decoder() noexcept {
    if (at3_ != nullptr) atrac3_flush_buffers(at3_);
    if (at3p_ != nullptr) atrac3p_flush_buffers(at3p_);
}

std::uint32_t AtracSlot::set_data(const psprecomp::GuestMemory &memory, std::uint32_t buf_addr,
                                  std::uint32_t buf_size) {
    if (buf_addr == 0u || buf_size < 12u || !memory.contains(buf_addr, buf_size)) {
        return atrac_error::kSizeTooSmall;
    }

    const std::uint32_t hdr_len = std::min<std::uint32_t>(buf_size, 0x1000u);
    std::vector<std::uint8_t> hdr(hdr_len);
    memory.copy_out(buf_addr, hdr);

    AtracTrackHeader parsed{};
    if (const auto err = parse_atrac_riff_header(hdr.data(), hdr.size(), parsed)) {
        return *err;
    }
    if (parsed.codec != codec_) {
        return atrac_error::kBadCodecType;
    }

    free_decoder();
    int align = static_cast<int>(parsed.block_align);
    if (parsed.codec == kCodecAtrac3Plus) {
        at3p_ = atrac3p_alloc(static_cast<int>(parsed.channels), &align);
        if (at3p_ == nullptr) return atrac_error::kBadCodecParam;
    } else {
        std::array<std::uint8_t, 14> fallback_extra{};
        const std::uint8_t *extra_ptr = nullptr;
        int extra_len = 0;
        if (parsed.extradata.size() >= 14u) {
            extra_ptr = parsed.extradata.data();
            extra_len = static_cast<int>(parsed.extradata.size());
        } else {
            const int joint = (parsed.channels == 2u && parsed.block_align == 0x00C0u) ? 1 : 0;
            fallback_extra[0] = 1u;
            fallback_extra[3] = static_cast<std::uint8_t>(parsed.channels << 3u);
            fallback_extra[6] = static_cast<std::uint8_t>(joint);
            fallback_extra[8] = static_cast<std::uint8_t>(joint);
            fallback_extra[10] = 1u;
            extra_ptr = fallback_extra.data();
            extra_len = static_cast<int>(fallback_extra.size());
        }
        at3_ = atrac3_alloc(static_cast<int>(parsed.channels), &align, extra_ptr, extra_len);
        if (at3_ == nullptr) return atrac_error::kBadCodecParam;
    }

    header_ = std::move(parsed);
    buf_addr_ = buf_addr;
    buf_size_ = buf_size;
    output_channels_ = 2u; // sceAtracDecodeData outputs interleaved stereo PCM on PSP
    loop_num_ = 0;
    position_ = 0;
    next_frame_ = 0;
    cached_frame_ = -1;
    cached_stereo_.clear();
    has_data_ = true;
    return 0u;
}

std::uint32_t AtracSlot::set_loop_num(std::int32_t loops) noexcept {
    if (!has_data_) return atrac_error::kNoData;
    if (header_.loop_start < 0) return atrac_error::kNoLoopInfo;
    loop_num_ = loops;
    return 0u;
}

std::uint32_t AtracSlot::next_sample_count() const noexcept {
    if (!has_data_ || position_ > header_.end_sample) return 0u;
    const bool loops = is_looping() && position_ <= header_.loop_end;
    const std::int32_t stop = loops ? header_.loop_end : header_.end_sample;
    const std::int64_t frame_samples = static_cast<std::int64_t>(header_.frame_samples);
    const std::int64_t dec_idx = static_cast<std::int64_t>(position_) + header_.leading_skip;
    const std::int64_t first = dec_idx % frame_samples;
    return static_cast<std::uint32_t>(
        std::min<std::int64_t>(frame_samples - first, static_cast<std::int64_t>(stop) - position_ + 1));
}

bool AtracSlot::decode_stream_frame(const psprecomp::GuestMemory &memory, std::int64_t frame_index) {
    if (frame_index < 0) return false;
    const std::uint64_t off =
        header_.data_offset + static_cast<std::uint64_t>(frame_index) * header_.block_align;
    const std::uint64_t limit = std::min<std::uint64_t>(buf_size_, header_.data_offset + header_.data_size);
    if (off + header_.block_align > limit) return false;

    std::vector<std::uint8_t> packet(header_.block_align);
    memory.copy_out(buf_addr_ + static_cast<std::uint32_t>(off), packet);

    float *planes[2] = {left_f_.data(), right_f_.data()};
    int nb_samples = 0;
    const int consumed =
        (at3p_ != nullptr)
            ? atrac3p_decode_frame(at3p_, planes, &nb_samples, packet.data(), static_cast<int>(packet.size()))
            : atrac3_decode_frame(at3_, planes, &nb_samples, packet.data(), static_cast<int>(packet.size()));
    if (consumed < 0 || nb_samples <= 0) return false;

    const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(nb_samples), header_.frame_samples);
    cached_stereo_.assign(header_.frame_samples * 2u, 0);
    const float *right = (header_.channels == 2u) ? right_f_.data() : left_f_.data();
    for (std::size_t i = 0u; i < n; ++i) {
        cached_stereo_[i * 2u + 0u] = float_to_s16(left_f_[i]);
        cached_stereo_[i * 2u + 1u] = float_to_s16(right[i]);
    }
    return true;
}

bool AtracSlot::load_cached_frame(const psprecomp::GuestMemory &memory, std::int64_t frame_index) {
    if (frame_index == cached_frame_) return true;
    cached_stereo_.assign(header_.frame_samples * 2u, 0);

    if (frame_index != next_frame_) {
        flush_decoder();
        const std::int64_t warm_start = std::max<std::int64_t>(frame_index - 2, 0);
        for (std::int64_t w = warm_start; w < frame_index; ++w) {
            (void)decode_stream_frame(memory, w);
        }
    }
    const bool ok = decode_stream_frame(memory, frame_index);
    if (!ok) std::fill(cached_stereo_.begin(), cached_stereo_.end(), std::int16_t{0});
    next_frame_ = frame_index + 1;
    cached_frame_ = frame_index;
    return ok;
}

AtracDecodeResult AtracSlot::decode_next(const psprecomp::GuestMemory &memory,
                                         std::vector<std::int16_t> &out_stereo_pcm) {
    if (!has_data_) return {atrac_error::kNoData, 0u, true, -1};
    if (position_ > header_.end_sample) return {atrac_error::kAllDataDecoded, 0u, true, -1};

    const bool loops = is_looping() && position_ <= header_.loop_end;
    const std::int32_t stop = loops ? header_.loop_end : header_.end_sample;
    const std::int64_t frame_samples = static_cast<std::int64_t>(header_.frame_samples);
    const std::int64_t dec_idx = static_cast<std::int64_t>(position_) + header_.leading_skip;
    const std::int64_t frame = dec_idx / frame_samples;
    const std::int64_t first = dec_idx % frame_samples;
    const std::uint32_t count = static_cast<std::uint32_t>(
        std::min<std::int64_t>(frame_samples - first, static_cast<std::int64_t>(stop) - position_ + 1));

    (void)load_cached_frame(memory, frame);
    out_stereo_pcm.resize(static_cast<std::size_t>(count) * 2u);
    std::copy_n(cached_stereo_.data() + first * 2, static_cast<std::size_t>(count) * 2u, out_stereo_pcm.data());

    position_ += static_cast<std::int32_t>(count);
    if (position_ > stop && loops) {
        position_ = header_.loop_start;
        if (loop_num_ > 0) --loop_num_;
    }
    const bool ended = position_ > header_.end_sample;
    return {0u, count, ended, -1};
}

} // namespace ff4_runner::audio
