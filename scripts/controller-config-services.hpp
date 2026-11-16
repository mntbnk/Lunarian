#pragma once
#include "psprecomp/runtime.hpp"
#include <bit>
#include <memory>
namespace ff4 {
// Configuration only. No controller samples, polling, idle events or periodic
// sampler are manufactured by these handlers.
struct ControllerConfigServices {
    static constexpr std::uint32_t invalid_mode=0x80000107,invalid_value=0x800001fe;
    struct State {
        std::uint32_t mode=0,cycle=0;
        std::int32_t idle_reset=-1,idle_back=-1;
        unsigned modes=0,cycles=0,thresholds=0,invalid=0,unavailable=0;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    void bind(psprecomp::Runtime &rt){
        rt.register_hle("sceCtrl",0x1f4011e6,[s=state](auto &,auto &cpu){
            const auto value=cpu.gpr[4];
            if(value>1){++s->invalid;cpu.set_gpr(2,invalid_mode);return;}
            const auto previous=s->mode;s->mode=value;++s->modes;cpu.set_gpr(2,previous);
        });
        rt.register_hle("sceCtrl",0x6a2774f3,[s=state](auto &runtime,auto &cpu){
            const auto value=cpu.gpr[4];
            if((value && value<5555) || value>20000){++s->invalid;cpu.set_gpr(2,invalid_value);return;}
            if(value){++s->unavailable;runtime.stop("Controller periodic sampling backend unavailable");return;}
            const auto previous=s->cycle;s->cycle=value;++s->cycles;cpu.set_gpr(2,previous);
        });
        rt.register_hle("sceCtrl",0xa7144800,[s=state](auto &,auto &cpu){
            const auto reset=std::bit_cast<std::int32_t>(cpu.gpr[4]),back=std::bit_cast<std::int32_t>(cpu.gpr[5]);
            if(reset < -1 || reset>128 || back < -1 || back>128){++s->invalid;cpu.set_gpr(2,invalid_value);return;}
            s->idle_reset=reset;s->idle_back=back;++s->thresholds;cpu.set_gpr(2,0);
        });
    }
};
}
