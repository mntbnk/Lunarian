#pragma once
#include "output2-block-clock.hpp"
#include "output2-channel.hpp"
namespace ff4 {
// Owns its queue so external descriptor mutations cannot desynchronize phase.
// Single-host-thread sample-clock model: no Runtime, kernel scheduler or sink.
class Output2Timeline {
public:
    using Event=Output2BlockClock::Event;
    struct Block {Event event;std::vector<std::int32_t> samples;};
    explicit Output2Timeline(psprecomp::GuestMemory &memory):memory_(memory),channel_(memory){}
    auto view()const{return channel_.view();}
    auto next()const{return clock_.next();}
    std::uint32_t reserve(unsigned frames){require_idle();return channel_.reserve(frames);}
    std::uint32_t release_idle(){
        require_idle();
        const auto result=channel_.release_idle();if(result==0)clock_.disarm();return result;
    }
    Output2Channel::Reply submit(unsigned volume,unsigned address,Output2Channel::Caller caller,std::uint64_t now){
        require_idle();
        if(now<observed_||(clock_.next()&&clock_.next()->deadline<=now))throw std::runtime_error("Output2 due events must precede submission");
        Output2Channel candidate(memory_);candidate.state_=channel_.state_;auto phase=clock_;
        const auto reply=candidate.submit(volume,address,caller);
        if(candidate.state_.count&&!channel_.state_.count)phase.arm(now);
        channel_.state_=candidate.state_;clock_=phase;observed_=now;return reply;
    }
    Block tick(Event event,std::uint64_t now){
        require_idle();
        if(now<observed_||!clock_.next()||event!=*clock_.next()||now<event.deadline)throw std::runtime_error("Output2 event not due or stale");
        Output2Channel candidate(memory_);candidate.state_=channel_.state_;auto phase=clock_;
        auto samples=candidate.consume(64);
        if(candidate.state_.count)phase.advance(event);else phase.disarm();
        channel_.state_=candidate.state_;clock_=phase;observed_=now;return {event,std::move(samples)};
    }
    std::uint32_t take_completion(Output2Channel::Caller caller,std::uint64_t ticket){require_idle();return channel_.take_completion(caller,ticket);}
private:
    friend class Output2TimedIdle;
    psprecomp::GuestMemory &memory_;Output2Channel channel_;Output2BlockClock clock_;std::uint64_t observed_=0;
    bool leased_=false;
    void require_idle()const{if(leased_)throw std::runtime_error("Output2 timed wait pending");}
};
}
