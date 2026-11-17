#pragma once
#include "controller-samples.hpp"
#include <functional>
namespace ff4 {
// Available-buffer path only. Empty reads stop until real controller wait/wake
// integration exists. No seed, sample production or host device is supplied.
struct ControllerReadServices {
    struct State {
        std::shared_ptr<ControllerSamples> samples;
        std::function<bool()> can_read;
        unsigned reads=0,peeks=0,refused=0;
    };
    std::shared_ptr<State> state;
    ControllerReadServices(std::shared_ptr<ControllerSamples> samples,std::function<bool()> can_read)
        :state(std::make_shared<State>(State{std::move(samples),std::move(can_read)})){
        if(!state->samples || !state->can_read)throw std::invalid_argument("Controller read backend requires buffer and context guard");
    }
    void bind(psprecomp::Runtime &rt){
        for(const auto [nid,peek]:{std::pair{0x1f803938u,false},std::pair{0x3a622550u,true}}){
            rt.register_hle("sceCtrl",nid,[s=state,peek](auto &runtime,auto &cpu){
                auto refuse=[&](const char *why){++s->refused;runtime.stop(why);};
                const auto pointer=cpu.gpr[4],count=cpu.gpr[5];auto &memory=runtime.memory();
                const auto physical=psprecomp::GuestMemory::canonical(pointer);
                if(!count || count>64 || (pointer&3) || physical<psprecomp::GuestMemory::kPhysicalBase ||
                   !memory.contains(pointer,std::size_t(count)*16)){
                    refuse("Controller sample destination/count unsupported");return;
                }
                if(!peek && !s->can_read()){refuse("Controller read context unsupported");return;}
                const auto transfer=s->samples->prepare(count,peek);
                if(!transfer || transfer->needs_wait()){refuse("Controller read wait backend unavailable");return;}
                std::vector<std::uint8_t> output;output.reserve(transfer->samples().size()*16);
                for(auto record:transfer->samples()){
                    // Pinned reference user mask: system disc/media/remote
                    // transport bits above bit23 are not exposed by this API.
                    record.buttons&=0x00ffffffu;const auto bytes=record.bytes();
                    output.insert(output.end(),bytes.begin(),bytes.end());
                }
                if(!s->samples->commit(*transfer)){refuse("Controller sample transfer became stale");return;}
                memory.copy_in(pointer,output);cpu.set_gpr(2,static_cast<std::uint32_t>(transfer->samples().size()));
                if(peek)++s->peeks;else ++s->reads;
            });
        }
    }
};
}
