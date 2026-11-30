#include "gu-context-setup-model.hpp"
#include <iostream>

static void check(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

int main() {
    try {
        using Model = ff4::GuContextSetupModel;
        for (unsigned slot : {0u, 4u}) {
            psprecomp::GuestMemory memory;
            auto bytes = memory.bytes();
            std::vector<std::uint8_t> ram(bytes.begin(), bytes.end());
            constexpr std::uint32_t global = Model::kDefaultGlobal;
            const std::uint32_t ctx = global + 0x4c + slot * Model::kContextStride;
            const std::uint32_t other = global + 0x4c + (slot == 0 ? 4u : 0u) * Model::kContextStride;
            const std::uint32_t buf = (slot == 0 ? 0x48afe37cu : 0x48c01018u);
            const std::uint32_t other_buf = 0x48afe400u;

            Model::store32(ram, global + 0x48, ctx);
            Model::store32(ram, global + 0x44, 0x00000050u);
            Model::store32(ram, ctx + 8, buf);
            Model::store32(ram, ctx + 0xac, 10u);
            Model::store32(ram, ctx + 0xb0, 20u);
            Model::store32(ram, ctx + 0xb4, 300u);
            Model::store32(ram, ctx + 0xb8, 200u);
            Model::store32(ram, ctx + 0xe0, slot == 0 ? 0u : 128u);
            Model::store32(ram, other + 8, other_buf);

            const auto pred = Model::predict_and_apply(ram, global);
            check(pred.context_address == ctx, "predicts active context slot without context0 assumption");
            check(pred.cursor_before == buf && pred.cursor_after == buf + 34u * 4u, "advances active cursor by 34 words");
            check(Model::load32(ram, ctx + 8) == pred.cursor_after, "stores updated active cursor");
            check(Model::load32(ram, other + 8) == other_buf, "preserves inactive context cursor");
            check(pred.flags_after == 0x126u && Model::load32(ram, global + 0x44) == 0x126u, "updates global GU enable flags");
            check(Model::load32(ram, global + 0x34) == 0x110000u && Model::load32(ram, global + 0x38) == 512u, "updates depth base and stride");
            check(Model::load32(ram, ctx + 0xa8) == 1u && Model::load32(ram, ctx + 0xb4) == 479u && Model::load32(ram, ctx + 0xb8) == 271u, "updates active context scissor");
            check(Model::load32(ram, ctx + 0xd8) == 65535u && Model::load32(ram, ctx + 0xdc) == 0u, "updates active context depth bounds");
            check(Model::load32(ram, buf) == 0x9f000200u && Model::load32(ram, buf + 33u * 4u) == 0x1d000001u, "writes first and last GU commands at active cursor");
            check(pred.commands[5] == (0xd4000000u | (20u << 10) | 10u), "encodes prior context scissor start");
            if (slot == 4) {
                const float expected_center = 65535.0f * 0.5f + 128.0f;
                const auto expected_cmd = 0x47000000u | (std::bit_cast<std::uint32_t>(expected_center) >> 8);
                check(pred.commands[14] == expected_cmd, "incorporates active context depth offset");
            }
        }
        std::cout << "Context-agnostic GU defaults model: context0/context4 slots, 34 command words, cursor advance, scissor/depth offset and inactive-context isolation passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
