#pragma once
#include "psprecomp/runtime.hpp"
#include <array>
#include <memory>
#include <optional>
namespace ff4 {
// Idle registration only. No list execution, interrupts or callback delivery.
struct GeCallbackServices {
    struct Descriptor {
        std::uint32_t signal=0,signal_argument=0,finish=0,finish_argument=0,gp=0;
        bool operator==(const Descriptor &)const=default;
    };
    struct State {
        std::array<std::optional<Descriptor>,16> slots{};
        unsigned registrations=0,refused=0;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    void bind(psprecomp::Runtime &rt){
        rt.register_hle("sceGe_user",0xa4fc06a4,[owned=state](auto &runtime,auto &cpu){
            auto refuse=[&](const char *why){++owned->refused;runtime.stop(why);};
            const auto address=cpu.gpr[4];
            if(!address || (address&3) || !runtime.memory().contains(address,16)){
                refuse("Unsupported GE callback descriptor range/alignment");return;
            }
            const Descriptor descriptor{runtime.memory().load32(address),runtime.memory().load32(address+4),
                runtime.memory().load32(address+8),runtime.memory().load32(address+12),cpu.gpr[28]};
            for(const auto function:{descriptor.signal,descriptor.finish}){
                if(function && ((function&3) || !runtime.memory().contains(function,4))){
                    refuse("Unsupported GE callback entry address");return;
                }
            }
            unsigned slot=0;while(slot<owned->slots.size() && owned->slots[slot])++slot;
            if(slot==owned->slots.size()){refuse("Diagnostic GE callback capacity exhausted");return;}
            owned->slots[slot]=descriptor;++owned->registrations;cpu.set_gpr(2,slot);
        });
    }
};
}
