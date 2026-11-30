#pragma once
#include "controller-samples.hpp"
#include "thread-services.hpp"
namespace ff4 {
// Cycle-zero sampling occurs at vblank end, after the existing diagnostic
// display-start phase. The pinned reference models an 818us blank interval.
// Low-level sample_at never advances time. The bounded idle-event operation
// advances only validated idle time, preserving the pending wait. No reader
// wakeups or host device polling are implemented here.
class ControllerSamplingClock {
public:
    ControllerSamplingClock(ControllerSamples &samples,std::uint64_t start)
        :samples_(samples),next_(next_sample_deadline(start)){}
    static std::optional<std::uint64_t> next_sample_deadline(std::uint64_t now){
        constexpr std::uint64_t blank_us=818;
        const auto begin=ThreadServices::next_vblank_deadline(now>=blank_us?now-blank_us:0);
        if(!begin || *begin>UINT64_MAX-blank_us)return {};
        return *begin+blank_us;
    }
    std::optional<std::uint64_t> next_deadline() const {return next_;}
    bool uses_samples(const ControllerSamples &samples) const {return &samples_==&samples;}
    std::optional<ControllerSamples::Sample> sample_for_waiter(std::uint64_t at,ControllerSamples::Input input){
        if(!next_ || at!=*next_)return {};
        auto record=samples_.append_for_waiter(input,at);
        if(record)next_=next_sample_deadline(at);
        return record;
    }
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
        next_=next_sample_deadline(at);return true;
    }
    // Sample is committed before due timers are released, with no guest code
    // running between them. Existing timer FIFO/priority selection is retained.
    // Controller waiters need joint ready-queue arbitration and remain refused.
    std::optional<ThreadServices::Handoff> sample_idle_with_timers(psprecomp::Runtime &rt,ThreadServices &threads,
        ControllerSamples::Input input,std::optional<std::uint64_t> other_event={}){
        if(!next_ || threads.pending_idle_controller || *next_<=threads.virtual_us || (other_event && *other_event<=*next_))return {};
        for(const auto &[id,t]:threads.threads)if(t.waiting_controller || ((t.running || t.delay_until) && !t.started))return {};
        const auto at=*next_;
        return threads.resume_idle_at_next_timer(rt,other_event,[&](std::uint64_t timer){
            return timer==at && sample_at(at,input);
        });
    }
    // Call after Runtime::run unwinds. Bounded last-thread delay/vblank/semaphore path:
    // preserve its staged wait and stop while delivering an earlier event.
    // Equal-time timers and other external events are deliberately unresolved.
    bool sample_idle_at_boundary(psprecomp::Runtime &rt,ThreadServices &threads,ControllerSamples::Input input,
                                 std::optional<std::uint64_t> other_event={}){
        const auto owner=threads.current_id();
        const bool delay=threads.pending_idle_delay.has_value(),semaphore=threads.pending_idle_semaphore.has_value();
        const bool vblank=delay && threads.pending_idle_delay->vblank;
        if(!next_ || !owner || !rt.stopped() || unsigned(delay)+unsigned(semaphore)!=1 ||
           rt.stop_reason()!=(semaphore?"Idle semaphore wait pending":(vblank?"Idle vblank wait pending":"Idle delay pending")) ||
           (semaphore?!threads.allow_idle_semaphore:!threads.allow_idle_delay) || !threads.allow_wait_switches ||
           (vblank && (!threads.allow_idle_vblank || ThreadServices::next_vblank_deadline(threads.virtual_us)!=threads.pending_idle_delay->deadline)) ||
           threads.pending_idle_sleep || threads.pending_idle_controller || threads.pending_handoff || !threads.ready_queue.empty() || threads.ready_id ||
           !threads.can_handoff || !threads.can_handoff() || !threads.has_pending_callbacks ||
           (semaphore?(threads.pending_idle_semaphore->from!=*owner || !threads.pending_idle_semaphore->resource):threads.pending_idle_delay->from!=*owner) || !threads.threads.at(*owner).started ||
           !ThreadServices::same_context(rt.cpu(),threads.threads.at(*owner).context) ||
           *next_<=threads.virtual_us || (other_event && *other_event<=*next_) ||
           (delay && (threads.pending_idle_delay->deadline<=*next_ || threads.timer_serial==UINT64_MAX ||
           threads.pending_idle_delay->order!=threads.timer_serial+1)))return false;
        unsigned timers=unsigned(delay);std::set<std::uint64_t> orders;
        if(delay)orders.insert(threads.pending_idle_delay->order);
        for(const auto &[id,t]:threads.threads){
            const auto active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.waiting_controller)+unsigned(t.delay_until.has_value());
            if(active>1 || (active && !t.started) || t.ready || (t.running && id!=*owner) || ((semaphore || vblank) && t.waiting_controller) ||
               (t.vblank_wait && !t.delay_until) || threads.has_pending_callbacks(id))return false;
            if(t.delay_until && ((*t.delay_until<=*next_) || !t.timer_order || t.timer_order>threads.timer_serial ||
               !orders.insert(t.timer_order).second || (++timers>1 && !threads.allow_multiple_timers)))return false;
        }
        const auto at=*next_;
        if(!sample_at(at,input))return false;
        threads.virtual_us=at;return true;
    }
private:
    ControllerSamples &samples_;
    std::optional<std::uint64_t> next_;
};
}
