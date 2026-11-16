#pragma once
#include "psprecomp/runtime.hpp"
#include <memory>
#include <stdexcept>
namespace ff4 {
// Explicit virtual-console policy, independent of Windows locale. No overlays,
// controller samples, firmware configuration reads or host settings changes.
struct SystemPreferencesServices {
    struct State {std::uint32_t language,button;unsigned gets=0,sets=0,refused=0;};
    std::shared_ptr<State> state;
    explicit SystemPreferencesServices(std::uint32_t language=1,std::uint32_t button=1)
        :state(std::make_shared<State>(State{language,button})){
        if(language>11 || button>1)throw std::invalid_argument("Unsupported virtual PSP preferences");
    }
    void bind(psprecomp::Runtime &rt){
        rt.register_hle("sceImpose",0x24fd7bcf,[s=state](auto &runtime,auto &cpu){
            auto &mem=runtime.memory();const auto a=cpu.gpr[4],b=cpu.gpr[5];
            const auto pa=psprecomp::GuestMemory::canonical(a),pb=psprecomp::GuestMemory::canonical(b);
            const auto ram_word=[&](std::uint32_t p){return p>=psprecomp::GuestMemory::kPhysicalBase && mem.contains(p,4) && !(p&3);};
            // Unverified invalid/overlapping-output behavior stops before either
            // write; no invented PSP error code or partial success.
            if(!ram_word(pa) || !ram_word(pb) || pa==pb){
                ++s->refused;runtime.stop("PSP preference output buffers unsupported");return;
            }
            mem.store32(a,s->language);mem.store32(b,s->button);++s->gets;cpu.set_gpr(2,0);
        });
        rt.register_hle("sceImpose",0x36aa6e91,[s=state](auto &runtime,auto &cpu){
            const auto language=cpu.gpr[4],button=cpu.gpr[5];
            if(language>11 || button>1){++s->refused;runtime.stop("PSP preference values unsupported");return;}
            s->language=language;s->button=button;++s->sets;cpu.set_gpr(2,0);
        });
    }
};
}
