#pragma once
#include "psprecomp/guest_memory.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace ff4 {

// Context-agnostic predictor for FFIV's GU defaults sequence (0x0891E814):
//   08A0F5EC (depth buffer) -> 08A0F698(6) -> 08A0F7E4 (screen offset) ->
//   08A0F640(2) (scissor enable) -> 08A0F714 (viewport) -> 08A0F7B8 (depth range) ->
//   08A0F698(4) -> 08A0F944 (scissor) -> 08A0F640(8) -> 08A0F980 (blend) ->
//   08A0F920 (depth func) -> 08A0F640(1) -> 08A0F848 (shade model) ->
//   08A0F89C (tex level) -> 08A0F8F4 (tex slope) -> 08A0F704/08A0F6F4 ->
//   08A0F870 (tex filter) -> 08A0F820 (front face) -> 08A0F640(5).
// Reads the active GU context pointer from global+0x48 and command cursor from
// context+0x08 instead of hardcoding context0 or a fixed command-buffer address.
struct GuContextSetupModel {
    static constexpr std::uint32_t kDefaultGlobal = 0x08af6180u;
    static constexpr std::uint32_t kContextStride = 0xfcu;
    static constexpr unsigned kCommandWordCount = 34;

    struct Prediction {
        std::uint32_t context_address = 0;
        std::uint32_t cursor_before = 0;
        std::uint32_t cursor_after = 0;
        std::uint32_t flags_before = 0;
        std::uint32_t flags_after = 0;
        std::array<std::uint32_t, kCommandWordCount> commands{};
    };

    static std::uint32_t load32(const std::vector<std::uint8_t> &ram, std::uint32_t address) {
        const auto physical = psprecomp::GuestMemory::canonical(address);
        if (physical < psprecomp::GuestMemory::kPhysicalBase) {
            throw std::runtime_error("GU setup model read below main RAM");
        }
        const auto offset = physical - psprecomp::GuestMemory::kPhysicalBase;
        if (offset > ram.size() - 4) {
            throw std::runtime_error("GU setup model read out of RAM range");
        }
        std::uint32_t value = 0;
        std::memcpy(&value, ram.data() + offset, 4);
        return value;
    }

    static void store32(std::vector<std::uint8_t> &ram, std::uint32_t address, std::uint32_t value) {
        const auto physical = psprecomp::GuestMemory::canonical(address);
        if (physical < psprecomp::GuestMemory::kPhysicalBase) {
            throw std::runtime_error("GU setup model write below main RAM");
        }
        const auto offset = physical - psprecomp::GuestMemory::kPhysicalBase;
        if (offset > ram.size() - 4) {
            throw std::runtime_error("GU setup model write out of RAM range");
        }
        std::memcpy(ram.data() + offset, &value, 4);
    }

    static Prediction predict_and_apply(std::vector<std::uint8_t> &ram,
                                        std::uint32_t global = kDefaultGlobal) {
        Prediction out;
        out.context_address = load32(ram, global + 0x48);
        if (!out.context_address || (out.context_address & 3)) {
            throw std::runtime_error("GU setup model requires valid active context pointer");
        }
        out.cursor_before = load32(ram, out.context_address + 8);
        if (!out.cursor_before || (out.cursor_before & 3)) {
            throw std::runtime_error("GU setup model requires valid active command cursor");
        }
        out.flags_before = load32(ram, global + 0x44);

        const auto ctx = out.context_address;
        const auto sx = load32(ram, ctx + 0xac);
        const auto sy = load32(ram, ctx + 0xb0);
        const auto ex = load32(ram, ctx + 0xb4);
        const auto ey = load32(ram, ctx + 0xb8);
        const auto prev_start = (sy << 10) | sx;
        const auto prev_end = (ey << 10) | ex;

        const auto depth_offset = load32(ram, ctx + 0xe0);
        const float midpoint = 65535.0f * 0.5f;
        const float scale = midpoint - 65535.0f;
        const float center = midpoint + static_cast<float>(std::bit_cast<std::int32_t>(depth_offset));
        const auto scale_bits = std::bit_cast<std::uint32_t>(scale);
        const auto center_bits = std::bit_cast<std::uint32_t>(center);

        constexpr std::uint32_t kScissorEnd = (271u << 10) | 479u;

        out.commands = {
            // 08A0F5EC: depth buffer 0x00110000, stride 512
            0x9f000200u,
            0x9e110000u,
            // 08A0F698(6): disable state 6
            0x20000000u,
            // 08A0F7E4(0x710, 0x778): screen offset
            0x4c007100u,
            0x4d007780u,
            // 08A0F640(2): enable scissor using existing context scissor box
            0xd4000000u | prev_start,
            0xd5000000u | prev_end,
            0x15000000u,
            0x16000000u | prev_end,
            // 08A0F714(2048, 2048, 480, 272): viewport
            0x42437000u,
            0x43c30800u,
            0x45450000u,
            0x46450000u,
            // 08A0F7B8(65535, 0): depth range
            0x44000000u | (scale_bits >> 8),
            0x47000000u | (center_bits >> 8),
            0xd6000000u,
            0xd700ffffu,
            // 08A0F698(4): disable state 4
            0x21000000u,
            // 08A0F944(0, 0, 480, 272): scissor
            0xd4000000u,
            0xd5000000u | kScissorEnd,
            0x15000000u,
            0x16000000u | kScissorEnd,
            // 08A0F640(8): enable state 8
            0x1c000001u,
            // 08A0F980(0, 2, 3, 0, 0): blend func
            0xdf000032u,
            0xe0000000u,
            0xe1000000u,
            // 08A0F920(7): depth func
            0xde000007u,
            // 08A0F640(1): enable state 1
            0x23000001u,
            // 08A0F848(1): shade model
            0x50000001u,
            // 08A0F89C(2, -8.0f): tex level mode
            0xc8800002u,
            // 08A0F8F4(1.6f): tex slope
            0xd03fccccu,
            // 08A0F870(1, 1): tex filter
            0xc6000101u,
            // 08A0F820(0): front face
            0x9b000001u,
            // 08A0F640(5): enable state 5
            0x1d000001u,
        };

        std::uint32_t cursor = out.cursor_before;
        for (const auto word : out.commands) {
            store32(ram, cursor, word);
            cursor += 4;
        }
        out.cursor_after = cursor;

        // Global depth & enable-flag updates
        store32(ram, global + 0x34, 0x110000u);
        store32(ram, global + 0x38, 512u);
        out.flags_after = (out.flags_before & ~0x50u) | 0x126u;
        store32(ram, global + 0x44, out.flags_after);

        // Active context state updates
        store32(ram, ctx + 8, out.cursor_after);
        store32(ram, ctx + 0xa8, 1u);
        store32(ram, ctx + 0xac, 0u);
        store32(ram, ctx + 0xb0, 0u);
        store32(ram, ctx + 0xb4, 479u);
        store32(ram, ctx + 0xb8, 271u);
        store32(ram, ctx + 0xd0, 0u);
        store32(ram, ctx + 0xd4, 0u);
        store32(ram, ctx + 0xd8, 65535u);
        store32(ram, ctx + 0xdc, 0u);

        return out;
    }
};

} // namespace ff4
