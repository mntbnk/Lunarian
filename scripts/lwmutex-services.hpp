#pragma once
#include "psprecomp/runtime.hpp"
#include <functional>
#include <map>

namespace ff4 {
// Narrow synchronous PSP service model. Counts/ownership live in guest RAM so
// recompiled userspace lock fast paths can observe and update the same state.
// No waiter queue, timing, callbacks, deletion or scheduler is implemented.
struct LwMutexServices {
    struct Object { std::uint32_t address,attributes; std::string name; };
    std::map<std::uint32_t,Object> objects;
    std::function<std::uint32_t()> current_thread;
    std::uint32_t next_id=0x2000;
    unsigned creates=0,locks=0,unlocks=0;
    static constexpr std::uint32_t illegal_count=0x800201bd,not_found=0x800201ca;
    static constexpr std::uint32_t not_locked=0x800201cc,overflow=0x800201cd;
    static constexpr std::uint32_t underflow=0x800201ce,already_locked=0x800201cf;

    bool workarea(psprecomp::Runtime &rt,std::uint32_t address) const {
        if ((address&3) || !rt.memory().contains(address,32)) {
            rt.stop("Unsupported lightweight mutex workarea address"); return false;
        }
        return true;
    }
    std::uint32_t thread(psprecomp::Runtime &rt) const {
        const auto id=current_thread?current_thread():0;
        if (!id || id>0x7fffffff) rt.stop("Lightweight mutex requires a current PSP thread");
        return id;
    }
    bool existing(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx,std::uint32_t address) const {
        if (!workarea(rt,address)) return false;
        auto &mem=rt.memory();
        const auto found=objects.find(mem.load32(address+16));
        if (found==objects.end()) { ctx.set_gpr(2,not_found); return false; }
        if (found->second.address!=psprecomp::GuestMemory::canonical(address) ||
            found->second.attributes!=mem.load32(address+8) || mem.load32(address+12)!=0 ||
            mem.load32(address)>0x7fffffff ||
            (mem.load32(address)==0)!=(mem.load32(address+4)==0)) {
            rt.stop("Unsupported lightweight mutex modified workarea/waiters"); return false;
        }
        return true;
    }
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("ThreadManForUser",0x19cff145,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto address=ctx.gpr[4],name=ctx.gpr[5],attr=ctx.gpr[6],count=ctx.gpr[7];
                if (attr>=0x400) { ctx.set_gpr(2,0x80020191); return; }
                if (count>0x7fffffff || (!(attr&0x200) && count>1)) {
                    ctx.set_gpr(2,illegal_count); return;
                }
                if ((attr&~0x300u) || ctx.gpr[8]) {
                    rt.stop("Unsupported lightweight mutex attributes/options"); return;
                }
                if (!workarea(rt,address)) return;
                const auto base=psprecomp::GuestMemory::canonical(address);
                for (const auto &[id,obj]:objects) {
                    if (static_cast<std::uint64_t>(base)<static_cast<std::uint64_t>(obj.address)+32 &&
                        static_cast<std::uint64_t>(obj.address)<static_cast<std::uint64_t>(base)+32) {
                        rt.stop("Unsupported lightweight mutex workarea reuse/overlap"); return;
                    }
                }
                // PSP object names retain at most 31 bytes. Validate each read,
                // including names immediately before the end of mapped memory.
                std::string text;
                if (!name) { rt.stop("Unsupported lightweight mutex name address"); return; }
                for (unsigned i=0;i<31;++i) {
                    const auto p=static_cast<std::uint64_t>(name)+i;
                    if (p>0xffffffff || !rt.memory().contains(static_cast<std::uint32_t>(p))) {
                        rt.stop("Unsupported lightweight mutex name address"); return;
                    }
                    const auto c=rt.memory().load8(static_cast<std::uint32_t>(p));
                    if (!c) break;
                    text.push_back(static_cast<char>(c));
                }
                const auto owner=thread(rt);
                if (rt.stopped()) return;
                if (next_id>=0x3000) { rt.stop("Diagnostic lightweight mutex ID capacity exhausted"); return; }
                const auto id=next_id++;
                objects.emplace(id,Object{base,attr,text});
                auto &mem=rt.memory(); mem.zero(address,32);
                mem.store32(address,count); mem.store32(address+4,count?owner:0);
                mem.store32(address+8,attr); mem.store32(address+16,id);
                ++creates; ctx.set_gpr(2,0);
            });
        // Both lock entry points share the uncontended path. Callback delivery
        // and contended/timed waits remain unsupported.
        for(const auto nid:{0x1fc64e09u,0xbea46419u})rt.register_hle("Kernel_Library",nid,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto address=ctx.gpr[4],count=ctx.gpr[5];
                if (!existing(rt,ctx,address)) return;
                if (ctx.gpr[6]) { rt.stop("Unsupported lightweight mutex timeout"); return; }
                const auto owner=thread(rt); if (rt.stopped()) return;
                auto &mem=rt.memory(); const auto level=mem.load32(address);
                const bool recursive=(mem.load32(address+8)&0x200)!=0;
                if (!count || count>0x7fffffff || (!recursive && count>1)) {
                    ctx.set_gpr(2,illegal_count); return;
                }
                if (static_cast<std::uint64_t>(count)+level>0x7fffffff) {
                    ctx.set_gpr(2,overflow); return;
                }
                if (level && mem.load32(address+4)!=owner) {
                    rt.stop("Lightweight mutex contention requires scheduler"); return;
                }
                if (level && !recursive) { ctx.set_gpr(2,already_locked); return; }
                mem.store32(address,level+count); mem.store32(address+4,owner);
                ++locks; ctx.set_gpr(2,0);
            });
        rt.register_hle("Kernel_Library",0x15b6446b,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto address=ctx.gpr[4],count=ctx.gpr[5];
                if (!existing(rt,ctx,address)) return;
                const auto owner=thread(rt); if (rt.stopped()) return;
                auto &mem=rt.memory(); const auto level=mem.load32(address);
                if (!count || count>0x7fffffff || (!(mem.load32(address+8)&0x200) && count>1)) {
                    ctx.set_gpr(2,illegal_count); return;
                }
                if (!level || mem.load32(address+4)!=owner) { ctx.set_gpr(2,not_locked); return; }
                if (count>level) { ctx.set_gpr(2,underflow); return; }
                mem.store32(address,level-count);
                if (level==count) mem.store32(address+4,0);
                ++unlocks; ctx.set_gpr(2,0);
            });
    }
};
}
