#pragma once
#include "psprecomp/allegrex_context.hpp"
namespace ff4 {
// Reference-informed diagnostic start profile. Lane poison is not a promise
// about unspecified hardware register contents. Instruction coverage is separate.
inline void initialize_vfpu_thread(psprecomp::AllegrexContext &ctx) {
    ctx.vfpu_ctrl={0xe4,0xe4,0,0x3f,0,0,0,0x7772ceab,
                   0x3f800001,0x3f800002,0x3f800004,0x3f800008,
                   0x3f800000,0x3f800000,0x3f800000,0x3f800000};
    for (auto &lane:ctx.vfpu) lane=std::bit_cast<float>(0x7f800001u);
}
}
