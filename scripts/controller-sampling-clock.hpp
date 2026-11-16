#pragma once
#include "controller-samples.hpp"
#include "thread-services.hpp"
namespace ff4 {
// Cycle-zero scheduling only. Uses the existing diagnostic vblank phase;
// Sample delivery itself never advances time or wakes a thread. Idle scheduling
// below delegates to ThreadServices with this clock as an external deadline.
class ControllerSamplingClock {
public:
    ControllerSamplingClock(ControllerSamples &samples,std::uint64_t start)
        :samples_(samples),next_(ThreadServices::next_vblank_deadline(start)){}
    std::optional<std::uint64_t> next_deadline() const {return next_;}
    std::optional<ThreadServices::Handoff> resume_idle_before_sample(psprecomp::Runtime &rt,ThreadServices &threads,
                                                                   std::optional<std::uint64_t> other_event={}) const {
        if(!next_ || *next_<=threads.virtual_us)return {};
        const auto horizon=other_event?std::min(*next_,*other_event):*next_;
        return threads.resume_idle_at_next_timer(rt,horizon);
    }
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
