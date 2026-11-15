#pragma once
#include "atrac-buffer-interface.hpp"
namespace ff4 {
// Exclusive diagnostic completion boundary. Runtime must outlive the job.
// Explicit deadlines are caller policy, not a PSP latency/ME scheduler model.
class AtracDecodeJob {
public:
    struct Caller {
        std::uint32_t thread;std::uint64_t generation;
        bool dispatch_enabled=true,in_interrupt=false;
        bool operator==(const Caller &)const=default;
    };
    AtracDecodeJob()=default;
    AtracDecodeJob(const AtracDecodeJob &)=delete;
    AtracDecodeJob &operator=(const AtracDecodeJob &)=delete;
    ~AtracDecodeJob(){cancel();}
    bool pending()const{return bool(job_);}
    std::uint64_t serial()const{return job_?job_->serial:0;}
    void prepare(psprecomp::Runtime &rt,AtracBufferInterface &adapter,std::uint32_t id,
                 AtracBufferInterface::Outputs output,Caller caller,std::uint64_t now,std::uint64_t deadline){
        auto shared=adapter.state_;
        if(job_||shared->pending||shared->memory!=&rt.memory()||shared->serial==std::numeric_limits<std::uint64_t>::max()||
           !caller.thread||caller.thread>0x7fffffff||!caller.generation||!caller.dispatch_enabled||caller.in_interrupt||deadline<=now)
            throw std::runtime_error("ATRAC diagnostic job context unavailable");
        (void)adapter.ready(id);
        auto next=std::make_unique<Job>();next->runtime=&rt;next->state=shared;next->id=id;next->caller=caller;
        next->deadline=deadline;next->serial=shared->serial+1;next->cpu=rt.cpu();next->ram=rt.memory().bytes();next->outputs=output;
        // Run the already checked real transfer on private RAM and forked
        // cursors. Immutable PCM caches are shared, never re-decoded here.
        psprecomp::GuestMemory scratch(rt.memory().size());scratch.copy_in(psprecomp::GuestMemory::kPhysicalBase,next->ram);
        AtracBufferInterface staged(scratch);
        for(unsigned i=0;i<shared->slots.size();++i)if(shared->slots[i]){
            auto &slot=staged.state_->slots[i].emplace();const auto &before=*shared->slots[i];slot.source=before.source;slot.length=before.length;
            if(before.track)slot.track=std::make_unique<BufferedAtracTrack>(before.track->fork());
        }
        next->result=staged.decode_checked(scratch,id,output);
        if(next->result!=0&&next->result!=AtracBufferInterface::all_decoded)throw std::runtime_error("ATRAC diagnostic staged result unavailable");
        next->samples=scratch.load32(output.samples);next->finished=scratch.load32(output.finished);
        if(next->samples>2048||next->finished>1)throw std::runtime_error("ATRAC diagnostic staged output unavailable");
        if(next->result==0){
            next->remaining=scratch.load32(output.remaining);next->pcm.resize(next->samples*4);scratch.copy_out(output.pcm,next->pcm);
        }
        next->after=std::move(staged.state_->slots[id]->track);
        // No further throwing work before exclusive lease publication.
        shared->serial=next->serial;shared->pending=true;job_=std::move(next);
    }
    void complete(Caller caller,std::uint64_t now){
        if(!job_)throw std::runtime_error("ATRAC diagnostic job absent");
        auto &j=*job_;auto &rt=*j.runtime;
        if(caller!=j.caller||now<j.deadline||!j.state->pending||j.state->serial!=j.serial||
           j.state->memory!=&rt.memory()||!same_cpu(rt.cpu(),j.cpu)||rt.memory().bytes()!=j.ram)
            throw std::runtime_error("ATRAC diagnostic completion unavailable");
        if(j.result==0)rt.memory().copy_in(j.outputs.pcm,j.pcm);
        rt.memory().store32(j.outputs.samples,j.samples);rt.memory().store32(j.outputs.finished,j.finished);
        if(j.result==0)rt.memory().store32(j.outputs.remaining,j.remaining);
        j.state->slots[j.id]->track=std::move(j.after);rt.cpu().set_gpr(2,j.result);
        j.state->pending=false;job_.reset();
    }
    void cancel()noexcept{
        if(job_&&job_->state->serial==job_->serial)job_->state->pending=false;
        job_.reset();
    }
private:
    friend class AtracSetDataJob;
    struct Job {
        psprecomp::Runtime *runtime=nullptr;std::shared_ptr<AtracBufferInterface::State> state;
        Caller caller{};std::uint32_t id=0;std::uint64_t deadline=0,serial=0;
        psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram,pcm;
        AtracBufferInterface::Outputs outputs{};std::uint32_t result=0,samples=0,finished=0,remaining=0;
        std::unique_ptr<BufferedAtracTrack> after;
    };
    std::unique_ptr<Job> job_;
    static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
        return a.gpr==b.gpr&&a.pc==b.pc&&a.hi==b.hi&&a.lo==b.lo&&a.fcr31==b.fcr31&&a.vfpu_ctrl==b.vfpu_ctrl&&
            std::bit_cast<std::array<std::uint32_t,32>>(a.fpr)==std::bit_cast<std::array<std::uint32_t,32>>(b.fpr)&&
            std::bit_cast<std::array<std::uint32_t,128>>(a.vfpu)==std::bit_cast<std::array<std::uint32_t,128>>(b.vfpu);
    }
};
}
