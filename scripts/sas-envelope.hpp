#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace ff4 {
// Explicitly configured envelope backend. No PSP ABI, defaults or source timing.
class SasEnvelope {
public:
    static constexpr std::uint32_t maximum=0x40000000;
    enum class Curve { increase=0,decrease=1,bent=2,exponential_decrease=3,exponential_increase=4,direct=5 };
    enum class Phase { off,key_on,attack,decay,sustain,release };
    struct Segment { Curve curve;std::uint32_t rate;bool operator==(const Segment &)const=default; };
    struct Parameters {
        Segment attack,decay,sustain,release;
        std::uint32_t sustain_level;
        bool operator==(const Parameters &)const=default;
    };
    struct Status {
        Phase phase=Phase::off;std::int64_t raw_height=0;std::uint32_t delay=0;
        bool configured=false;
        bool operator==(const Status &)const=default;
    };
    void configure(Parameters value) {
        const Segment segments[]{value.attack,value.decay,value.sustain,value.release};
        for(unsigned i=0;i<4;++i) {
            const auto mode=static_cast<unsigned>(segments[i].curve);
            if(mode>5 || segments[i].rate>0x7fffffff ||
               (i==0 && (mode&1)) || ((i==1 || i==3) && !(mode&1)))
                throw std::runtime_error("SAS envelope curve/rate unsupported");
        }
        if(value.sustain_level>maximum)throw std::runtime_error("SAS sustain level unsupported");
        parameters_=value;state_.configured=true;
    }
    void key_on() {
        if(!state_.configured || state_.phase!=Phase::off)throw std::runtime_error("SAS envelope key-on state unsupported");
        state_.phase=Phase::key_on;state_.raw_height=0;state_.delay=32;
    }
    void key_off() {
        if(!state_.configured || state_.phase==Phase::off)throw std::runtime_error("SAS envelope key-off state unsupported");
        state_.phase=Phase::release;state_.delay=0;
    }
    void end(){state_.phase=Phase::off;state_.raw_height=0;state_.delay=0;}
    Status status()const{return state_;}
    std::uint32_t height()const{return static_cast<std::uint32_t>(std::clamp<std::int64_t>(state_.raw_height,0,maximum));}
    bool operator==(const SasEnvelope &)const=default;
    void advance() {
        if(!state_.configured)throw std::runtime_error("SAS envelope unconfigured");
        auto next=state_;
        switch(next.phase) {
        case Phase::off:break;
        case Phase::key_on:
            if(--next.delay==0)next.phase=Phase::attack;
            break;
        case Phase::attack:
            next.raw_height=walk(next.raw_height,parameters_.attack);
            if(next.raw_height>=maximum){next.raw_height=maximum;next.phase=Phase::decay;}
            break;
        case Phase::decay:
            next.raw_height=walk(next.raw_height,parameters_.decay);
            // Crossing the level changes phase without inventing a clamp to it.
            if(next.raw_height<parameters_.sustain_level)next.phase=Phase::sustain;
            break;
        case Phase::sustain:
            next.raw_height=walk(next.raw_height,parameters_.sustain);
            if(next.raw_height<=0){next.raw_height=0;next.phase=Phase::release;}
            break;
        case Phase::release:
            next.raw_height=walk(next.raw_height,parameters_.release);
            if(next.raw_height<=0){next.raw_height=0;next.phase=Phase::off;}
            break;
        }
        // Explicit backend work/domain bound, not a PSP error code or wrap rule.
        constexpr std::int64_t bound=std::int64_t{1}<<48;
        if(next.raw_height < -bound || next.raw_height > bound)
            throw std::runtime_error("SAS envelope internal domain unsupported");
        state_=next;
    }
    // Emit the current clipped height, then advance once per output frame.
    // A batch stages all state so bad frame counts/work bounds cannot half-advance.
    std::vector<std::uint32_t> heights(std::uint32_t frames) {
        if(!frames || frames>2048)throw std::runtime_error("SAS envelope frame count unsupported");
        auto next=*this;std::vector<std::uint32_t> result;result.reserve(frames);
        for(std::uint32_t i=0;i<frames;++i){result.push_back(next.height());next.advance();}
        *this=next;return result;
    }
private:
    Parameters parameters_{};Status state_;
    // floor(delta * rate / 2^32), decomposed to avoid overflowing signed
    // multiplication even when an increasing sustain exceeds audible maximum.
    static std::int64_t scaled_delta(std::int64_t delta,std::uint32_t rate) {
        constexpr std::int64_t unit=std::int64_t{1}<<32;
        const auto whole=delta>>32;
        const auto remainder=static_cast<std::uint64_t>(delta-whole*unit);
        return whole*rate+static_cast<std::int64_t>((remainder*rate)>>32);
    }
    static std::int64_t walk(std::int64_t height,Segment segment) {
        const auto rate=std::int64_t(segment.rate);
        switch(segment.curve) {
        case Curve::increase:return height+rate;
        case Curve::decrease:return height-rate;
        case Curve::bent:return height+(height<=std::int64_t(maximum)*3/4?rate:rate/4);
        case Curve::exponential_decrease:
            return height+scaled_delta(std::int64_t(maximum)-height,segment.rate)-(rate+3)/4;
        case Curve::exponential_increase:
            return height+scaled_delta(std::int64_t(maximum)-height,segment.rate)+0x4000;
        case Curve::direct:return rate;
        }
        throw std::runtime_error("SAS envelope curve unavailable");
    }
};
}
