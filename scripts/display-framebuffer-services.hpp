#pragma once
#include "display-mode-services.hpp"
namespace ff4 {
// Deferred, stateful first framebuffer path. No host window, rendering or
// automatic clock advancement. Immediate/off/other pixel formats are refused.
struct DisplayFramebufferServices {
    struct Buffer {unsigned address,stride,format;bool operator==(const Buffer &)const=default;};
    struct Pending {Buffer buffer;DisplayModeServices::Mode mode;std::uint64_t deadline;bool operator==(const Pending &)const=default;};
    struct State {std::optional<Buffer> current;std::optional<Pending> pending;unsigned requests=0,latches=0,refused=0;};
    std::shared_ptr<State> state=std::make_shared<State>();
    std::shared_ptr<DisplayModeServices::State> mode;
    explicit DisplayFramebufferServices(std::shared_ptr<DisplayModeServices::State> lcd):mode(std::move(lcd)){}
    void bind(psprecomp::Runtime &rt,ThreadServices &threads){
        rt.register_hle("sceDisplay",0x289d82fe,[owned=state,lcd=mode,scheduler=&threads](auto &runtime,auto &cpu){
            auto refuse=[&](const char *why){++owned->refused;runtime.stop(why);};
            const auto owner=scheduler->current_id();
            if(!owner || !scheduler->threads.at(*owner).started || scheduler->has_pending_transition() ||
                !cpu.gpr[31] || (cpu.gpr[31]&3) || !runtime.memory().contains(cpu.gpr[31],4) ||
                !lcd || !lcd->mode || lcd->pending || *lcd->mode!=DisplayModeServices::Mode{0,480,272}){
                refuse("Framebuffer mode/caller unavailable");return;
            }
            const auto address=cpu.gpr[4],stride=cpu.gpr[5],format=cpu.gpr[6],sync=cpu.gpr[7];
            const auto physical=psprecomp::GuestMemory::canonical(address);
            const auto bytes=std::uint64_t(stride)*lcd->mode->height*4;
            if(!address || (address&15) || stride<lcd->mode->width || (stride&63) || format!=3 || sync!=1 ||
                physical<psprecomp::GuestMemory::kVramPhysicalBase || std::uint64_t(physical)+bytes>
                    std::uint64_t(psprecomp::GuestMemory::kVramPhysicalBase)+psprecomp::GuestMemory::kVramSize ||
                !runtime.memory().contains(address,static_cast<std::size_t>(bytes))){refuse("Framebuffer deferred VRAM/format/stride path unsupported");return;}
            const auto deadline=ThreadServices::next_vblank_deadline(scheduler->virtual_us);
            if(!deadline){
                refuse("Framebuffer pending latch/deadline unsupported");return;
            }
            if(owned->pending && owned->pending->deadline<=scheduler->virtual_us){
                if(owned->pending->mode!=*lcd->mode){refuse("Framebuffer pending latch/deadline unsupported");return;}
                owned->current=owned->pending->buffer;owned->pending.reset();++owned->latches;
            }else if(owned->pending && owned->pending->deadline!=*deadline){
                refuse("Framebuffer pending latch/deadline unsupported");return;
            }
            // Repeated requests before the same vblank replace the pending
            // buffer; the visible buffer changes only at the latch boundary.
            owned->pending=Pending{Buffer{address,stride,format},*lcd->mode,*deadline};++owned->requests;cpu.set_gpr(2,0);
        });
    }
    bool latch_at_boundary(psprecomp::Runtime &rt,const ThreadServices &threads){
        if(!rt.stopped() || !state->pending || !mode || !mode->mode || mode->pending || *mode->mode!=state->pending->mode ||
            threads.virtual_us!=state->pending->deadline)return false;
        state->current=state->pending->buffer;state->pending.reset();++state->latches;return true;
    }
    // Joint stopped-boundary commit: scheduler preflights the complete idle
    // park/timer selection first, then publishes the buffer at vblank entry
    // before releasing its waiters. No guest code runs between these steps.
    // Earlier timers or coincident external events must be handled separately.
    std::optional<ThreadServices::Handoff> resume_idle_at_latch(psprecomp::Runtime &rt,ThreadServices &threads,
        std::optional<std::uint64_t> other_event={}){
        if(!state->pending || !mode || !mode->mode || mode->pending || *mode->mode!=state->pending->mode ||
            state->pending->deadline<=threads.virtual_us ||
            ThreadServices::next_vblank_deadline(threads.virtual_us)!=state->pending->deadline)return {};
        const auto pending=*state->pending;
        return threads.resume_idle_at_next_timer(rt,other_event,[&](std::uint64_t at){
            if(at!=pending.deadline)return false;
            state->current=pending.buffer;state->pending.reset();++state->latches;return true;
        });
    }
};
}
