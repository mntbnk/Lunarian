#pragma once
#include "psprecomp/runtime.hpp"
#include <functional>
#include <map>

namespace ff4 {
// Uncontended regular PSP mutexes only. Contention, timeout pointers, callback
// locks, deletion, cancellation, status queries and thread-exit cleanup stop.
// The priority attribute is retained; no waiter ordering is claimed.
struct KernelMutexServices {
    struct Object {
        std::string name;
        std::uint32_t attributes,initial,count,owner;
    };
    std::map<std::uint32_t,Object> objects;
    std::function<std::uint32_t()> current_thread;
    std::uint32_t next_id=0x5000;
    unsigned creates=0,locks=0,unlocks=0;
    static constexpr std::uint32_t illegal_count=0x800201bd,not_found=0x800201c3,
        not_locked=0x800201c5,overflow=0x800201c6,underflow=0x800201c7,already_locked=0x800201c8;
    std::uint32_t thread(psprecomp::Runtime &rt) const {
        const auto id=current_thread?current_thread():0;
        if (!id || id>0x7fffffff) rt.stop("Kernel mutex requires one running thread");
        return id;
    }
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("ThreadManForUser",0xb7d098c6,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto name=ctx.gpr[4],attr=ctx.gpr[5],count=ctx.gpr[6];
                if (!name) { ctx.set_gpr(2,0x80020001); return; }
                if (attr&~0xbffu) { ctx.set_gpr(2,0x80020191); return; }
                if (count>0x7fffffff || (!(attr&0x200) && count>1)) {
                    ctx.set_gpr(2,illegal_count); return;
                }
                if ((attr&~0x300u) || ctx.gpr[7]) {
                    rt.stop("Unsupported kernel mutex attributes/options"); return;
                }
                std::string text;
                for (unsigned i=0;i<31;++i) {
                    const auto address=static_cast<std::uint64_t>(name)+i;
                    if (address>0xffffffff || !rt.memory().contains(static_cast<std::uint32_t>(address))) {
                        rt.stop("Unsupported kernel mutex name address"); return;
                    }
                    const auto c=rt.memory().load8(static_cast<std::uint32_t>(address));
                    if (!c) break;
                    text.push_back(static_cast<char>(c));
                }
                const auto owner=thread(rt); if (rt.stopped()) return;
                if (next_id>=0x6000) { rt.stop("Diagnostic kernel mutex ID capacity exhausted"); return; }
                const auto id=next_id++;
                objects.emplace(id,Object{text,attr,count,count,count?owner:0xffffffffu});
                ++creates; ctx.set_gpr(2,id);
            });
        rt.register_hle("ThreadManForUser",0x5bf4dd27,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto found=objects.find(ctx.gpr[4]);
                if (found==objects.end()) { ctx.set_gpr(2,not_found); return; }
                auto &obj=found->second; const auto count=ctx.gpr[5];
                if (!count || count>0x7fffffff || (!(obj.attributes&0x200) && count>1)) {
                    ctx.set_gpr(2,illegal_count); return;
                }
                if (count>0x7fffffffu-obj.count) { ctx.set_gpr(2,overflow); return; }
                const auto owner=thread(rt); if (rt.stopped()) return;
                if (obj.owner==owner && !(obj.attributes&0x200)) { ctx.set_gpr(2,already_locked); return; }
                if (ctx.gpr[6]) { rt.stop("Kernel mutex timeouts unimplemented"); return; }
                if (obj.count && obj.owner!=owner) { rt.stop("Kernel mutex contention requires wait/wakeup support"); return; }
                obj.count+=count; obj.owner=owner; ++locks; ctx.set_gpr(2,0);
            });
        rt.register_hle("ThreadManForUser",0x6b30100f,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto found=objects.find(ctx.gpr[4]);
                if (found==objects.end()) { ctx.set_gpr(2,not_found); return; }
                auto &obj=found->second; const auto count=ctx.gpr[5];
                if (!count || count>0x7fffffff || (!(obj.attributes&0x200) && count>1)) {
                    ctx.set_gpr(2,illegal_count); return;
                }
                const auto owner=thread(rt); if (rt.stopped()) return;
                if (!obj.count || obj.owner!=owner) { ctx.set_gpr(2,not_locked); return; }
                if (count>obj.count) { ctx.set_gpr(2,underflow); return; }
                obj.count-=count; if (!obj.count) obj.owner=0xffffffff;
                ++unlocks; ctx.set_gpr(2,0);
            });
    }
};
}
