#pragma once
#include "thread-services.hpp"
#include "umd-callback-services.hpp"
#include "version-services.hpp"
namespace ff4 {
// Verified-image mode-1 request and bounded completion of its non-CB readable wait.
struct UmdActivationServices {
    ThreadServices &threads;
    CallbackServices &callbacks;
    const UmdCallbackServices &registry;
    const VersionServices &versions;
    std::function<bool()> media_present;
    std::function<bool()> readable_backend;
    struct Request { std::uint32_t owner,mode,name,callback,notification; std::uint64_t at,deadline; };
    std::vector<Request> requests;
    std::optional<std::uint64_t> activation_deadline;
    bool activated=false;
    unsigned completions=0;
    std::optional<ThreadServices::Handoff> complete_idle_event(psprecomp::Runtime &rt) {
        if (activated || !activation_deadline || requests.empty() || completions ||
            requests.back().mode!=1 || requests.back().deadline!=*activation_deadline ||
            !media_present || !readable_backend) return {};
        const auto owner=threads.threads.find(requests.back().owner);
        if (owner==threads.threads.end() || !owner->second.started || owner->second.waiting_umd!=0x20 ||
            requests.back().at>threads.virtual_us || requests.back().at>UINT64_MAX-4000 ||
            requests.back().deadline!=requests.back().at+4000) return {};
        try {
            if (!media_present() || !readable_backend()) return {};
        } catch (const std::exception &error) { rt.stop(error.what()); return {}; }
        const auto event=threads.resume_idle_at_umd_event(rt,*activation_deadline);
        if (!event) return {};
        activated=true; activation_deadline.reset(); ++completions;
        // The request queued its notification. Completion wakes the non-CB wait
        // without delivering or manufacturing another callback notification.
        return event;
    }
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("sceUmdUser",0xc6183d47,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu) {
                const auto mode=cpu.gpr[4],name=cpu.gpr[5];
                if (mode<1 || mode>2 || !name || (name&0x80000000)) { cpu.set_gpr(2,0x80010016); return; }
                if (!rt.memory().contains(name,7)) { rt.stop("Unsupported UMD activation name pointer"); return; }
                constexpr char expected[]="disc0:";
                for (unsigned i=0;i<7;++i) if (rt.memory().load8(name+i)!=static_cast<unsigned char>(expected[i])) {
                    cpu.set_gpr(2,0x80010016); return;
                }
                if (mode!=1) { rt.stop("UMD activation mode 2 unimplemented"); return; }
                const auto owner=threads.current_id();
                if (!owner || !threads.threads.at(*owner).started || threads.pending_handoff ||
                    psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*owner) || !versions.sdk ||
                    threads.virtual_us>UINT64_MAX-4000 || requests.size()>=64) {
                    rt.stop("Unsupported UMD activation owner/SDK/deadline/capacity"); return;
                }
                try {
                    if (!media_present || !media_present()) { rt.stop("UMD activation requires a verified backing image"); return; }
                } catch (const std::exception &error) { rt.stop(error.what()); return; }
                const auto id=registry.drive_callback.value_or(0);
                if (id) {
                    const auto found=callbacks.objects.find(id);
                    if (found==callbacks.objects.end() || found->second.notify_count>=0x7fffffff) {
                        rt.stop("Unsupported UMD activation callback state/capacity"); return;
                    }
                }
                const auto notification=*versions.sdk?0x32u:0x22u;
                if (id && !callbacks.queue_notification(rt,id,notification)) return;
                const auto deadline=threads.virtual_us+4000;
                requests.push_back(Request{*owner,mode,name,id,notification,threads.virtual_us,deadline});
                activation_deadline=deadline; cpu.set_gpr(2,0);
            });
    }
};
}
