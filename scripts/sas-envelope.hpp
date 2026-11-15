#pragma once
#include <algorithm>
#include <array>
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
    Parameters parameters()const {
        if(!state_.configured)throw std::runtime_error("SAS envelope parameters unconfigured");
        return parameters_;
    }
    void rates(std::uint32_t mask,std::array<std::uint32_t,4> values) {
        auto next=parameters();
        std::array<Segment *,4> segments{&next.attack,&next.decay,&next.sustain,&next.release};
        for(unsigned i=0;i<4;++i)if(mask&(1u<<i))segments[i]->rate=values[i];
        configure(next);
    }
    void modes(std::uint32_t mask,std::array<std::uint32_t,4> values) {
        auto next=parameters();
        std::array<Segment *,4> segments{&next.attack,&next.decay,&next.sustain,&next.release};
        for(unsigned i=0;i<4;++i)if(mask&(1u<<i))segments[i]->curve=static_cast<Curve>(values[i]&0x7fffffff);
        configure(next);
    }
    void sustain_level(std::uint32_t value){auto next=parameters();next.sustain_level=value;configure(next);}
    void simple(std::uint32_t first,std::uint32_t second){configure(decode_simple(first,second));}
    static Parameters decode_simple(std::uint32_t first,std::uint32_t second) {
        // Packed control words use their low 16 bits; bit 13 of the second
        // word is reserved. This is format translation, not a PSP HLE binding.
        if(second&0x2000)throw std::runtime_error("SAS packed envelope reserved bit unsupported");
        const auto decay=(first>>4)&15,release=second&31;
        const auto sustain_mode=(second>>14)&3;
        const bool exponential_release=(second&32)!=0;
        std::uint32_t release_rate=0;
        if(release!=31) {
            if(exponential_release)release_rate=release?1u<<(31-release):0x7fffffff;
            else if(release==30)release_rate=maximum;
            else release_rate=release==29?1u:1u<<(28-release);
        }
        return {{first&0x8000?Curve::bent:Curve::increase,packed_rate((first>>8)&127,26)},
            {Curve::exponential_decrease,decay?1u<<(31-decay):0x7fffffff},
            {static_cast<Curve>(sustain_mode),packed_rate((second>>6)&127,sustain_mode==3?24:26)},
            {exponential_release?Curve::exponential_decrease:Curve::decrease,release_rate},
            ((first&15)+1)*0x04000000u};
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
    static std::uint32_t packed_rate(std::uint32_t code,unsigned scale) {
        if(code==127)return 0;
        const auto numerator=std::uint64_t(7-code%4)*(std::uint64_t{1}<<scale);
        const auto value=numerator/(std::uint64_t{1}<<(code/4));
        return static_cast<std::uint32_t>(std::max<std::uint64_t>(value,1));
    }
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
