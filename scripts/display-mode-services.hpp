#pragma once
#include "thread-services.hpp"
#include <memory>
namespace ff4 {
struct DisplayModeServices {
    struct Mode {unsigned mode,width,height;bool operator==(const Mode &)const=default;};
    struct Wait {unsigned owner,resume;std::uint64_t deadline;bool operator==(const Wait &)const=default;};
    struct State {std::optional<Mode> mode,previous_mode;std::optional<Wait> pending;unsigned requests=0,completions=0,refused=0;};
    std::shared_ptr<State> state=std::make_shared<State>();
    bool allow_ready_peer=false;
    void bind(psprecomp::Runtime &rt,ThreadServices &threads){
        rt.register_hle("sceDisplay",0x0e20f177,[owned=state,scheduler=&threads,ready_peer=allow_ready_peer](auto &runtime,auto &cpu){
            auto refuse=[&](const char *why){++owned->refused;runtime.stop(why);};
            if(cpu.gpr[4]!=0 || cpu.gpr[5]!=480 || cpu.gpr[6]!=272){refuse("Display LCD mode/dimensions unsupported");return;}
            const auto deadline=ThreadServices::next_vblank_deadline(scheduler->virtual_us);
            const bool peer=scheduler->best_ready().has_value();
            if(owned->pending || !deadline || (peer?
                (!ready_peer || !scheduler->can_request_timed_result(runtime,cpu,*deadline-scheduler->virtual_us)):
                !scheduler->can_request_idle_timed_result(runtime,cpu,*deadline-scheduler->virtual_us))){
                refuse("Display mode vblank scheduling unavailable");return;
            }
            const auto owner=*scheduler->current_id(),resume=cpu.gpr[31];
            if(peer){if(!scheduler->request_timed_result(runtime,cpu,*deadline-scheduler->virtual_us,0))return;}
            else if(!scheduler->request_idle_timed_result(runtime,cpu,*deadline-scheduler->virtual_us,0))return;
            owned->previous_mode=owned->mode;owned->mode=Mode{0,480,272};owned->pending=Wait{owner,resume,*deadline};++owned->requests;
        });
    }
    bool cancel_pending(){
        if(!state->pending)return false;
        state->mode=state->previous_mode;state->previous_mode.reset();state->pending.reset();
        if(state->requests)--state->requests;
        return true;
    }
    bool complete(const ThreadServices &threads,const psprecomp::AllegrexContext &cpu){
        if(!state->pending)return false;
        const auto wait=*state->pending;
        if(threads.current_id()!=wait.owner || threads.virtual_us<wait.deadline || threads.threads.at(wait.owner).delay_until ||
           cpu.pc!=wait.resume || cpu.gpr[2]!=0 || !ThreadServices::same_context(cpu,threads.threads.at(wait.owner).context))return false;
        state->pending.reset();++state->completions;return true;
    }
};
}
