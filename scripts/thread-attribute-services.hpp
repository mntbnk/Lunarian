#pragma once
#include "thread-services.hpp"
namespace ff4 {
struct ThreadAttributeServices {
    ThreadServices &threads;
    struct Request { std::uint32_t owner,clear,set,before,after; };
    std::vector<Request> requests;
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0xea748e31,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
                const auto clear=cpu.gpr[4],set=cpu.gpr[5];
                if ((clear|set)&~0x4000u) { cpu.set_gpr(2,0x80020191); return; }
                const auto owner=threads.current_id();
                if (!owner || threads.pending_handoff || !threads.threads.at(*owner).started ||
                    psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner)) {
                    rt.stop("Thread attribute change requires a consistent running owner"); return;
                }
                auto &t=threads.threads.at(*owner);
                const auto updated=(t.attributes&~clear)|set;
                // The observed request keeps an already initialized VFPU flag.
                // Permission traps/lazy ownership for actual toggles are absent.
                if (updated!=t.attributes) {
                    rt.stop("Thread VFPU permission transition unimplemented"); return;
                }
                if (requests.size()>=64) { rt.stop("Diagnostic thread attribute request capacity exhausted"); return; }
                requests.push_back(Request{*owner,clear,set,t.attributes,updated});
                t.attributes=updated; cpu.set_gpr(2,0);
            });
    }
};
}
