#pragma once
#include "psprecomp/runtime.hpp"
#include <map>

namespace ff4 {
struct DormantThread {
    std::string name;
    std::uint32_t entry, priority, attributes, gp, stack_base, stack_size;
};
// Diagnostic reservation only, disjoint from the loaded ELF and root stack.
// No start/schedule/delete handler is installed until those semantics exist.
struct ThreadServices {
    std::map<std::uint32_t,DormantThread> threads;
    std::uint32_t next_id=0x100, stack_top=0x09f00000;
    static constexpr std::uint32_t stack_floor=0x09e00000;
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0x446d8de6,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                const auto name=ctx.gpr[4], entry=ctx.gpr[5], priority=ctx.gpr[6];
                const auto size=ctx.gpr[7], attributes=ctx.gpr[8], options=ctx.gpr[9];
                // Restrict the modeled contract explicitly instead of pretending
                // to implement options, kernel threads or alternate stack modes.
                if (attributes!=0x80000000 || options!=0) {
                    rt.stop("Unsupported thread creation attributes/options"); return;
                }
                if (size<0x200) { ctx.set_gpr(2,0x80020194); return; }
                if (priority<8 || priority>0x77) { ctx.set_gpr(2,0x80020193); return; }
                if (entry && !rt.memory().contains(entry,4)) { ctx.set_gpr(2,0x800200d3); return; }
                if (!name || !rt.memory().contains(name,1)) {
                    rt.stop("Unsupported invalid thread name pointer"); return;
                }
                const auto thread_name=rt.memory().read_c_string(name,32);
                const std::uint64_t aligned=(static_cast<std::uint64_t>(size)+0xff)&~0xffull;
                if (aligned>stack_top-stack_floor) { ctx.set_gpr(2,0x80020190); return; }
                const auto base=stack_top-static_cast<std::uint32_t>(aligned);
                if (!rt.memory().contains(base,static_cast<std::size_t>(aligned))) {
                    rt.stop("Thread stack reservation outside modeled RAM"); return;
                }
                const auto id=next_id;
                threads.emplace(id,DormantThread{thread_name,entry,priority,attributes,
                    ctx.gpr[28],base,static_cast<std::uint32_t>(aligned)});
                ++next_id; stack_top=base;
                ctx.set_gpr(2,id);
            });
    }
};
}
