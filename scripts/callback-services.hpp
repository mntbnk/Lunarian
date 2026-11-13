#pragma once
#include "psprecomp/runtime.hpp"
#include <functional>
#include <map>

namespace ff4 {
// Creation/ownership plus internal pending notifications. Guest notification,
// dispatch, cancellation, deletion and callback-enabled waits remain unbound.
struct CallbackServices {
    struct Callback {
        std::string name;
        std::uint32_t entry,owner,common_argument;
        std::uint32_t notify_count=0,notify_argument=0;
    };
    std::map<std::uint32_t,Callback> objects;
    std::map<std::uint32_t,std::vector<std::uint32_t>> owned;
    std::function<std::uint32_t()> current_thread;
    std::uint32_t next_id=0x3000;
    bool pending_for(std::uint32_t owner) const {
        for (const auto &[id,cb]:objects) if (cb.owner==owner && cb.notify_count) return true;
        return false;
    }
    bool queue_notification(psprecomp::Runtime &rt,std::uint32_t id,std::uint32_t argument) {
        auto found=objects.find(id);
        if (found==objects.end()) { rt.stop("Cannot notify unknown callback"); return false; }
        auto &cb=found->second;
        if (cb.notify_count>=0x7fffffff) {
            rt.stop("Diagnostic callback notification count limit"); return false;
        }
        ++cb.notify_count;
        cb.notify_argument=argument; // repeated notifications retain the latest argument
        return true; // queued, never interpreted as delivered
    }
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("ThreadManForUser",0xe81caf8f,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto name=ctx.gpr[4],entry=ctx.gpr[5],common=ctx.gpr[6];
                if (!name) { ctx.set_gpr(2,0x80020001); return; }
                if (entry&0xf0000000) { ctx.set_gpr(2,0x800200d3); return; }
                // Creation does not run the callback or demand a translated
                // function. These extra pointer checks are diagnostic limits.
                if (!entry || (entry&3) || !rt.memory().contains(entry,4)) {
                    rt.stop("Unsupported callback entry address"); return;
                }
                std::string text;
                for (unsigned i=0;i<31;++i) {
                    const auto address=static_cast<std::uint64_t>(name)+i;
                    if (address>0xffffffff || !rt.memory().contains(static_cast<std::uint32_t>(address))) {
                        rt.stop("Unsupported callback name address"); return;
                    }
                    const auto c=rt.memory().load8(static_cast<std::uint32_t>(address));
                    if (!c) break;
                    text.push_back(static_cast<char>(c));
                }
                const auto owner=current_thread?current_thread():0;
                if (!owner || owner>0x7fffffff) {
                    rt.stop("Callback creation requires a current PSP thread"); return;
                }
                if (next_id>=0x4000) { rt.stop("Diagnostic callback ID capacity exhausted"); return; }
                const auto id=next_id++;
                objects.emplace(id,Callback{text,entry,owner,common});
                owned[owner].push_back(id);
                ctx.set_gpr(2,id);
            });
    }
};
}
