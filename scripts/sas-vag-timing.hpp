#pragma once
#include "sas-core-services.hpp"

namespace ff4 {
// Reference-derived estimate, not local PSP measurements. Explicit opt-in only.
// Numerical evidence and pinned reference versions: docs/sas-vag-timing-review.md.
struct SasUnityVagTiming {
    struct Clock {
        std::uint32_t pll,cpu,bus;
        bool operator==(const Clock &)const=default;
    };
    static std::optional<std::uint64_t> profile_token(std::optional<Clock> clock){
        if(!clock || *clock!=Clock{222,222,111})return {};
        return (std::uint64_t(clock->pll)<<32)|(std::uint64_t(clock->cpu)<<16)|clock->bus;
    }
    static std::optional<std::uint64_t> estimate(const SasCoreServices::Core &core,std::optional<Clock> clock={}){
        if(!profile_token(clock) || core.settings.grain<64 || core.settings.grain>2048 || (core.settings.grain&63) ||
           !core.settings.requested_voices || core.settings.requested_voices>32 || core.settings.output_mode>1 ||
           core.settings.sample_rate!=44100 || core.effects!=SasCoreServices::Effects{})return {};
        unsigned active=0;
        for(unsigned voice=0;voice<32;++voice){
            const auto status=core.mixer.status(voice);if(!status.playing)continue;
            if(!status.configured || !core.vag_sources[voice] || core.controls[voice].pitch!=0x1000)return {};
            if(!status.paused)++active;
        }
        // At unity VAG pitch: 110 + grain*(0.49 + 0.5125*active) us.
        // Exact integer rational arithmetic; truncate once to whole microseconds.
        return (44000+std::uint64_t(core.settings.grain)*(196+205*active))/400;
    }
};
}
