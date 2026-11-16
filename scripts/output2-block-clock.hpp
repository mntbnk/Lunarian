#pragma once
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
namespace ff4 {
// Explicit ideal-sample diagnostic profile, NOT CPU-cycle-rounded PSP timing.
// Rational 64 frames / 44100 Hz = 640000/441 microseconds per block.
class Output2BlockClock {
public:
    struct Event {std::uint64_t epoch,index,deadline;unsigned frames=64;bool operator==(const Event &)const=default;};
    std::optional<Event> next()const{return event_;}
    void arm(std::uint64_t now){
        if(event_||epoch_==UINT64_MAX)throw std::runtime_error("Output2 clock arm unavailable");
        const auto deadline=at(now,1);anchor_=now;++epoch_;event_=Event{epoch_,1,deadline};
    }
    void advance(Event event){
        if(!event_||event!=*event_||event.index==UINT64_MAX)throw std::runtime_error("Output2 clock event stale");
        const auto deadline=at(anchor_,event.index+1);event_=Event{epoch_,event.index+1,deadline};
    }
    void disarm(){event_.reset();}
private:
    std::uint64_t anchor_=0,epoch_=0;std::optional<Event> event_;
    static std::uint64_t at(std::uint64_t anchor,std::uint64_t index){
        const auto whole=index/441,remainder=index%441;
        if(whole>UINT64_MAX/640000)throw std::runtime_error("Output2 clock horizon overflow");
        const auto integral=whole*640000,fraction=(remainder*640000+440)/441;
        if(fraction>UINT64_MAX-integral||integral+fraction>UINT64_MAX-anchor)throw std::runtime_error("Output2 clock horizon overflow");
        return anchor+integral+fraction;
    }
};
}
