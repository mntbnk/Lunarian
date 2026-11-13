#pragma once
#include "psprecomp/runtime.hpp"
#include "user-memory.hpp"
#include <map>
#include <optional>
#include <vector>
#include <deque>

namespace ff4 {
struct DormantThread {
    std::string name;
    std::uint32_t entry, priority, attributes, gp, stack_base, stack_size;
    bool ready=false;
    bool running=false;
    psprecomp::AllegrexContext context{};
};
// Diagnostic reservation only, disjoint from the loaded ELF and root stack.
// Bootstrap activation plus optional nonpreempting worker readiness. No general
// scheduler, waits, lifecycle or delete handler is implemented.
struct ThreadServices {
    std::map<std::uint32_t,DormantThread> threads;
    std::uint32_t next_id=0x100, stack_top=0x09f00000;
    static constexpr std::uint32_t stack_floor=0x09e00000;
    UserMemory memory{stack_floor,0x09f00000};
    std::optional<std::uint32_t> ready_id;
    std::deque<std::uint32_t> ready_queue;
    bool allow_user_workers=false;
    // Call only once native frames from the bootstrap root have unwound.
    bool activate_bootstrap(std::uint32_t id) {
        const auto found=threads.find(id);
        if (found==threads.end() || !found->second.ready || found->second.running ||
            ready_queue.size()!=1 || ready_queue.front()!=id || ready_id!=id) return false;
        for (const auto &[uid,t]:threads) if (t.running) return false;
        ready_queue.pop_front(); ready_id.reset();
        found->second.ready=false; found->second.running=true;
        return true;
    }
    std::uint32_t prepare_stack(psprecomp::Runtime &rt,const DormantThread &t,std::uint32_t id) {
        std::vector<std::uint8_t> fill(t.stack_size,0xff);
        rt.memory().copy_in(t.stack_base,fill);
        const auto k0=t.stack_base+t.stack_size-0x100;
        rt.memory().zero(k0,0x100);
        rt.memory().store32(k0+0xc0,id);
        rt.memory().store32(k0+0xc8,t.stack_base);
        rt.memory().store32(k0+0xf8,0xffffffff);
        rt.memory().store32(k0+0xfc,0xffffffff);
        rt.memory().store32(t.stack_base,id);
        return k0;
    }
    void bind_start(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0xf475845d,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                const auto id=ctx.gpr[4];
                auto found=threads.find(id);
                if (found==threads.end()) { rt.stop("Unsupported start of unknown thread"); return; }
                auto &t=found->second;
                if (t.ready || t.running) { ctx.set_gpr(2,0x800201a4); return; }
                if (!allow_user_workers && (ctx.gpr[5] || ctx.gpr[6] || ready_id || t.priority<0x20)) {
                    rt.stop("Unsupported bootstrap thread start/preemption"); return;
                }
                if (allow_user_workers) {
                    if (ctx.gpr[5] || ctx.gpr[6]) { rt.stop("Unsupported worker start arguments"); return; }
                    unsigned running=0;
                    std::uint32_t priority=0x20; // explicit root bootstrap priority
                    for (const auto &[uid,other]:threads) if (other.running) { ++running; priority=other.priority; }
                    if (running>1 || (!running && !ready_queue.empty())) {
                        rt.stop("Ambiguous worker start scheduling state"); return;
                    }
                    if (t.priority<priority) {
                        rt.stop("Worker start requires priority handoff"); return;
                    }
                }
                const auto k0=prepare_stack(rt,t,id);
                auto &child=t.context;
                child={}; child.pc=t.entry;
                child.gpr[26]=k0; child.gpr[28]=t.gp;
                child.gpr[29]=k0-64; child.gpr[30]=child.gpr[29];
                child.gpr[31]=child.gpr[29]; child.fcr31=0xe00;
                // An explicit host return trampoline; not guest code or fallback.
                rt.memory().store32(child.gpr[31],0x0000000c);
                rt.register_function(child.gpr[31],
                    [](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &) {
                        runtime.stop("Thread returned: exit lifecycle unimplemented");
                    },"thread_return");
                t.ready=true; ready_queue.push_back(id); ready_id=ready_queue.front(); ctx.set_gpr(2,0);
            });
    }
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0x446d8de6,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                const auto name=ctx.gpr[4], entry=ctx.gpr[5], priority=ctx.gpr[6];
                const auto size=ctx.gpr[7], attributes=ctx.gpr[8], options=ctx.gpr[9];
                // Restrict the modeled contract explicitly instead of pretending
                // to implement options, kernel threads or alternate stack modes.
                if ((attributes!=0x80000000 && !(allow_user_workers && attributes==0)) || options!=0) {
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
                if (id>=0x1000) {
                    memory.release(base); rt.stop("Diagnostic thread ID capacity exhausted"); return;
                }
                threads.emplace(id,DormantThread{thread_name,entry,priority,attributes,
                    ctx.gpr[28],base,static_cast<std::uint32_t>(aligned)});
                if (allow_user_workers) prepare_stack(rt,threads.at(id),id);
                ++next_id; stack_top=base;
                ctx.set_gpr(2,id);
            });
    }
};
}
