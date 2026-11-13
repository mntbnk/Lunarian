#pragma once
#include "psprecomp/runtime.hpp"
#include "user-memory.hpp"
#include <map>
#include <optional>
#include <vector>

namespace ff4 {
struct DormantThread {
    std::string name;
    std::uint32_t entry, priority, attributes, gp, stack_base, stack_size;
    bool ready=false;
    bool running=false;
    psprecomp::AllegrexContext context{};
};
// Diagnostic reservation only, disjoint from the loaded ELF and root stack.
// Optional bootstrap start only; no general scheduler or delete handler.
struct ThreadServices {
    std::map<std::uint32_t,DormantThread> threads;
    std::uint32_t next_id=0x100, stack_top=0x09f00000;
    static constexpr std::uint32_t stack_floor=0x09e00000;
    UserMemory memory{stack_floor,0x09f00000};
    std::optional<std::uint32_t> ready_id;
    void bind_start(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0xf475845d,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                const auto id=ctx.gpr[4];
                auto found=threads.find(id);
                if (found==threads.end()) { rt.stop("Unsupported start of unknown thread"); return; }
                auto &t=found->second;
                if (t.ready || t.running) { ctx.set_gpr(2,0x800201a4); return; }
                // Only the observed bootstrap scheduling contract is modeled:
                // root priority 0x20, one child, no arguments, no early preemption.
                if (ctx.gpr[5] || ctx.gpr[6] || ready_id || t.priority<0x20) {
                    rt.stop("Unsupported bootstrap thread start/preemption"); return;
                }
                std::vector<std::uint8_t> fill(t.stack_size,0xff);
                rt.memory().copy_in(t.stack_base,fill);
                const auto k0=t.stack_base+t.stack_size-0x100;
                rt.memory().zero(k0,0x100);
                rt.memory().store32(k0+0xc0,id);
                rt.memory().store32(k0+0xc8,t.stack_base);
                rt.memory().store32(k0+0xf8,0xffffffff);
                rt.memory().store32(k0+0xfc,0xffffffff);
                rt.memory().store32(t.stack_base,id);
                auto &child=t.context;
                child={}; child.pc=t.entry;
                child.gpr[26]=k0; child.gpr[28]=t.gp;
                child.gpr[29]=k0-64; child.gpr[30]=child.gpr[29];
                child.gpr[31]=child.gpr[29]; child.fcr31=0xe00;
                // An explicit host return trampoline; not guest code or fallback.
                rt.memory().store32(child.gpr[31],0x0000000c);
                t.ready=true; ready_id=id; ctx.set_gpr(2,0);
            });
    }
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
                if (aligned>0xffffffff) { ctx.set_gpr(2,0x80020190); return; }
                const auto allocation=memory.allocate(size,256,true,"thread/"+thread_name);
                if (!allocation) { ctx.set_gpr(2,0x80020190); return; }
                const auto base=*allocation;
                if (!rt.memory().contains(base,static_cast<std::size_t>(aligned))) {
                    memory.release(base);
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
