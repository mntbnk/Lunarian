#pragma once
#include "atrac-decode-job.hpp"
namespace ff4 {
// Exclusive diagnostic SetData staging, not a bound PSP service. Runtime must
// outlive the job. The caller supplies policy/deadline; no hardware time assumed.
class AtracSetDataJob {
public:
    using Caller=AtracDecodeJob::Caller;
    AtracSetDataJob()=default;
    AtracSetDataJob(const AtracSetDataJob &)=delete;
    AtracSetDataJob &operator=(const AtracSetDataJob &)=delete;
    ~AtracSetDataJob(){cancel();}
    bool pending()const{return bool(job_);}
    std::uint64_t serial()const{return job_?job_->serial:0;}
    void prepare(psprecomp::Runtime &rt,AtracBufferInterface &adapter,std::uint32_t id,
                 std::uint32_t source,std::uint32_t length,Caller caller,
                 std::uint64_t now,std::uint64_t deadline){
        const auto shared=adapter.state_;
        if(job_||shared->pending||shared->memory!=&rt.memory()||shared->serial==std::numeric_limits<std::uint64_t>::max()||
           !caller.thread||caller.thread>0x7fffffff||!caller.generation||!caller.dispatch_enabled||caller.in_interrupt||deadline<=now)
            throw std::runtime_error("ATRAC SetData diagnostic context unavailable");
        if(!adapter.find(id))throw std::runtime_error("ATRAC SetData diagnostic ID unavailable");
        auto next=std::make_unique<Job>();next->runtime=&rt;next->state=shared;next->id=id;next->caller=caller;
        next->source=source;next->length=length;next->deadline=deadline;next->serial=shared->serial+1;
        next->cpu=rt.cpu();next->ram=rt.memory().bytes();
        // Use the existing bounded real loader on private RAM, without altering
        // the visible registry, its old playback cursor or any guest bytes.
        psprecomp::GuestMemory scratch(rt.memory().size());scratch.copy_in(psprecomp::GuestMemory::kPhysicalBase,next->ram);
        AtracBufferInterface staged(scratch);staged.state_->slots[id].emplace();
        if(staged.load_complete(scratch,id,source,length)!=0)throw std::runtime_error("ATRAC SetData staging failed");
        next->after=std::move(staged.state_->slots[id]->track);
        // All potentially throwing preparation precedes publication of lease.
        shared->serial=next->serial;shared->pending=true;job_=std::move(next);
    }
    void complete(Caller caller,std::uint64_t now){
        if(!job_)throw std::runtime_error("ATRAC SetData diagnostic job absent");
        auto &j=*job_;auto &rt=*j.runtime;
        if(caller!=j.caller||now<j.deadline||!j.state->pending||j.state->serial!=j.serial||
           j.state->memory!=&rt.memory()||!AtracDecodeJob::same_cpu(rt.cpu(),j.cpu)||rt.memory().bytes()!=j.ram)
            throw std::runtime_error("ATRAC SetData diagnostic completion unavailable");
        auto &slot=*j.state->slots[j.id];slot.track=std::move(j.after);slot.source=j.source;slot.length=j.length;
        rt.cpu().set_gpr(2,0);j.state->pending=false;job_.reset();
    }
    void cancel()noexcept{
        if(job_&&job_->state->serial==job_->serial)job_->state->pending=false;
        job_.reset();
    }
private:
    struct Job {
        psprecomp::Runtime *runtime=nullptr;std::shared_ptr<AtracBufferInterface::State> state;
        Caller caller{};std::uint32_t id=0,source=0,length=0;std::uint64_t deadline=0,serial=0;
        psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;
        std::unique_ptr<BufferedAtracTrack> after;
    };
    std::unique_ptr<Job> job_;
};
}
