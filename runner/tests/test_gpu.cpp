// Unit tests for GE processor, software VRAM rasterizer,
// CLUT texture decoder, CALL/RET+ORIGIN stack, stall resumption, TRXKICK,
// and headless PNG framebuffer capture.
#include "gpu/d3d11_ge_backend.hpp"
#include "gpu/framebuffer_capture.hpp"
#include "gpu/ge_processor.hpp"
#include "psprecomp/guest_memory.hpp"

#include <bit>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

std::uint32_t ge_cmd(std::uint32_t op, std::uint32_t data) {
    return (op << 24u) | (data & 0x00FFFFFFu);
}

std::uint32_t ge_float24(std::uint32_t op, float value) {
    return ge_cmd(op, std::bit_cast<std::uint32_t>(value) >> 8u);
}

void write_words(psprecomp::GuestMemory &mem, std::uint32_t addr,
                 const std::vector<std::uint32_t> &words) {
    for (std::size_t i = 0; i < words.size(); ++i)
        mem.store32(addr + static_cast<std::uint32_t>(i * 4u), words[i]);
}

void test_clearmode_and_scissor() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kZb = 0x04110000u;
    constexpr std::uint32_t kVerts = 0x08900000u;
    constexpr std::uint32_t kList = 0x08901000u;

    // Seed framebuffer & depth with sentinels.
    for (std::uint32_t y = 0; y < 16u; ++y) {
        for (std::uint32_t x = 0; x < 16u; ++x) {
            mem.store32(kFb + (y * 512u + x) * 4u, 0x11223344u);
            mem.store16(kZb + (y * 512u + x) * 2u, 0x5555u);
        }
    }

    // VTYPE = THROUGH (1<<23) | POS_16BIT (2<<7) | COLOR_8888 (7<<2) = 0x80011C
    // Vertex layout: color(4B @ 0), x(2B @ 4), y(2B @ 6), z(2B @ 8), pad(2B) -> stride 12B.
    auto put_v = [&](std::uint32_t base, std::uint32_t color, std::uint16_t x, std::uint16_t y, std::uint16_t z) {
        mem.store32(base + 0u, color);
        mem.store16(base + 4u, x);
        mem.store16(base + 6u, y);
        mem.store16(base + 8u, z);
        mem.store16(base + 10u, 0u);
    };
    // Pair 0: full clear (color+alpha+depth), v0 color ignored, v1 color = 0xAABBCCDD, z=0x1234
    put_v(kVerts + 0u, 0xDEAD0000u, 0u, 0u, 0x9999u);
    put_v(kVerts + 12u, 0xAABBCCDDu, 16u, 16u, 0x1234u);
    // Pair 1: color-only clear (preserve alpha 0xAA and depth 0x1234)
    put_v(kVerts + 24u, 0u, 4u, 4u, 0u);
    put_v(kVerts + 36u, 0x00102030u, 8u, 8u, 0x7777u);
    // Pair 2: alpha-only clear (preserve RGB 0x102030 and depth 0x1234)
    put_v(kVerts + 48u, 0u, 4u, 4u, 0u);
    put_v(kVerts + 60u, 0xEE000000u, 6u, 6u, 0x8888u);
    // Pair 3: depth-only clear (preserve RGBA 0xEE102030)
    put_v(kVerts + 72u, 0u, 4u, 4u, 0u);
    put_v(kVerts + 84u, 0x00000000u, 6u, 6u, 0x4321u);

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u),                      // PSM = 8888
        ge_cmd(0x9Cu, 0x000000u),               // FBP = 0x04000000
        ge_cmd(0x9Du, 0x040200u),               // FBW = 512
        ge_cmd(0x9Eu, 0x110000u),               // ZBP = 0x04110000
        ge_cmd(0x9Fu, 0x040200u),               // ZBW = 512
        ge_cmd(0xD4u, (4u << 10u) | 4u),        // SCISSOR1 = (4, 4)
        ge_cmd(0xD5u, (11u << 10u) | 11u),      // SCISSOR2 = (11, 11)
        ge_cmd(0x12u, 0x80011Cu),               // VTYPE
        ge_cmd(0x10u, 0x080000u),               // BASE = 0x08000000
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),    // VADDR
        ge_cmd(0xD3u, 0x701u),                  // CLEARMODE color+alpha+depth
        ge_cmd(0x04u, (6u << 16u) | 2u),        // PRIM SPRITES count=2 (auto-advances VADDR!)
        ge_cmd(0xD3u, 0x101u),                  // CLEARMODE color only
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xD3u, 0x201u),                  // CLEARMODE alpha only
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xD3u, 0x401u),                  // CLEARMODE depth only
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xD3u, 0x000u),
        ge_cmd(0x0Fu, 0u),
        ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "clearmode list failed");
    require(exec.finished, "clearmode list did not finish");
    require(ge.vertex_address == kVerts + 96u, "VADDR did not advance across 4 sprite clears");

    // Outside scissor (2,2): untouched sentinel
    require(mem.load32(kFb + (2u * 512u + 2u) * 4u) == 0x11223344u, "scissor failed on clear");
    require(mem.load16(kZb + (2u * 512u + 2u) * 2u) == 0x5555u, "scissor failed on depth clear");
    // Inside scissor (10,10): full clear only (v1 color + z)
    require(mem.load32(kFb + (10u * 512u + 10u) * 4u) == 0xAABBCCDDu, "full clear color mismatch");
    require(mem.load16(kZb + (10u * 512u + 10u) * 2u) == 0x1234u, "full clear depth mismatch");
    // Inside color-only (7,7): RGB updated, alpha + depth preserved
    require(mem.load32(kFb + (7u * 512u + 7u) * 4u) == 0xAA102030u, "color-only clear failed to preserve alpha");
    require(mem.load16(kZb + (7u * 512u + 7u) * 2u) == 0x1234u, "color-only clear modified depth");
    // Inside alpha+depth clear (5,5): RGB preserved, alpha=0xEE, depth=0x4321
    require(mem.load32(kFb + (5u * 512u + 5u) * 4u) == 0xEE102030u, "alpha-only/depth-only clear mismatch");
    require(mem.load16(kZb + (5u * 512u + 5u) * 2u) == 0x4321u, "depth-only clear failed");
}

void test_mirrored_clut8_sprite() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kTex = 0x08910000u;
    constexpr std::uint32_t kClut = 0x08911000u;
    constexpr std::uint32_t kVerts = 0x08912000u;
    constexpr std::uint32_t kList = 0x08913000u;

    // 4-entry CLUT8 (RGBA8888): 0=Red, 1=Green, 2=Blue, 3=White
    mem.store32(kClut + 0u, 0xFF0000FFu);
    mem.store32(kClut + 4u, 0xFF00FF00u);
    mem.store32(kClut + 8u, 0xFFFF0000u);
    mem.store32(kClut + 12u, 0xFFFFFFFFu);

    // 2x2 CLUT8 texture: (0,0)=Red, (1,0)=Green, (0,1)=Blue, (1,1)=White
    mem.store8(kTex + 0u, 0u); mem.store8(kTex + 1u, 1u);
    mem.store8(kTex + 2u, 2u); mem.store8(kTex + 3u, 3u);

    // VTYPE = THROUGH | POS_16BIT (2<<7) | COLOR_8888 (7<<2) | UV_16BIT (2) = 0x80011E
    // Layout: u(2), v(2), color(4), x(2), y(2), z(2), pad(2) -> stride 16B
    // Draw mirrored in X (v0.x=2 -> v1.x=0, u: 0 -> 2) so screen x=0 gets u~1.5 (col 1) and x=1 gets u~0.5 (col 0)!
    // Also set v0.color = 0xFF000000 (black) and v1.color = 0xFFFFFFFF (white) to prove v1 color is used!
    mem.store16(kVerts + 0u, 0u);  mem.store16(kVerts + 2u, 0u);  // v0 uv=(0,0)
    mem.store32(kVerts + 4u, 0xFF000000u);                        // v0 color (must be ignored!)
    mem.store16(kVerts + 8u, 2u);  mem.store16(kVerts + 10u, 0u); mem.store16(kVerts + 12u, 0u); // v0 pos=(2,0)

    mem.store16(kVerts + 16u, 2u); mem.store16(kVerts + 18u, 2u); // v1 uv=(2,2)
    mem.store32(kVerts + 20u, 0xFFFFFFFFu);                       // v1 color = white
    mem.store16(kVerts + 24u, 0u); mem.store16(kVerts + 26u, 2u); mem.store16(kVerts + 28u, 0u); // v1 pos=(0,2)

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u),
        ge_cmd(0x9Cu, 0u),
        ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u),
        ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Eu, 1u),                        // TEXTURE_ENABLE
        ge_cmd(0xC2u, 0u),                        // linear
        ge_cmd(0xC3u, 5u),                        // CLUT8
        ge_cmd(0xB0u, kClut & 0x00FFFFFFu),
        ge_cmd(0xB1u, (kClut >> 8u) & 0xFF0000u),
        ge_cmd(0xC5u, 0x00FF03u),                 // CLUTFMT: RGBA8888, shift=0, mask=0xFF
        ge_cmd(0xC4u, 1u),                        // CLOAD 1 block (32B)
        ge_cmd(0xA0u, kTex & 0x00FFFFFFu),
        ge_cmd(0xA8u, ((kTex >> 8u) & 0xFF0000u) | 2u), // stride=2
        ge_cmd(0xB8u, (1u << 8u) | 1u),           // size 2x2 (1<<1 x 1<<1)
        ge_cmd(0xC9u, 0x100u),                    // TFX=MODULATE, TCC=1
        ge_cmd(0x12u, 0x80011Eu),
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (6u << 16u) | 2u),          // GU_SPRITES count=2
        ge_cmd(0x0Fu, 0u),
        ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "mirrored CLUT8 sprite failed");
    // Horizontally flipped: x=0 gets col 1 (Green/White), x=1 gets col 0 (Red/Blue)!
    require(mem.load32(kFb + (0u * 512u + 0u) * 4u) == 0xFF00FF00u, "mirrored (0,0) expected Green");
    require(mem.load32(kFb + (0u * 512u + 1u) * 4u) == 0xFF0000FFu, "mirrored (1,0) expected Red");
    require(mem.load32(kFb + (1u * 512u + 0u) * 4u) == 0xFFFFFFFFu, "mirrored (0,1) expected White");
    require(mem.load32(kFb + (1u * 512u + 1u) * 4u) == 0xFFFF0000u, "mirrored (1,1) expected Blue");
}

void test_3d_transformed_triangle() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kVerts = 0x08920000u;
    constexpr std::uint32_t kList = 0x08921000u;

    // VTYPE = transformed (THROUGH=0) | POS_FLOAT (3<<7) | COLOR_8888 (7<<2) = 0x00019C
    // Layout: color(4B), x(4B), y(4B), z(4B) -> stride 16B
    auto put_v = [&](std::uint32_t addr, std::uint32_t color, float x, float y, float z) {
        mem.store32(addr + 0u, color);
        mem.store32(addr + 4u, std::bit_cast<std::uint32_t>(x));
        mem.store32(addr + 8u, std::bit_cast<std::uint32_t>(y));
        mem.store32(addr + 12u, std::bit_cast<std::uint32_t>(z));
    };
    // NDC triangle covering center pixel (240, 136)
    put_v(kVerts + 0u, 0xFF00FFFFu, -0.5f, -0.5f, 0.0f);
    put_v(kVerts + 16u, 0xFF00FFFFu, 0.5f, -0.5f, 0.0f);
    put_v(kVerts + 32u, 0xFF00FFFFu, 0.0f, 0.5f, 0.0f);

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u),
        ge_cmd(0x9Cu, 0u),
        ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u),
        ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_float24(0x42u, 240.0f),
        ge_float24(0x43u, -136.0f),
        ge_float24(0x44u, 32767.0f),
        ge_float24(0x45u, 2048.0f),
        ge_float24(0x46u, 2048.0f),
        ge_float24(0x47u, 32767.0f),
        ge_cmd(0x4Cu, 1808u << 4u),
        ge_cmd(0x4Du, 1912u << 4u),
        ge_cmd(0x12u, 0x00019Cu),
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (3u << 16u) | 3u), // GU_TRIANGLES count=3
        ge_cmd(0x0Fu, 0u),
        ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "3D triangle failed");
    require(mem.load32(kFb + (136u * 512u + 240u) * 4u) == 0xFF00FFFFu, "3D triangle center pixel mismatch");
    require(mem.load32(kFb + (0u * 512u + 0u) * 4u) == 0u, "3D triangle bled to (0,0)");
}

void test_call_ret_origin_and_stall() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kMain = 0x08930000u;
    constexpr std::uint32_t kSub = 0x08930400u;

    // Sublist uses ORIGIN (sets OFFSETADDR = kSub) and changes BASE to 0x09000000, then RET.
    // On RET, OFFSETADDR MUST revert to caller's 0x00010000, while BASE stays 0x09000000!
    write_words(mem, kSub, {
        ge_cmd(0x14u, 0u),        // ORIGIN -> offset_address = kSub
        ge_cmd(0x10u, 0x090000u), // BASE -> 0x09000000 (not stacked by CALL/RET)
        ge_cmd(0x0Bu, 0u),        // RET
    });

    write_words(mem, kMain, {
        ge_cmd(0x13u, 0x000100u), // OFFSETADDR = 0x00010000
        ge_cmd(0x10u, 0x080000u), // BASE = 0x08000000
        ge_cmd(0x0Au, (kSub - 0x00010000u) & 0x00FFFFFFu), // CALL kSub
        ge_cmd(0x01u, 0x000020u), // VADDR = BASE(0x09000000) | 0x20 + restored OFFSET(0x00010000) = 0x09010020
        // Stall point here (kMain + 16)
        ge_cmd(0x0Fu, 0x42u),     // FINISH token 0x42
        ge_cmd(0x0Cu, 0u),        // END
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kMain;
    bool cb_called = false;
    std::uint32_t cb_token = 0u;
    auto sink = [&](bool is_finish, std::uint32_t token) {
        if (is_finish) { cb_called = true; cb_token = token; }
    };

    // Execute up to stall at kMain + 16: must stop BEFORE FINISH/END.
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, kMain + 16u, sink), "stalled list failed");
    require(!exec.finished && !cb_called, "stalled list executed past stall address");
    require(exec.next_pc == kMain + 16u, "stalled list next_pc mismatch");
    require(ge.offset_address == 0x00010000u, "RET did not restore caller OFFSETADDR");
    require(ge.base_extended == 0x09000000u, "RET wrongly overwrote BASE");
    require(ge.vertex_address == 0x09010020u, "post-RET VADDR did not combine preserved BASE + restored OFFSETADDR");

    // Advance stall to 0 (unstalled) and resume: must complete and invoke finish callback.
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u, sink), "unstalled resume failed");
    require(exec.finished && cb_called && cb_token == 0x42u, "unstalled finish callback did not fire");
}

void test_trxkick_and_png_capture() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kSrc = 0x08940000u;
    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kList = 0x08941000u;

    // Source 16px-stride RGBA image with a bright pixel at (src_x=2, src_y=1)
    mem.store32(kSrc + (1u * 16u + 2u) * 4u, 0xFF336699u);
    mem.store32(kSrc + (1u * 16u + 3u) * 4u, 0xFFCC8844u);

    write_words(mem, kList, {
        ge_cmd(0xB2u, kSrc & 0x00FFFFFFu),
        ge_cmd(0xB3u, ((kSrc >> 8u) & 0xFF0000u) | 16u),
        ge_cmd(0xB4u, 0x000000u),
        ge_cmd(0xB5u, 0x040200u),                // VRAM 0x04000000 stride=512
        ge_cmd(0xEBu, (1u << 10u) | 2u),         // src (2,1)
        ge_cmd(0xECu, (5u << 10u) | 10u),        // dst (10,5)
        ge_cmd(0xEEu, (0u << 10u) | 1u),         // size 2x1
        ge_cmd(0xEAu, 1u),                       // TRXKICK 32-bit
        ge_cmd(0x0Fu, 0u),
        ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "TRXKICK list failed");
    require(mem.load32(kFb + (5u * 512u + 10u) * 4u) == 0xFF336699u, "TRXKICK pixel 0 mismatch");
    require(mem.load32(kFb + (5u * 512u + 11u) * 4u) == 0xFFCC8844u, "TRXKICK pixel 1 mismatch");

    const auto rgba = ff4_runner::gpu::decode_framebuffer_rgba(mem, {kFb, 512u, 3u, 480u, 272u});
    const auto sum = ff4_runner::gpu::summarize_rgba(rgba);
    require(sum.non_black_pixels == 2u, "framebuffer summary expected 2 non-black pixels");

    const auto tmp_png = std::filesystem::temp_directory_path() / "ff4_recomp_test_gpu.png";
    require(ff4_runner::gpu::write_png_rgba(tmp_png, rgba, 480u, 272u), "PNG write failed");
    require(std::filesystem::file_size(tmp_png) > 100u, "PNG file unexpectedly small");
    std::filesystem::remove(tmp_png);
}

void test_texture_cache_coherency() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kTex = 0x08950000u;
    constexpr std::uint32_t kClutA = 0x08951000u;
    constexpr std::uint32_t kClutB = 0x08951100u;
    constexpr std::uint32_t kVerts = 0x08952000u;
    constexpr std::uint32_t kList1 = 0x08953000u;
    constexpr std::uint32_t kList2 = 0x08953400u;

    mem.store32(kClutA + 0u, 0xFF0000FFu); // Red
    mem.store32(kClutA + 4u, 0xFF00FF00u); // Green
    mem.store32(kClutB + 0u, 0xFFFF0000u); // Blue
    mem.store32(kClutB + 4u, 0xFFFFFFFFu); // White
    mem.store8(kTex + 0u, 0u);
    mem.store8(kTex + 1u, 0u);
    mem.store8(kTex + 2u, 0u);
    mem.store8(kTex + 3u, 0u);

    auto put_sprite = [&](std::uint32_t addr, std::uint16_t x0, std::uint16_t x1) {
        mem.store16(addr + 0u, 0u);  mem.store16(addr + 2u, 0u);
        mem.store32(addr + 4u, 0xFFFFFFFFu);
        mem.store16(addr + 8u, x0);  mem.store16(addr + 10u, 0u); mem.store16(addr + 12u, 0u);
        mem.store16(addr + 16u, 2u); mem.store16(addr + 18u, 2u);
        mem.store32(addr + 20u, 0xFFFFFFFFu);
        mem.store16(addr + 24u, x1); mem.store16(addr + 26u, 2u); mem.store16(addr + 28u, 0u);
    };
    put_sprite(kVerts + 0u, 0u, 2u);
    put_sprite(kVerts + 32u, 2u, 4u);
    put_sprite(kVerts + 64u, 4u, 6u);

    write_words(mem, kList1, {
        ge_cmd(0xD2u, 3u), ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 5u), // CLUT8
        ge_cmd(0xA0u, kTex & 0x00FFFFFFu), ge_cmd(0xA8u, ((kTex >> 8u) & 0xFF0000u) | 2u),
        ge_cmd(0xB8u, (1u << 8u) | 1u), ge_cmd(0xC9u, 0x100u),
        ge_cmd(0xC5u, 0x00FF03u),
        ge_cmd(0x12u, 0x80011Eu), ge_cmd(0x10u, 0x080000u), ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        // Draw 0: Palette A (Red)
        ge_cmd(0xB0u, kClutA & 0x00FFFFFFu), ge_cmd(0xB1u, (kClutA >> 8u) & 0xFF0000u),
        ge_cmd(0xC4u, 1u), ge_cmd(0xCBu, 0u), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Draw 1: Palette B (Blue)
        ge_cmd(0xB0u, kClutB & 0x00FFFFFFu), ge_cmd(0xB1u, (kClutB >> 8u) & 0xFF0000u),
        ge_cmd(0xC4u, 1u), ge_cmd(0xCBu, 0u), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Draw 2: Palette A again -> MUST HIT CACHE despite CLOAD + TEXFLUSH!
        ge_cmd(0xB0u, kClutA & 0x00FFFFFFu), ge_cmd(0xB1u, (kClutA >> 8u) & 0xFF0000u),
        ge_cmd(0xC4u, 1u), ge_cmd(0xCBu, 0u), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec1{};
    exec1.next_pc = kList1;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec1, 0u), "tex cache list1 failed");
    require(mem.load32(kFb + 0u * 4u) == 0xFF0000FFu, "cache draw0 expected Red");
    require(mem.load32(kFb + 2u * 4u) == 0xFFFF0000u, "cache draw1 expected Blue");
    require(mem.load32(kFb + 4u * 4u) == 0xFF0000FFu, "cache draw2 expected Red");
    require(ge.stats.tex_cache_misses == 2u && ge.stats.tex_cache_hits == 1u,
            "expected 2 misses and 1 cache hit across CLOAD+TEXFLUSH palette swap");

    // Now mutate RAM texture bytes to index 1 (Green under Palette A) and run a second list.
    mem.store8(kTex + 0u, 1u);
    mem.store8(kTex + 1u, 1u);
    mem.store8(kTex + 2u, 1u);
    mem.store8(kTex + 3u, 1u);
    write_words(mem, kList2, {
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });
    ff4_runner::gpu::GeListExecution exec2{};
    exec2.next_pc = kList2;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec2, 0u), "tex cache list2 failed");
    require(mem.load32(kFb + 0u * 4u) == 0xFF00FF00u, "mutated RAM texture was not re-decoded");
    require(ge.stats.tex_cache_misses == 3u, "mutated RAM texture should have recorded a cache miss");
}

void test_bezier_patch() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kVerts = 0x08960000u;
    constexpr std::uint32_t kList = 0x08961000u;

    // 4x4 flat bicubic Bezier patch spanning [10..40] x [10..40] in through mode (color 8888 + pos float)
    // VTYPE = THROUGH (1<<23) | POS_FLOAT (3<<7) | COLOR_8888 (7<<2) = 0x80019C, stride = 16B.
    for (std::uint32_t j = 0u; j < 4u; ++j) {
        for (std::uint32_t i = 0u; i < 4u; ++i) {
            const std::uint32_t addr = kVerts + (j * 4u + i) * 16u;
            const float x = 10.0f + static_cast<float>(i) * 10.0f;
            const float y = 10.0f + static_cast<float>(j) * 10.0f;
            mem.store32(addr + 0u, 0xFF2288EEu);
            mem.store32(addr + 4u, std::bit_cast<std::uint32_t>(x));
            mem.store32(addr + 8u, std::bit_cast<std::uint32_t>(y));
            mem.store32(addr + 12u, 0u);
        }
    }

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u), ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x36u, (4u << 8u) | 4u), // PATCHDIVISION 4x4
        ge_cmd(0x37u, 0u),              // PATCHPRIMITIVE = TRIANGLES
        ge_cmd(0x38u, 0u),              // PATCHFACING = normal
        ge_cmd(0x12u, 0x80019Cu),
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x05u, (4u << 8u) | 4u), // BEZIER 4x4
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "bezier patch list failed");
    require(ge.vertex_address == kVerts + 16u * 16u, "BEZIER did not advance VADDR by 16 control points");
    require(ge.stats.triangles == 32u, "4x4 patch division should emit 32 triangles");
    require(mem.load32(kFb + (25u * 512u + 25u) * 4u) == 0xFF2288EEu, "BEZIER interior pixel mismatch");
    require(mem.load32(kFb + (5u * 512u + 5u) * 4u) == 0u, "BEZIER bled outside patch");

    // Also test GE_CMD_SPLINE (0x06) with uniform open ends (utype=3, vtype=3) on a 4x5 control grid (2 patches).
    constexpr std::uint32_t kSplineVerts = 0x08962000u;
    constexpr std::uint32_t kSplineList = 0x08963000u;
    for (std::uint32_t j = 0u; j < 5u; ++j) {
        for (std::uint32_t i = 0u; i < 4u; ++i) {
            const std::uint32_t addr = kSplineVerts + (j * 4u + i) * 16u;
            const float x = 60.0f + static_cast<float>(i) * 10.0f;
            const float y = 60.0f + static_cast<float>(j) * 10.0f;
            mem.store32(addr + 0u, 0xFF44CC88u);
            mem.store32(addr + 4u, std::bit_cast<std::uint32_t>(x));
            mem.store32(addr + 8u, std::bit_cast<std::uint32_t>(y));
            mem.store32(addr + 12u, 0u);
        }
    }
    write_words(mem, kSplineList, {
        ge_cmd(0x36u, (2u << 8u) | 2u),
        ge_cmd(0x01u, kSplineVerts & 0x00FFFFFFu),
        ge_cmd(0x06u, (3u << 18u) | (3u << 16u) | (5u << 8u) | 4u), // SPLINE 4x5 open-open
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });
    ff4_runner::gpu::GeListExecution exec2{};
    exec2.next_pc = kSplineList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec2, 0u), "spline patch list failed");
    require(ge.vertex_address == kSplineVerts + 20u * 16u, "SPLINE did not advance VADDR by 20 control points");
    require(mem.load32(kFb + (80u * 512u + 75u) * 4u) == 0xFF44CC88u, "SPLINE interior pixel mismatch");
}

void test_through_mode_ignores_cull_and_crack_free_diagonal() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kVerts = 0x08970000u;
    constexpr std::uint32_t kList = 0x08971000u;

    // 4-vertex TRIANGLE_STRIP covering [10..70) x [10..50) in THROUGH mode with culling enabled.
    // Even triangle has one winding, odd triangle has the opposite winding; in THROUGH mode
    // PSP hardware disables back-face culling AND the shared diagonal must have zero 1px cracks.
    auto put_v = [&](std::uint32_t i, float x, float y, std::uint32_t color) {
        const std::uint32_t a = kVerts + i * 16u;
        mem.store32(a + 0u, color);
        mem.store32(a + 4u, std::bit_cast<std::uint32_t>(x));
        mem.store32(a + 8u, std::bit_cast<std::uint32_t>(y));
        mem.store32(a + 12u, 0u);
    };
    put_v(0u, 10.0f, 10.0f, 0xFFAA4422u);
    put_v(1u, 70.0f, 10.0f, 0xFFAA4422u);
    put_v(2u, 10.0f, 50.0f, 0xFFAA4422u);
    put_v(3u, 70.0f, 50.0f, 0xFFAA4422u);

    // Also draw a 2-triangle list with opposite explicit windings across [100..183) x [15..63).
    put_v(4u, 100.0f, 15.0f, 0xFFCC3311u);
    put_v(5u, 183.0f, 15.0f, 0xFFCC3311u);
    put_v(6u, 100.0f, 63.0f, 0xFFCC3311u);
    put_v(7u, 183.0f, 15.0f, 0xFFCC3311u);
    put_v(8u, 100.0f, 63.0f, 0xFFCC3311u);
    put_v(9u, 183.0f, 63.0f, 0xFFCC3311u);

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u), ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Du, 1u), ge_cmd(0x9Bu, 1u), // CULL enabled (CW)
        ge_cmd(0x12u, 0x80019Cu),             // THROUGH + COLOR_8888 + POS_FLOAT
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (4u << 16u) | 4u),      // TRIANGLE_STRIP (4 verts)
        ge_cmd(0x04u, (3u << 16u) | 6u),      // TRIANGLES (6 verts, opposite windings)
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "THROUGH cull/diagonal list failed");

    for (std::uint32_t y = 10u; y < 50u; ++y) {
        for (std::uint32_t x = 10u; x < 70u; ++x) {
            require(mem.load32(kFb + (y * 512u + x) * 4u) == 0xFFAA4422u,
                    "THROUGH triangle strip missed pixel (culling or diagonal crack)");
        }
    }
    for (std::uint32_t y = 15u; y < 63u; ++y) {
        for (std::uint32_t x = 100u; x < 183u; ++x) {
            require(mem.load32(kFb + (y * 512u + x) * 4u) == 0xFFCC3311u,
                    "THROUGH opposite-winding diagonal quad had crack or culled half");
        }
    }
}

void test_stencil_masking_and_ops() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kVerts = 0x08972000u;
    constexpr std::uint32_t kList = 0x08973000u;

    // VTYPE = THROUGH | COLOR_8888 | POS_16 = 0x80011C (stride 12B: color@0, x@4, y@6, z@8)
    auto put_sprite = [&](std::uint32_t idx, std::int16_t x0, std::int16_t y0,
                          std::int16_t x1, std::int16_t y1, std::uint32_t color) {
        const std::uint32_t a0 = kVerts + idx * 24u;
        const std::uint32_t a1 = a0 + 12u;
        mem.store32(a0 + 0u, color);
        mem.store16(a0 + 4u, static_cast<std::uint16_t>(x0));
        mem.store16(a0 + 6u, static_cast<std::uint16_t>(y0));
        mem.store16(a0 + 8u, 0u);
        mem.store32(a1 + 0u, color);
        mem.store16(a1 + 4u, static_cast<std::uint16_t>(x1));
        mem.store16(a1 + 6u, static_cast<std::uint16_t>(y1));
        mem.store16(a1 + 8u, 0u);
    };
    put_sprite(0u, 0, 0, 40, 40, 0x00102030u);   // Clear area with alpha(stencil)=0
    put_sprite(1u, 10, 10, 30, 30, 0xFF884411u); // Upper menu box: writes stencil=1
    put_sprite(2u, 5, 5, 35, 35, 0xFF00FF00u);   // Lower text: only draws where stencil == 0; sfail=INCR

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u), ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x50u, 1u), // SHADEMODE = Gouraud (must be independent of 0x24 STENCILTESTENABLE!)
        ge_cmd(0x12u, 0x80011Cu),
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        // Sprite 0: clear stencil to 0
        ge_cmd(0x24u, 0u),
        ge_cmd(0x04u, (6u << 16u) | 2u),
        // Sprite 1: upper box writes stencil=1 (func=ALWAYS(1), ref=1, mask=FF; zpass=REPLACE(2))
        ge_cmd(0x24u, 1u),
        ge_cmd(0xDCu, 0xFF0101u),
        ge_cmd(0xDDu, (2u << 16u) | (0u << 8u) | 0u),
        ge_cmd(0x04u, (6u << 16u) | 2u),
        // Sprite 2: lower box tests ref(0) == dst_stencil; on fail, sfail=INCR(4) increments alpha without touching RGB
        ge_cmd(0xDCu, 0xFF0002u),
        ge_cmd(0xDDu, (0u << 16u) | (0u << 8u) | 4u),
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "stencil test list failed");
    require(ge.shade_gouraud, "0x24 STENCILTESTENABLE wrongly modified shade_gouraud");

    // Inside upper box (20,20): RGB must stay 0x884411 (lower green blocked!) and stencil incremented 1 -> 2 by sfail=INCR.
    const std::uint32_t inside = mem.load32(kFb + (20u * 512u + 20u) * 4u);
    require((inside & 0x00FFFFFFu) == 0x00884411u, "stencil failed to protect upper menu box RGB");
    require((inside >> 24u) == 2u, "stencil sfail=INCR did not increment destination alpha 1 -> 2");

    // Outside upper box (7,7): stencil was 0, so lower green drew and zpass=KEEP preserved alpha=0.
    const std::uint32_t outside = mem.load32(kFb + (7u * 512u + 7u) * 4u);
    require((outside & 0x00FFFFFFu) == 0x0000FF00u, "unmasked region did not receive lower draw");
    require((outside >> 24u) == 0u, "stencil zpass=KEEP did not preserve alpha=0");
}

void test_linear_vram_rtt_color_double_bilinear_and_dither() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kRtt = 0x04088000u;
    constexpr std::uint32_t kRtt565 = 0x04154000u;
    constexpr std::uint32_t kVerts = 0x08974000u;
    constexpr std::uint32_t kList = 0x08975000u;

    // Seed linear RGBA8888 VRAM RTT (stride 512) with 2 adjacent texels: (0,0)=0xFF000040, (1,0)=0xFF000080.
    mem.store32(kRtt + 0u, 0xFF000040u);
    mem.store32(kRtt + 4u, 0xFF000080u);

    // VTYPE = THROUGH | UV_16 | COLOR_8888 | POS_16 = 0x80011E (stride 16B)
    auto put_uv_sprite = [&](std::uint32_t idx, std::uint16_t u0, std::uint16_t v0,
                             std::uint16_t u1, std::uint16_t v1,
                             std::int16_t x0, std::int16_t y0, std::int16_t x1, std::int16_t y1) {
        const std::uint32_t a0 = kVerts + idx * 32u;
        const std::uint32_t a1 = a0 + 16u;
        mem.store16(a0 + 0u, u0); mem.store16(a0 + 2u, v0);
        mem.store32(a0 + 4u, 0xFFFFFFFFu);
        mem.store16(a0 + 8u, static_cast<std::uint16_t>(x0));
        mem.store16(a0 + 10u, static_cast<std::uint16_t>(y0));
        mem.store16(a0 + 12u, 0u);
        mem.store16(a1 + 0u, u1); mem.store16(a1 + 2u, v1);
        mem.store32(a1 + 4u, 0xFFFFFFFFu);
        mem.store16(a1 + 8u, static_cast<std::uint16_t>(x1));
        mem.store16(a1 + 10u, static_cast<std::uint16_t>(y1));
        mem.store16(a1 + 12u, 0u);
    };
    // Sprite 0: 1:1 nearest sample of (0,0) with color_double=1 -> R=0x40*2=0x80
    put_uv_sprite(0u, 0u, 0u, 1u, 1u, 0, 0, 1, 1);
    // Sprite 1: 2x horizontal stretch of [0..2) -> [10..14) with bilinear filter: x=11 samples u=0.75 (0.25 from center 0.5)
    put_uv_sprite(1u, 0u, 0u, 2u, 1u, 10, 0, 14, 1);
    // Sprite 2: 4x1 RGB5650 dither test into kRtt565
    put_uv_sprite(2u, 0u, 0u, 1u, 1u, 0, 0, 4, 1);

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u), ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 3u), // linear RGBA8888
        ge_cmd(0xA0u, kRtt & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040200u),
        ge_cmd(0xB8u, (5u << 8u) | 5u), // 32x32
        ge_cmd(0xC7u, 0x0101u),         // CLAMP
        ge_cmd(0xC6u, 0x000000u),       // NEAREST
        ge_cmd(0xC9u, 0x010100u),       // MODULATE + alpha + color_double=1
        ge_cmd(0x12u, 0x80011Eu),
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (6u << 16u) | 2u), // Sprite 0
        // Switch to bilinear filter + color_double=0 for Sprite 1
        ge_cmd(0xC6u, 0x000101u),
        ge_cmd(0xC9u, 0x000100u),
        ge_cmd(0x04u, (6u << 16u) | 2u), // Sprite 1
        // Switch to RGB5650 RTT with 4x4 dither matrix [0, +4, -4, 0] on row 0
        ge_cmd(0xD2u, 0u), ge_cmd(0x9Cu, kRtt565 & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040100u),
        ge_cmd(0x20u, 1u), ge_cmd(0xE2u, 0x0000C40u), // row 0: [0, +4, -4 (0xC), 0]
        ge_cmd(0xC6u, 0x000000u),
        ge_cmd(0x04u, (6u << 16u) | 2u), // Sprite 2
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "linear RTT / color_double / bilinear list failed");
    require(ge.stats.tex_cache_misses == 0u, "linear RGBA8888 VRAM RTT should bypass decode cache (0 misses)");
    require((mem.load32(kFb + 0u) & 0xFFu) == 0x80u, "color_double=1 did not double R channel 0x40 -> 0x80");
    // Bilinear at x=11 samples u=0.75 (0.25 blend from 0x40 toward 0x80 -> 0x50).
    const std::uint32_t lin_r = mem.load32(kFb + 11u * 4u) & 0xFFu;
    require(lin_r >= 0x4Eu && lin_r <= 0x52u, "bilinear filter did not blend between adjacent RTT texels");
    // Dithered RGB5650 row 0: src R=0x40=64 (64>>3=8); at x=2, d=-4 -> 60>>3=7!
    const std::uint16_t d0 = mem.load16(kRtt565 + 0u);
    const std::uint16_t d2 = mem.load16(kRtt565 + 4u);
    require((d0 & 0x1Fu) == 8u && (d2 & 0x1Fu) == 7u, "PSP 4x4 dither matrix did not shift RGB5650 quantization");
}

void test_through_exact_sprite_uv_boundaries() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kAtlas = 0x08980000u;
    constexpr std::uint32_t kVerts = 0x089D0000u;
    constexpr std::uint32_t kList = 0x089D1000u;

    // 256x256 RGBA8888 font atlas: fill border around [100..108) x [100..112) with red sentinel,
    // and interior with white. Exact 1:1 THROUGH sprites (both NEAREST and LINEAR) must never bleed red!
    for (std::uint32_t y = 98u; y <= 113u; ++y) {
        for (std::uint32_t x = 98u; x <= 109u; ++x) {
            const bool inside = (x >= 100u && x < 108u && y >= 100u && y < 112u);
            mem.store32(kAtlas + (y * 256u + x) * 4u, inside ? 0xFFFFFFFFu : 0xFF0000FFu);
        }
    }

    auto put_glyph = [&](std::uint32_t idx, std::int16_t dx) {
        const std::uint32_t a0 = kVerts + idx * 32u;
        const std::uint32_t a1 = a0 + 16u;
        mem.store16(a0 + 0u, 100u); mem.store16(a0 + 2u, 100u);
        mem.store32(a0 + 4u, 0xFFFFFFFFu);
        mem.store16(a0 + 8u, dx);   mem.store16(a0 + 10u, 20u); mem.store16(a0 + 12u, 0u);
        mem.store16(a1 + 0u, 108u); mem.store16(a1 + 2u, 112u);
        mem.store32(a1 + 4u, 0xFFFFFFFFu);
        mem.store16(a1 + 8u, static_cast<std::int16_t>(dx + 8));
        mem.store16(a1 + 10u, 32u); mem.store16(a1 + 12u, 0u);
    };
    put_glyph(0u, 40);
    put_glyph(1u, 60);

    write_words(mem, kList, {
        ge_cmd(0xD2u, 3u), ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 3u),
        ge_cmd(0xA0u, kAtlas & 0x00FFFFFFu), ge_cmd(0xA8u, ((kAtlas >> 8u) & 0xFF0000u) | 256u),
        ge_cmd(0xB8u, (8u << 8u) | 8u), // 256x256
        ge_cmd(0xC7u, 0x0101u),
        ge_cmd(0xC9u, 0x000100u),
        ge_cmd(0x12u, 0x80011Eu),
        ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0xC6u, 0x000000u),       // NEAREST
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xC6u, 0x000101u),       // LINEAR (exact 1:1 sprite centers must still hit zero sentinel bleed)
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "exact THROUGH sprite UV test failed");
    for (std::uint32_t dx : {40u, 60u}) {
        for (std::uint32_t y = 20u; y < 32u; ++y) {
            for (std::uint32_t x = dx; x < dx + 8u; ++x) {
                require(mem.load32(kFb + (y * 512u + x) * 4u) == 0xFFFFFFFFu,
                        "1:1 THROUGH glyph sprite bled sentinel texel at boundary");
            }
        }
    }
}

void test_rgb5650_feedback_rtt_downsample_roundtrip() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kFeedback = 0x04154000u;
    constexpr std::uint32_t kRamCopy = 0x08980000u;
    constexpr std::uint32_t kOutFb = 0x04088000u;
    constexpr std::uint32_t kVerts = 0x08900000u;
    constexpr std::uint32_t kVerts2 = 0x08900100u;
    constexpr std::uint32_t kList = 0x08901000u;
    constexpr std::uint32_t kList2 = 0x08901400u;

    // Paint 4 colored quadrants into 480x272 RGBA8888 framebuffer (Red, Green, Blue, White).
    for (std::uint32_t y = 0u; y < 272u; ++y) {
        for (std::uint32_t x = 0u; x < 480u; ++x) {
            std::uint32_t c = 0xFFFFFFFFu;
            if (x < 240u && y < 136u) c = 0xFF0000FFu;      // Red
            else if (x >= 240u && y < 136u) c = 0xFF00FF00u; // Green
            else if (x < 240u && y >= 136u) c = 0xFFFF0000u; // Blue
            mem.store32(kFb + (y * 512u + x) * 4u, c);
        }
    }

    // FF4 L_089071F8 exact 4-slice GU_SPRITES (vtype=800102) 480x272 -> 256x256 RGB5650 downsample.
    auto put_v = [&](std::uint32_t base, std::uint16_t u, std::uint16_t v, std::int16_t x, std::int16_t y) {
        mem.store16(base + 0u, u);
        mem.store16(base + 2u, v);
        mem.store16(base + 4u, static_cast<std::uint16_t>(x));
        mem.store16(base + 6u, static_cast<std::uint16_t>(y));
        mem.store16(base + 8u, 0u);
    };
    put_v(kVerts + 0u, 0u, 0u, 0, 0);
    put_v(kVerts + 10u, 120u, 272u, 64, 256);
    put_v(kVerts + 20u, 120u, 0u, 64, 0);
    put_v(kVerts + 30u, 240u, 272u, 128, 256);
    put_v(kVerts + 40u, 240u, 0u, 128, 0);
    put_v(kVerts + 50u, 360u, 272u, 192, 256);
    put_v(kVerts + 60u, 360u, 0u, 192, 0);
    put_v(kVerts + 70u, 480u, 272u, 256, 256);

    write_words(mem, kList, {
        ge_cmd(0x9Cu, kFeedback & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040100u),
        ge_cmd(0xD2u, 0u), // RGB5650
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (255u << 10u) | 255u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0x21u, 0u), ge_cmd(0x22u, 0u), ge_cmd(0x23u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x55u, 0xFFFFFFu), ge_cmd(0x58u, 0xFFu),
        ge_cmd(0xA0u, kFb & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040200u),
        ge_cmd(0xB8u, 0x0909u), // 512x512
        ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 3u), ge_cmd(0xC6u, 0u), ge_cmd(0xC7u, 0x0101u),
        ge_cmd(0xC9u, 0x000100u), ge_cmd(0xCBu, 0u),
        ge_cmd(0x12u, 0x800102u),
        ge_cmd(0x10u, 0x080000u), ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (6u << 16u) | 8u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "RGB5650 FeedBackTex downsample failed");

    // Copy VRAM 0x04154000 -> guest RAM (as FF4 L_0881B234 does into CrossfadeTexture).
    for (std::uint32_t i = 0u; i < 256u * 256u * 2u; i += 4u) {
        mem.store32(kRamCopy + i, mem.load32(kFeedback + i));
    }

    // Sample the RAM RGB5650 texture back onto a 256x256 THROUGH sprite in kOutFb.
    put_v(kVerts2 + 0u, 0u, 0u, 0, 0);
    put_v(kVerts2 + 10u, 256u, 256u, 256, 256);
    write_words(mem, kList2, {
        ge_cmd(0x9Cu, kOutFb & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD2u, 3u), // RGBA8888
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (255u << 10u) | 255u),
        ge_cmd(0xA0u, kRamCopy & 0x00FFFFFFu), ge_cmd(0xA8u, ((kRamCopy >> 8u) & 0x0F0000u) | 256u),
        ge_cmd(0xB8u, 0x0808u), // 256x256
        ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 0u), ge_cmd(0xC6u, 0x0101u), ge_cmd(0xC7u, 0x0101u),
        ge_cmd(0xC9u, 0x000100u), ge_cmd(0xCBu, 0u),
        ge_cmd(0x12u, 0x800102u),
        ge_cmd(0x10u, 0x080000u), ge_cmd(0x01u, kVerts2 & 0x00FFFFFFu),
        ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec2{};
    exec2.next_pc = kList2;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec2, 0u), "RGB5650 CrossfadeTexture roundtrip failed");

    require(mem.load32(kOutFb + (64u * 512u + 64u) * 4u) == 0xFF0000FFu, "RGB5650 RTT Q0 should be red");
    require(mem.load32(kOutFb + (64u * 512u + 192u) * 4u) == 0xFF00FF00u, "RGB5650 RTT Q1 should be green");
    require(mem.load32(kOutFb + (192u * 512u + 64u) * 4u) == 0xFFFF0000u, "RGB5650 RTT Q2 should be blue");
    require(mem.load32(kOutFb + (192u * 512u + 192u) * 4u) == 0xFFFFFFFFu, "RGB5650 RTT Q3 should be white");
}

void test_stencil_always_replace_zero_keep_fast_path() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kZb = 0x04110000u;
    constexpr std::uint32_t kVerts = 0x08900000u;
    constexpr std::uint32_t kList = 0x08901000u;

    // Seed FB with alpha=0x55 and Z=200 (0..31) / Z=50 (32..63).
    for (std::uint32_t y = 0u; y < 32u; ++y) {
        for (std::uint32_t x = 0u; x < 64u; ++x) {
            mem.store32(kFb + (y * 512u + x) * 4u, 0x55102030u);
            mem.store16(kZb + (y * 512u + x) * 2u, x < 32u ? 200u : 50u);
        }
    }

    // VTYPE = THROUGH | COLOR_8888 | POS_16BIT = 0x80011C (12B stride).
    auto put_v = [&](std::uint32_t base, std::uint32_t col, std::int16_t x, std::int16_t y, std::uint16_t z) {
        mem.store32(base + 0u, col);
        mem.store16(base + 4u, static_cast<std::uint16_t>(x));
        mem.store16(base + 6u, static_cast<std::uint16_t>(y));
        mem.store16(base + 8u, z);
        mem.store16(base + 10u, 0u);
    };
    // Triangle 0 (x=0..64, y=0..16, z=100): passes GEQUAL for x>=32, fails early-Z for x<32.
    put_v(kVerts + 0u, 0xFFAA4422u, 0, 0, 100u);
    put_v(kVerts + 12u, 0xFFAA4422u, 64, 0, 100u);
    put_v(kVerts + 24u, 0xFFAA4422u, 64, 16, 100u);
    // Sprite 1 (x=32..48, y=16..32, z=100): zpass=ZERO with PMSKA=0x0F (preserves low nibble 0x5 -> 0x05).
    put_v(kVerts + 36u, 0xFF112233u, 32, 16, 100u);
    put_v(kVerts + 48u, 0xFF112233u, 48, 32, 100u);
    // Line 2 (x=48..63, y=24, z=100): zpass=REPLACE ref=0x77, PMSKA=0x00.
    put_v(kVerts + 60u, 0xFFCC8844u, 48, 24, 100u);
    put_v(kVerts + 72u, 0xFFCC8844u, 63, 24, 100u);

    write_words(mem, kList, {
        ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0x9Eu, kZb & 0x00FFFFFFu), ge_cmd(0x9Fu, 0x040200u),
        ge_cmd(0xD2u, 3u), ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (31u << 10u) | 63u),
        ge_cmd(0x1Eu, 0u), ge_cmd(0x21u, 0u), ge_cmd(0x22u, 0u),
        ge_cmd(0x23u, 1u), ge_cmd(0xDEu, 7u), ge_cmd(0xE7u, 0u), // ZTEST GEQUAL, zwrite on
        ge_cmd(0x24u, 1u), // STENCIL ON
        ge_cmd(0xDCu, 0xFF0001u | (0x3Au << 8u)), // func=ALWAYS(1), ref=0x3A, mask=0xFF
        ge_cmd(0xDDu, 0x020000u),                 // sfail=KEEP, zfail=KEEP, zpass=REPLACE(2)
        ge_cmd(0xE8u, 0u), ge_cmd(0xE9u, 0u),
        ge_cmd(0x12u, 0x80011Cu),
        ge_cmd(0x10u, 0x080000u), ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (3u << 16u) | 3u), // TRIANGLE with zpass=REPLACE(0x3A)
        ge_cmd(0xDDu, 0x010000u),        // zpass=ZERO(1)
        ge_cmd(0xE9u, 0x0Fu),            // PMSKA protects low nibble
        ge_cmd(0x04u, (6u << 16u) | 2u), // SPRITE with zpass=ZERO + PMSKA=0x0F
        ge_cmd(0xDCu, 0xFF0001u | (0x77u << 8u)), // ref=0x77
        ge_cmd(0xDDu, 0x020000u),        // zpass=REPLACE(2)
        ge_cmd(0xE9u, 0x00u),
        ge_cmd(0x04u, (1u << 16u) | 2u), // LINE with zpass=REPLACE(0x77)
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "stencil ALWAYS fast-path list failed");

    // Early-Z rejected pixel (x=20, y=2): must remain untouched (0x55102030).
    require(mem.load32(kFb + (2u * 512u + 20u) * 4u) == 0x55102030u,
            "early-Z rejected pixel should preserve color and stencil");
    // Triangle Z-passed pixel (x=50, y=2): RGB=0xAA4422, alpha replaced with stencil_ref 0x3A.
    require(mem.load32(kFb + (2u * 512u + 50u) * 4u) == 0x3AAA4422u,
            "triangle stencil ALWAYS+REPLACE fast-path mismatch");
    // Sprite Z-passed pixel (x=40, y=20): RGB=0x112233, alpha=(0x55 & 0x0F) | (0x00 & 0xF0) = 0x05.
    require(mem.load32(kFb + (20u * 512u + 40u) * 4u) == 0x05112233u,
            "sprite stencil ALWAYS+ZERO with PMSKA fast-path mismatch");
    // Line Z-passed pixel (x=55, y=24): RGB=0xCC8844, alpha replaced with 0x77.
    require(mem.load32(kFb + (24u * 512u + 55u) * 4u) == 0x77CC8844u,
            "line stencil ALWAYS+REPLACE fast-path mismatch");
}

void test_antialias_line_fb_texture_no_zbuf_bleed() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04088000u;
    constexpr std::uint32_t kZb = 0x04110000u;      // Lies at rows 272..407 of kFb!
    constexpr std::uint32_t kFeedback = 0x04154000u; // Lies at rows 408..471 of kFb!
    constexpr std::uint32_t kVerts = 0x08900000u;
    constexpr std::uint32_t kList = 0x08901000u;

    // Seed FB with gray shard on left (x<32) and black background on right (x>=32).
    for (std::uint32_t y = 0u; y < 64u; ++y) {
        for (std::uint32_t x = 0u; x < 64u; ++x) {
            mem.store32(kFb + (y * 512u + x) * 4u, x < 32u ? 0xFFA0A0A0u : 0xFF000000u);
        }
    }
    // Seed Z-buffer (rows 272..407) with purple-looking 16-bit Z (0x046A -> #6A046A as RGBA8888)
    // and FeedBackTex (rows 408..471) with green-looking RGB5650 (0xA514 -> #14A514 as RGBA8888).
    for (std::uint32_t i = 0u; i < 0x44000u; i += 2u) mem.store16(kZb + i, 0x046Au);
    for (std::uint32_t i = 0u; i < 0x20000u; i += 2u) mem.store16(kFeedback + i, 0xA514u);

    // VTYPE = THROUGH=0 | POS_FLOAT(3<<7) | UV_FLOAT(3<<0) = 0x000183 (5 floats = 20B stride).
    // Vertex UVs intentionally have v=0.85 (would hit row 435 -> neon green #14A514 if vertex UV used!).
    auto put_v = [&](std::uint32_t base, float u, float v, float x, float y, float z) {
        mem.store32(base + 0u, std::bit_cast<std::uint32_t>(u));
        mem.store32(base + 4u, std::bit_cast<std::uint32_t>(v));
        mem.store32(base + 8u, std::bit_cast<std::uint32_t>(x));
        mem.store32(base + 12u, std::bit_cast<std::uint32_t>(y));
        mem.store32(base + 16u, std::bit_cast<std::uint32_t>(z));
    };
    // Diagonal line crossing the gray/black boundary (x=28..36, y=10..50).
    put_v(kVerts + 0u, 0.25f, 0.65f, 28.0f, 10.0f, 0.0f);
    put_v(kVerts + 20u, 0.75f, 0.85f, 36.0f, 50.0f, 0.0f);

    // Identity world/view/proj, screen-space viewport mapping x->x, y->y.
    write_words(mem, kList, {
        ge_cmd(0x9Cu, kFb & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD2u, 3u), ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (63u << 10u) | 63u),
        ge_float24(0x42u, 1.0f), ge_float24(0x43u, 1.0f), ge_float24(0x44u, 1.0f),
        ge_float24(0x45u, 0.0f), ge_float24(0x46u, 0.0f), ge_float24(0x47u, 0.0f),
        ge_cmd(0x4Cu, 0u), ge_cmd(0x4Du, 0u),
        ge_float24(0x48u, 1.0f), ge_float24(0x49u, 1.0f), ge_float24(0x4Au, 0.0f), ge_float24(0x4Bu, 0.0f),
        ge_cmd(0xA0u, kFb & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040200u),
        ge_cmd(0xB8u, 0x0909u), // 512x512 RGBA8888 (FF4 L_08907960)
        ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 3u), ge_cmd(0xC6u, 0u), ge_cmd(0xC7u, 0x0101u),
        ge_cmd(0xC9u, 0x000003u), // REPLACE, tcc=0
        ge_cmd(0xCBu, 0u), ge_cmd(0x1Eu, 1u),
        ge_cmd(0x21u, 1u), ge_cmd(0xDFu, 0x000032u), // SRC_ALPHA, 1-SRC_ALPHA
        ge_cmd(0x22u, 0u), ge_cmd(0x23u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x17u, 0u), ge_cmd(0x55u, 0xFFFFFFu), ge_cmd(0x58u, 0xFFu),
        ge_cmd(0x25u, 1u), // ANTIALIASENABLE = 1 (GU_LINE_SMOOTH)
        ge_cmd(0x12u, 0x000183u),
        ge_cmd(0x10u, 0x080000u), ge_cmd(0x01u, kVerts & 0x00FFFFFFu),
        ge_cmd(0x04u, (2u << 16u) | 2u), // LINE_STRIP
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "AA LINE_STRIP FB-as-texture test failed");

    bool saw_antialiased_midgray = false;
    for (std::uint32_t y = 0u; y < 64u; ++y) {
        for (std::uint32_t x = 0u; x < 64u; ++x) {
            const std::uint32_t px = mem.load32(kFb + (y * 512u + x) * 4u);
            const std::uint32_t r = px & 0xFFu;
            const std::uint32_t g = (px >> 8u) & 0xFFu;
            const std::uint32_t b = (px >> 16u) & 0xFFu;
            // Every pixel must remain neutral gray/black (R == G == B): zero neon purple or green bleed!
            require(r == g && g == b, "AA LINE_STRIP bled non-gray Z-buffer/FeedBackTex color");
            if (r > 0u && r < 0xA0u) saw_antialiased_midgray = true;
        }
    }
    require(saw_antialiased_midgray, "AA LINE_STRIP should produce smooth intermediate edge blending");
}

void test_hardware_lighting_diffuse_specular_and_unlit_2d() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kTex = 0x08940000u;
    constexpr std::uint32_t kVertsLit = 0x08900000u;
    constexpr std::uint32_t kVerts2D = 0x08900400u;
    constexpr std::uint32_t kList = 0x08901000u;

    for (std::uint32_t y = 0u; y < 32u; ++y)
        for (std::uint32_t x = 0u; x < 96u; ++x)
            mem.store32(kFb + (y * 512u + x) * 4u, 0xFF000000u);

    // 4x4 dark-gray RGBA8888 texture (#404040) so separate specular added AFTER texture stands out clearly.
    for (std::uint32_t i = 0u; i < 16u; ++i) mem.store32(kTex + i * 4u, 0xFF404040u);

    // Lit vertex layout: VTYPE = 0x0001E3 (UV_FLOAT, NRM_FLOAT, POS_FLOAT -> 8 floats = 32B).
    auto put_lit = [&](std::uint32_t base, float u, float v, float nx, float ny, float nz, float x, float y, float z) {
        mem.store32(base + 0u, std::bit_cast<std::uint32_t>(u));
        mem.store32(base + 4u, std::bit_cast<std::uint32_t>(v));
        mem.store32(base + 8u, std::bit_cast<std::uint32_t>(nx));
        mem.store32(base + 12u, std::bit_cast<std::uint32_t>(ny));
        mem.store32(base + 16u, std::bit_cast<std::uint32_t>(nz));
        mem.store32(base + 20u, std::bit_cast<std::uint32_t>(x));
        mem.store32(base + 24u, std::bit_cast<std::uint32_t>(y));
        mem.store32(base + 28u, std::bit_cast<std::uint32_t>(z));
    };
    // Tri A (x=0..30, y=0..30): normal (0,0,1) facing light+viewer -> diffuse + bright separate specular.
    put_lit(kVertsLit + 0u, 0.5f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    put_lit(kVertsLit + 32u, 0.5f, 0.5f, 0.0f, 0.0f, 1.0f, 30.0f, 0.0f, 0.0f);
    put_lit(kVertsLit + 64u, 0.5f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 30.0f, 0.0f);
    // Tri B (x=32..62, y=0..30): normal (0,0,-1) facing away -> ambient only (no diffuse, no specular).
    put_lit(kVertsLit + 96u, 0.5f, 0.5f, 0.0f, 0.0f, -1.0f, 32.0f, 0.0f, 0.0f);
    put_lit(kVertsLit + 128u, 0.5f, 0.5f, 0.0f, 0.0f, -1.0f, 62.0f, 0.0f, 0.0f);
    put_lit(kVertsLit + 160u, 0.5f, 0.5f, 0.0f, 0.0f, -1.0f, 32.0f, 30.0f, 0.0f);

    // 2D-style vertex layout with NO normals: VTYPE = 0x000183 (UV_FLOAT, POS_FLOAT -> 20B).
    auto put_2d = [&](std::uint32_t base, float u, float v, float x, float y, float z) {
        mem.store32(base + 0u, std::bit_cast<std::uint32_t>(u));
        mem.store32(base + 4u, std::bit_cast<std::uint32_t>(v));
        mem.store32(base + 8u, std::bit_cast<std::uint32_t>(x));
        mem.store32(base + 12u, std::bit_cast<std::uint32_t>(y));
        mem.store32(base + 16u, std::bit_cast<std::uint32_t>(z));
    };
    put_2d(kVerts2D + 0u, 0.5f, 0.5f, 64.0f, 0.0f, 0.0f);
    put_2d(kVerts2D + 20u, 0.5f, 0.5f, 94.0f, 0.0f, 0.0f);
    put_2d(kVerts2D + 40u, 0.5f, 0.5f, 64.0f, 30.0f, 0.0f);

    write_words(mem, kList, {
        ge_cmd(0x9Cu, 0u), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD2u, 3u), ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (31u << 10u) | 95u),
        ge_float24(0x42u, 1.0f), ge_float24(0x43u, 1.0f), ge_float24(0x44u, 1.0f),
        ge_float24(0x45u, 0.0f), ge_float24(0x46u, 0.0f), ge_float24(0x47u, 0.0f),
        ge_cmd(0x4Cu, 0u), ge_cmd(0x4Du, 0u),
        ge_float24(0x48u, 1.0f), ge_float24(0x49u, 1.0f), ge_float24(0x4Au, 0.0f), ge_float24(0x4Bu, 0.0f),
        ge_cmd(0xA0u, kTex & 0x00FFFFFFu), ge_cmd(0xA8u, ((kTex >> 8u) & 0x0F0000u) | 4u),
        ge_cmd(0xB8u, 0x0202u), ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 3u), ge_cmd(0xC6u, 0u),
        ge_cmd(0xC7u, 0x0101u), ge_cmd(0xC9u, 0x000100u), ge_cmd(0xCBu, 0u), ge_cmd(0x1Eu, 1u),
        // FF4 glass-shatter lighting config:
        ge_cmd(0x17u, 1u), ge_cmd(0x18u, 1u), ge_cmd(0x19u, 0u), ge_cmd(0x1Au, 0u), ge_cmd(0x1Bu, 0u),
        ge_cmd(0x5Eu, 1u), // LIGHTMODE = separate specular
        ge_cmd(0x5Fu, 1u), // LIGHT0 = directional + diffuse + specular
        ge_float24(0x63u, 0.0f), ge_float24(0x64u, 0.0f), ge_float24(0x65u, 1.0f),
        ge_cmd(0x54u, 0x000000u), ge_cmd(0x55u, 0x808080u), ge_cmd(0x56u, 0xFFFFFFu), ge_cmd(0x57u, 0xFFFFFFu),
        ge_cmd(0x58u, 0xFFu), ge_float24(0x5Bu, 8.0f),
        ge_cmd(0x5Cu, 0x808080u), ge_cmd(0x5Du, 0xFFu),
        ge_cmd(0x8Fu, 0x202020u), ge_cmd(0x90u, 0xFFFFFFu), ge_cmd(0x91u, 0xFFFFFFu),
        ge_cmd(0x12u, 0x0001E3u),
        ge_cmd(0x10u, 0x080000u), ge_cmd(0x01u, kVertsLit & 0x00FFFFFFu),
        ge_cmd(0x04u, (3u << 16u) | 6u), // Tri A + Tri B
        // Switch to 2D-style draw (no normals, white ambient + white material -> exact texture #404040):
        ge_cmd(0x55u, 0xFFFFFFu), ge_cmd(0x5Cu, 0xFFFFFFu),
        ge_cmd(0x12u, 0x000183u),
        ge_cmd(0x01u, kVerts2D & 0x00FFFFFFu),
        ge_cmd(0x04u, (3u << 16u) | 3u), // Tri C
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "hardware lighting test failed");

    const std::uint32_t px_lit = mem.load32(kFb + (5u * 512u + 5u) * 4u);
    const std::uint32_t px_dark = mem.load32(kFb + (5u * 512u + 37u) * 4u);
    const std::uint32_t px_2d = mem.load32(kFb + (5u * 512u + 69u) * 4u);

    // Tri A: texture #404040 * diffuse(1.0) + separate specular(0xFF) -> saturated white 0xFFFFFFFF!
    require((px_lit & 0xFFu) == 0xFFu, "front-lit triangle with separate specular should saturate bright white");
    // Tri B: texture #404040 * ambient(~0.31) -> ~0x14 (much darker than Tri A).
    require((px_dark & 0xFFu) > 0x08u && (px_dark & 0xFFu) < 0x30u,
            "back-facing triangle should receive only ambient lighting");
    // Tri C (no normals, white ambient + white material): exact texture #404040!
    require(px_2d == 0xFF404040u, "2D triangle without normals with lt=1 should preserve exact texture color");
}

void test_multi_flush_vram_texture_coherency() {
    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;

    constexpr std::uint32_t kTexA = 0x04000000u; // 16x16 RGB5650 (cached!)
    constexpr std::uint32_t kBufB = 0x04154000u; // Disjoint VRAM target
    constexpr std::uint32_t kOut = 0x04088000u;
    constexpr std::uint32_t kVerts = 0x08900000u;
    constexpr std::uint32_t kList = 0x08901000u;

    // Seed TexA as pure red (RGB5650 = 0x001F).
    for (std::uint32_t y = 0u; y < 16u; ++y)
        for (std::uint32_t x = 0u; x < 16u; ++x)
            mem.store16(kTexA + (y * 16u + x) * 2u, 0x001Fu);

    auto put_v = [&](std::uint32_t base, std::uint16_t u, std::uint16_t v, std::int16_t x, std::int16_t y) {
        mem.store16(base + 0u, u);
        mem.store16(base + 2u, v);
        mem.store16(base + 4u, static_cast<std::uint16_t>(x));
        mem.store16(base + 6u, static_cast<std::uint16_t>(y));
        mem.store16(base + 8u, 0u);
    };
    put_v(kVerts + 0u, 0u, 0u, 0, 0);
    put_v(kVerts + 10u, 16u, 16u, 16, 16);

    // Single GE list:
    // 1. Sample TexA (red) -> caches TexA at validation_epoch.
    // 2. Render pure green into TexA + TEXFLUSH #1.
    // 3. Render into disjoint kBufB + TEXFLUSH #2 (previously overwrote flushed_vram_lo/hi!).
    // 4. Re-sample TexA -> must see green, NOT stale red!
    write_words(mem, kList, {
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (15u << 10u) | 15u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0x21u, 0u), ge_cmd(0x22u, 0u), ge_cmd(0x23u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x55u, 0xFFFFFFu), ge_cmd(0x58u, 0xFFu),
        ge_cmd(0x12u, 0x800102u), ge_cmd(0x10u, 0x080000u),
        // Step 1: sample TexA -> kOut
        ge_cmd(0x9Cu, kOut & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u), ge_cmd(0xD2u, 3u),
        ge_cmd(0xA0u, kTexA & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040010u), ge_cmd(0xB8u, 0x0404u),
        ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 0u), ge_cmd(0xC6u, 0u), ge_cmd(0xC7u, 0x0101u),
        ge_cmd(0xC9u, 0x000100u), ge_cmd(0xCBu, 0u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Step 2: overwrite TexA with green (untextured) + TEXFLUSH #1
        ge_cmd(0x9Cu, kTexA & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040010u), ge_cmd(0xD2u, 0u),
        ge_cmd(0x1Eu, 0u), ge_cmd(0x55u, 0x00FF00u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xCBu, 0u),
        // Step 3: overwrite disjoint kBufB + TEXFLUSH #2
        ge_cmd(0x9Cu, kBufB & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040010u), ge_cmd(0xD2u, 0u),
        ge_cmd(0x55u, 0xFF0000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xCBu, 0u),
        // Step 4: re-sample TexA -> kOut (must be green!)
        ge_cmd(0x9Cu, kOut & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u), ge_cmd(0xD2u, 3u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0x55u, 0xFFFFFFu),
        ge_cmd(0xA0u, kTexA & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040010u), ge_cmd(0xB8u, 0x0404u),
        ge_cmd(0xC3u, 0u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "multi-flush VRAM coherency list failed");

    require(mem.load32(kOut + (8u * 512u + 8u) * 4u) == 0xFF00FF00u,
            "second disjoint TEXFLUSH caused stale cached VRAM texture");
}

void test_d3d11_hires_nearest_zero_bleed_rtt_and_cpu_fallback() {
    ff4_runner::gpu::D3D11GeBackend backend;
    if (!backend.init(nullptr, 0, 0, 4u) || !backend.ready()) {
        std::cout << "[test_gpu] D3D11 unavailable; skipping D3D11 hardware GE backend tests.\n";
        return;
    }

    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;
    ge.hw_backend = &backend;

    constexpr std::uint32_t kFb0 = 0x04000000u;
    constexpr std::uint32_t kFb1 = 0x04088000u;
    constexpr std::uint32_t kFeedback = 0x04154000u;
    constexpr std::uint32_t kAtlas = 0x08910000u;
    constexpr std::uint32_t kVerts = 0x08920000u;
    constexpr std::uint32_t kList = 0x08930000u;

    // 1) Build 32x16 RGBA8888 atlas: left half (x<16) pure green, right half (x>=16) pure sand.
    constexpr std::uint32_t kGreen = 0xFF00FF00u;
    constexpr std::uint32_t kSand = 0xFF60C0F0u; // R=0xF0, G=0xC0, B=0x60
    for (std::uint32_t y = 0u; y < 16u; ++y) {
        for (std::uint32_t x = 0u; x < 32u; ++x) {
            mem.store32(kAtlas + (y * 32u + x) * 4u, x < 16u ? kGreen : kSand);
        }
    }

    auto put_v = [&](std::uint32_t base, std::uint16_t u, std::uint16_t v, std::int16_t x, std::int16_t y) {
        mem.store16(base + 0u, u);
        mem.store16(base + 2u, v);
        mem.store16(base + 4u, static_cast<std::uint16_t>(x));
        mem.store16(base + 6u, static_cast<std::uint16_t>(y));
        mem.store16(base + 8u, 0u);
    };
    // Sprite 0: sample ONLY sand half [16..32, 0..16] into full 480x272 screen with TFLT=0/0 (NEAREST).
    put_v(kVerts + 0u, 16u, 0u, 0, 0);
    put_v(kVerts + 10u, 32u, 16u, 480, 272);
    // Sprite 1: downsample kFb0 [0..480, 0..272] into kFeedback [0..256, 0..256] (RGB565).
    put_v(kVerts + 20u, 0u, 0u, 0, 0);
    put_v(kVerts + 30u, 480u, 272u, 256, 256);
    // Sprite 2: full-screen clear of kFb1 (black, alpha=0).
    put_v(kVerts + 40u, 0u, 0u, 0, 0);
    put_v(kVerts + 50u, 0u, 0u, 480, 272);
    // Sprite 3: sample kFeedback [0..256, 0..256] as RGB565 (tcc=1) with SRC_ALPHA blend onto kFb1.
    put_v(kVerts + 60u, 0u, 0u, 0, 0);
    put_v(kVerts + 70u, 256u, 256u, 480, 272);

    write_words(mem, kList, {
        // Draw sand-only half of atlas onto kFb0 with TFLT=0/0 (NEAREST).
        ge_cmd(0x9Cu, kFb0 & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD2u, 3u), ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Eu, 1u), ge_cmd(0x21u, 0u), ge_cmd(0x22u, 0u), ge_cmd(0x23u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x55u, 0xFFFFFFu), ge_cmd(0x58u, 0xFFu),
        ge_cmd(0xA0u, kAtlas & 0x00FFFFFFu), ge_cmd(0xA8u, ((kAtlas >> 8u) & 0x0F0000u) | 32u),
        ge_cmd(0xB8u, 0x0405u), // 32x16
        ge_cmd(0xC2u, 0u), ge_cmd(0xC3u, 3u), ge_cmd(0xC6u, 0x0000u), ge_cmd(0xC7u, 0x0101u),
        ge_cmd(0xC9u, 0x000100u), ge_cmd(0xCBu, 0u),
        ge_cmd(0x12u, 0x800102u), ge_cmd(0x10u, 0x080000u),
        ge_cmd(0x01u, kVerts & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Render kFb0 -> offscreen RTT kFeedback (256x256 RGB565).
        ge_cmd(0x9Cu, kFeedback & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040100u),
        ge_cmd(0xD2u, 0u), ge_cmd(0xD5u, (255u << 10u) | 255u),
        ge_cmd(0xA0u, kFb0 & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040200u),
        ge_cmd(0xB8u, 0x0909u), // 512x512
        ge_cmd(0xC3u, 3u), ge_cmd(0xC6u, 0x0101u), ge_cmd(0xCBu, 0u),
        ge_cmd(0x01u, (kVerts + 20u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Clear kFb1 to black (alpha=0) with CLEARMODE, then alpha-blend kFeedback (RGB565, tcc=1) onto kFb1.
        ge_cmd(0x9Cu, kFb1 & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u),
        ge_cmd(0xD2u, 3u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0xD3u, 0x0701u), // CLEARMODE color+alpha+depth
        ge_cmd(0x1Eu, 0u), ge_cmd(0x55u, 0x000000u), ge_cmd(0x58u, 0x00u),
        ge_cmd(0x01u, (kVerts + 40u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0xD3u, 0x0000u), // CLEARMODE off
        ge_cmd(0x1Eu, 1u), ge_cmd(0x21u, 1u), ge_cmd(0xDFu, 0x0032u), // blend ADD SRC_ALPHA INV_SRC_ALPHA
        ge_cmd(0x55u, 0xFFFFFFu), ge_cmd(0x58u, 0xFFu),
        ge_cmd(0xA0u, kFeedback & 0x00FFFFFFu), ge_cmd(0xA8u, 0x040100u),
        ge_cmd(0xB8u, 0x0808u), // 256x256
        ge_cmd(0xC3u, 0u), // RGB5650!
        ge_cmd(0xC9u, 0x000100u), // MODULATE + TCC=1
        ge_cmd(0xCBu, 0u),
        ge_cmd(0x01u, (kVerts + 60u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec{};
    exec.next_pc = kList;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec, 0u), "D3D11 GE test list failed");

    // Verify 4x hi-res readback of kFb0 has exact 1920x1088 size and ZERO green atlas bleed!
    std::vector<std::uint32_t> rgba0;
    std::uint32_t w0 = 0u, h0 = 0u;
    require(backend.readback_framebuffer_rgba(mem, kFb0, 512u, 3u, 480u, 272u, rgba0, w0, h0),
            "D3D11 4x readback failed");
    require(w0 == 1920u && h0 == 1088u && rgba0.size() == 1920u * 1088u,
            "D3D11 4x readback dimensions mismatch");
    for (std::uint32_t px : rgba0) {
        const std::uint32_t r = px & 0xFFu;
        const std::uint32_t g = (px >> 8u) & 0xFFu;
        require(r > g + 20u, "D3D11 TFLT=0/0 NEAREST bled adjacent green tile into sand quad");
    }

    // Verify offscreen RGB565 RTT kFeedback was synced back to Guest VRAM (for CPU-copied effects like battle swirl).
    const std::uint16_t synced_565 = mem.load16(kFeedback + (64u * 256u + 64u) * 2u);
    require(synced_565 != 0u, "D3D11 offscreen RGB565 RTT failed to sync back to Guest VRAM");

    // Verify sampling RGB565 RTT kFeedback with tcc=1 + SRC_ALPHA blend onto kFb1 produced bright sand (t.a == 1.0).
    std::vector<std::uint32_t> rgba1;
    std::uint32_t w1 = 0u, h1 = 0u;
    require(backend.readback_framebuffer_rgba(mem, kFb1, 512u, 3u, 480u, 272u, rgba1, w1, h1),
            "D3D11 RTT blended readback failed");
    const std::uint32_t center1 = rgba1[(h1 / 2u) * w1 + (w1 / 2u)];
    require((center1 & 0xFFu) >= 0xD0u && ((center1 >> 8u) & 0xFFu) >= 0xA0u,
            "D3D11 RGB565 RTT alpha-blended output was black or wrong color");

    // Verify CPU/PSMF VRAM write invalidates GE FBO and falls back cleanly to Guest VRAM.
    require(backend.has_ge_framebuffer(kFb0), "kFb0 should be GE-active before CPU write");
    mem.store32(kFb0 + (10u * 512u + 10u) * 4u, 0xFFFFFF00u);
    backend.notify_cpu_vram_write(kFb0);
    require(!backend.has_ge_framebuffer(kFb0), "notify_cpu_vram_write should clear GE-active flag");
    std::vector<std::uint32_t> rgba_cpu;
    std::uint32_t wc = 0u, hc = 0u;
    require(backend.readback_framebuffer_rgba(mem, kFb0, 512u, 3u, 480u, 272u, rgba_cpu, wc, hc),
            "CPU fallback readback failed");
    require(wc == 480u && hc == 272u && rgba_cpu[10u * 480u + 10u] == 0xFFFFFF00u,
            "CPU/PSMF VRAM fallback pixel mismatch");

    ge.hw_backend = nullptr;
    backend.shutdown();
}

void test_d3d11_blend_with_stencil_replace_and_double_alpha() {
    ff4_runner::gpu::D3D11GeBackend backend;
    if (!backend.init(nullptr, 0, 0, 2u) || !backend.ready()) {
        std::cout << "[test_gpu] D3D11 unavailable; skipping D3D11 blend/stencil tests.\n";
        return;
    }

    psprecomp::GuestMemory mem;
    ff4_runner::gpu::GeContext ge;
    ge.hw_backend = &backend;

    constexpr std::uint32_t kFb = 0x04000000u;
    constexpr std::uint32_t kVerts = 0x08970000u;
    constexpr std::uint32_t kList1 = 0x08971000u;
    constexpr std::uint32_t kList2 = 0x08972000u;
    constexpr std::uint32_t kList3 = 0x08973000u;

    // VTYPE = THROUGH (1<<23) | POS_16BIT (2<<7) | COLOR_8888 (7<<2) = 0x80011C (12B stride).
    auto put_v = [&](std::uint32_t base, std::uint32_t color, std::uint16_t x, std::uint16_t y) {
        mem.store32(base + 0u, color);
        mem.store16(base + 4u, x);
        mem.store16(base + 6u, y);
        mem.store16(base + 8u, 0u);
    };
    auto put_sprite = [&](std::uint32_t idx, std::uint32_t color, std::uint16_t x0, std::uint16_t y0,
                          std::uint16_t x1, std::uint16_t y1) {
        put_v(kVerts + (idx * 2u) * 12u, color, x0, y0);
        put_v(kVerts + (idx * 2u + 1u) * 12u, color, x1, y1);
    };

    // Sprites for Test 1 (opaque red with stencil REPLACE + SRC_ALPHA blend over green)
    put_sprite(0u, 0xFF00C000u, 0u, 0u, 480u, 272u);   // full green bg
    put_sprite(1u, 0xFF0000FFu, 0u, 0u, 240u, 272u);   // left opaque red
    put_sprite(2u, 0xFF0000FFu, 240u, 0u, 480u, 272u); // right opaque red
    put_sprite(3u, 0xFF00FFFFu, 0u, 0u, 480u, 272u);   // full yellow (stencil EQUAL test)
    // Sprites for Test 2 (2*SRC_ALPHA / 1-2*SRC_ALPHA)
    put_sprite(4u, 0x80FF0000u, 0u, 0u, 240u, 272u);   // left blue a=0x80 -> 100% opaque
    put_sprite(5u, 0x40FF0000u, 240u, 0u, 480u, 272u); // right blue a=0x40 -> ~50% blend
    // Sprite for Test 3 (distinct FIXA/FIXB)
    put_sprite(6u, 0xFF0000FFu, 0u, 0u, 480u, 272u);   // full red

    // List 1: Stencil REPLACE (ref=0x80 left, ref=0x00 right) + SRC_ALPHA/INV_SRC_ALPHA blend.
    write_words(mem, kList1, {
        ge_cmd(0x9Cu, kFb & 0x00FFFFFFu), ge_cmd(0x9Du, 0x040200u), ge_cmd(0xD2u, 3u),
        ge_cmd(0xD4u, 0u), ge_cmd(0xD5u, (271u << 10u) | 479u),
        ge_cmd(0x1Eu, 0u), ge_cmd(0x22u, 0u), ge_cmd(0x23u, 0u), ge_cmd(0x27u, 0u), ge_cmd(0x28u, 0u),
        ge_cmd(0xE8u, 0x000000u), ge_cmd(0xE9u, 0x00u),
        ge_cmd(0x12u, 0x80011Cu), ge_cmd(0x10u, 0x080000u),
        // Green background
        ge_cmd(0x21u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x01u, (kVerts + 0u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Left half: blend ADD(SRC_ALPHA, INV_SRC_ALPHA) + stencil ALWAYS REPLACE 0x80
        ge_cmd(0x21u, 1u), ge_cmd(0xDFu, 0x0032u),
        ge_cmd(0x24u, 1u), ge_cmd(0xDCu, 0xFF8001u), ge_cmd(0xDDu, 0x020000u),
        ge_cmd(0x01u, (kVerts + 1u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Right half: blend ADD(SRC_ALPHA, INV_SRC_ALPHA) + stencil ALWAYS REPLACE 0x00
        ge_cmd(0xDCu, 0xFF0001u),
        ge_cmd(0x01u, (kVerts + 2u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });

    ff4_runner::gpu::GeListExecution exec1{};
    exec1.next_pc = kList1;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec1, 0u), "D3D11 stencil+blend list failed");

    std::vector<std::uint32_t> rgba;
    std::uint32_t w = 0u, h = 0u;
    require(backend.readback_framebuffer_rgba(mem, kFb, 512u, 3u, 480u, 272u, rgba, w, h),
            "D3D11 stencil+blend readback failed");
    const std::uint32_t left_px = rgba[(h / 2u) * w + (w / 4u)];
    const std::uint32_t right_px = rgba[(h / 2u) * w + (3u * w / 4u)];
    require((left_px & 0xFFu) >= 250u && ((left_px >> 8u) & 0xFFu) <= 5u && ((left_px >> 16u) & 0xFFu) <= 5u,
            "D3D11 opaque sprite with stencil REPLACE 0x80 rendered translucent");
    require((right_px & 0xFFu) >= 250u && ((right_px >> 8u) & 0xFFu) <= 5u && ((right_px >> 16u) & 0xFFu) <= 5u,
            "D3D11 opaque sprite with stencil REPLACE 0x00 vanished/rendered translucent");

    // Verify hardware stencil buffer stored 0x80 on left and 0x00 on right.
    write_words(mem, kList2, {
        ge_cmd(0x21u, 0u), ge_cmd(0x24u, 1u),
        ge_cmd(0xDCu, 0xFF8002u), ge_cmd(0xDDu, 0x000000u), // EQUAL 0x80, KEEP
        ge_cmd(0x01u, (kVerts + 3u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        // Follow up with Double-Alpha test (List 2 ends after verifying first)
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });
    ff4_runner::gpu::GeListExecution exec2{};
    exec2.next_pc = kList2;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec2, 0u), "D3D11 stencil EQUAL check failed");
    require(backend.readback_framebuffer_rgba(mem, kFb, 512u, 3u, 480u, 272u, rgba, w, h),
            "D3D11 stencil EQUAL readback failed");
    const std::uint32_t eq_left = rgba[(h / 2u) * w + (w / 4u)];
    const std::uint32_t eq_right = rgba[(h / 2u) * w + (3u * w / 4u)];
    require((eq_left & 0xFFu) >= 250u && ((eq_left >> 8u) & 0xFFu) >= 250u && ((eq_left >> 16u) & 0xFFu) <= 5u,
            "D3D11 stencil EQUAL 0x80 did not pass on left half");
    require((eq_right & 0xFFu) >= 250u && ((eq_right >> 8u) & 0xFFu) <= 5u && ((eq_right >> 16u) & 0xFFu) <= 5u,
            "D3D11 stencil EQUAL 0x80 wrongly overwrote right half");

    // List 3: Test 2 (2*SRC_ALPHA [6], 1-2*SRC_ALPHA [7]) and Test 3 (FIXA [10], FIXB [10]).
    write_words(mem, kList3, {
        // Test 2
        ge_cmd(0x21u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x01u, (kVerts + 0u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x21u, 1u), ge_cmd(0xDFu, 0x0076u), // ADD(2*SRC_ALPHA, 1-2*SRC_ALPHA)
        ge_cmd(0x01u, (kVerts + 4u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x01u, (kVerts + 5u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });
    ff4_runner::gpu::GeListExecution exec3{};
    exec3.next_pc = kList3;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec3, 0u), "D3D11 double-alpha list failed");
    require(backend.readback_framebuffer_rgba(mem, kFb, 512u, 3u, 480u, 272u, rgba, w, h),
            "D3D11 double-alpha readback failed");
    const std::uint32_t da_left = rgba[(h / 2u) * w + (w / 4u)];
    const std::uint32_t da_right = rgba[(h / 2u) * w + (3u * w / 4u)];
    const std::uint32_t da_rg = (da_right >> 8u) & 0xFFu;
    const std::uint32_t da_rb = (da_right >> 16u) & 0xFFu;
    require((da_left & 0xFFu) <= 5u && ((da_left >> 8u) & 0xFFu) <= 5u && ((da_left >> 16u) & 0xFFu) >= 250u,
            "D3D11 2*SRC_ALPHA with alpha=0x80 did not reach 100% opacity");
    require((da_right & 0xFFu) <= 5u && da_rg >= 85u && da_rg <= 105u && da_rb >= 115u && da_rb <= 140u,
            "D3D11 2*SRC_ALPHA with alpha=0x40 did not produce ~50/50 blend");

    // Test 3: Distinct FIXA=0x808080 + FIXB=0x404040
    write_words(mem, kList3, {
        ge_cmd(0x21u, 0u), ge_cmd(0x24u, 0u),
        ge_cmd(0x01u, (kVerts + 0u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x21u, 1u), ge_cmd(0xDFu, 0x00AAu), // ADD(FIXA, FIXB)
        ge_cmd(0xE0u, 0x808080u), ge_cmd(0xE1u, 0x404040u),
        ge_cmd(0x01u, (kVerts + 6u * 24u) & 0x00FFFFFFu), ge_cmd(0x04u, (6u << 16u) | 2u),
        ge_cmd(0x0Fu, 0u), ge_cmd(0x0Cu, 0u),
    });
    ff4_runner::gpu::GeListExecution exec4{};
    exec4.next_pc = kList3;
    require(ff4_runner::gpu::execute_ge_list(mem, ge, exec4, 0u), "D3D11 FIXA/FIXB list failed");
    require(backend.readback_framebuffer_rgba(mem, kFb, 512u, 3u, 480u, 272u, rgba, w, h),
            "D3D11 FIXA/FIXB readback failed");
    const std::uint32_t fix_px = rgba[(h / 2u) * w + (w / 2u)];
    const std::uint32_t fx_r = fix_px & 0xFFu;
    const std::uint32_t fx_g = (fix_px >> 8u) & 0xFFu;
    const std::uint32_t fx_b = (fix_px >> 16u) & 0xFFu;
    require(fx_r >= 124u && fx_r <= 132u && fx_g >= 44u && fx_g <= 52u && fx_b <= 4u,
            "D3D11 distinct FIXA+FIXB blend mismatch");

    ge.hw_backend = nullptr;
    backend.shutdown();
}

} // namespace

int main() {
    try {
        test_clearmode_and_scissor();
        test_mirrored_clut8_sprite();
        test_3d_transformed_triangle();
        test_call_ret_origin_and_stall();
        test_trxkick_and_png_capture();
        test_texture_cache_coherency();
        test_bezier_patch();
        test_through_mode_ignores_cull_and_crack_free_diagonal();
        test_stencil_masking_and_ops();
        test_linear_vram_rtt_color_double_bilinear_and_dither();
        test_through_exact_sprite_uv_boundaries();
        test_rgb5650_feedback_rtt_downsample_roundtrip();
        test_stencil_always_replace_zero_keep_fast_path();
        test_antialias_line_fb_texture_no_zbuf_bleed();
        test_hardware_lighting_diffuse_specular_and_unlit_2d();
        test_multi_flush_vram_texture_coherency();
        test_d3d11_hires_nearest_zero_bleed_rtt_and_cpu_fallback();
        test_d3d11_blend_with_stencil_replace_and_double_alpha();
        std::cout << "All GPU unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "GPU test failed: " << ex.what() << "\n";
        return 1;
    }
}
