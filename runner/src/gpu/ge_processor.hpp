// PSP GE display-list processor for FF4-Recomp Phase B.
// Supports JUMP/BJUMP/CALL/RET (saving return PC + OFFSETADDR), ORIGIN,
// BASE/OFFSETADDR, stall resumption, CLOAD, TRXKICK, PRIM, SIGNAL, FINISH, END.
// Remains fail-closed on unsupported commands (e.g., BEZIER/SPLINE/unknown).
#pragma once

#include "software_rasterizer.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ff4_runner::gpu {

struct CallFrame {
    std::uint32_t return_pc{};
    std::uint32_t saved_offset{};
};

struct GeListExecution {
    std::uint32_t next_pc{};
    std::vector<CallFrame> call_stack;
    bool finished{false};
    bool saw_finish{false};
    std::uint32_t finish_token{};
    std::string error;
};

using GeCallbackSink = std::function<void(bool is_finish, std::uint32_t token)>;

// Executes commands in `ge` from `state.next_pc` until hitting `stall` (if non-zero),
// `END` (0x0C), or an unsupported command (returns false with `state.error` set).
bool execute_ge_list(psprecomp::GuestMemory &memory, GeContext &ge, GeListExecution &state,
                     std::uint32_t stall, const GeCallbackSink &on_callback = {});

} // namespace ff4_runner::gpu
