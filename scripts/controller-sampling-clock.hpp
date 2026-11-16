#pragma once
#include "controller-samples.hpp"
#include "thread-services.hpp"
namespace ff4 {
// Cycle-zero scheduling only. Uses the existing diagnostic vblank phase;
// neither advances ThreadServices time nor polls a device or wakes a thread.
class ControllerSamplingClock {
public:
    ControllerSamplingClock(ControllerSamples &samples,std::uint64_t start)
        :samples_(samples),next_(ThreadServices::next_vblank_deadline(start)){}
    std::optional<std::uint64_t> next_deadline() const {return next_;}
    // The event owner must supply input observed at this exact virtual deadline.
    // A late call is refused, rather than inventing historical samples.
    bool sample_at(std::uint64_t at,ControllerSamples::Input input){
        if(!next_ || at!=*next_ || !samples_.append(input,at))return false;
        next_=ThreadServices::next_vblank_deadline(at);return true;
    }
private:
    ControllerSamples &samples_;
    std::optional<std::uint64_t> next_;
};
}
