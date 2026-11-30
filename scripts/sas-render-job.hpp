#pragma once
#include "sas-core-services.hpp"
#include <limits>
#include <type_traits>

namespace ff4 {
// Exclusive diagnostic completion boundary, not a PSP scheduler/provider.
// Runtime must outlive this object. No guest execution or RAM/core mutation
// is allowed between prepare and completion; checked snapshots enforce this
// at completion (not a write-watch or protection against external ABA writes).
class SasRenderJob {
public:
    struct Caller {
        std::uint32_t thread;
        std::uint64_t generation;
        bool dispatch_enabled=true,in_interrupt=false;
        bool operator==(const Caller &)const=default;
    };
    SasRenderJob()=default;
    SasRenderJob(const SasRenderJob &)=delete;
    SasRenderJob &operator=(const SasRenderJob &)=delete;
    ~SasRenderJob(){cancel();}
    bool pending()const{return bool(job_);}
    void prepare(psprecomp::Runtime &rt,SasCoreServices &services,std::uint32_t core,Caller caller,
                 SasPcmMixer::Output output,std::uint64_t now,std::uint64_t deadline){
        auto shared=services.state;
        if(job_ || !shared->bound || shared->bound_runtime!=&rt || shared->render_pending || shared->render_serial==std::numeric_limits<std::uint64_t>::max() ||
           !caller.thread || caller.thread>0x7fffffff || !caller.generation || !caller.dispatch_enabled || caller.in_interrupt || deadline<=now)
            throw std::runtime_error("SAS diagnostic job context unavailable");
        const auto found=shared->cores.find(psprecomp::GuestMemory::canonical(core));
        if((core&63) || found==shared->cores.end())throw std::runtime_error("SAS diagnostic job core unavailable");
        const auto &before=found->second;
        for(unsigned voice=0;voice<32;++voice)if(before.mixer.status(voice).playing && !before.vag_sources[voice])
            throw std::runtime_error("SAS diagnostic job source ownership unavailable");
        const auto layout=before.settings.output_mode==0?SasPcmMixer::Layout::stereo_dry:SasPcmMixer::Layout::raw_four_planes;
        if(output.frames!=before.settings.grain || before.settings.output_mode>1 || output.layout!=layout ||
           before.effects!=SasCoreServices::Effects{})throw std::runtime_error("SAS diagnostic job output/effects unavailable");
        const auto bytes=std::uint64_t(output.frames)*(layout==SasPcmMixer::Layout::stereo_dry?4:8);
        if(bytes>16384 || (output.address&1) || !SasCoreServices::ram_range(rt.memory(),output.address,static_cast<std::uint32_t>(bytes)))
            throw std::runtime_error("SAS diagnostic job output range unavailable");
        for(const auto &[base,other]:shared->cores){
            (void)other;
            if(SasCoreServices::overlaps(base,SasGuestCoreLayout::bytes,output.address,static_cast<std::uint32_t>(bytes)))
                throw std::runtime_error("SAS diagnostic job output overlaps core");
        }
        // Real backend work runs on a private RAM snapshot. Allocation, source
        // decoding and output validation all finish before taking the lease.
        auto next=std::make_unique<Job>(Job{&rt,shared,caller,deadline,shared->render_serial+1,found->first,output.address,
            rt.cpu(),rt.memory().bytes(),shared->cores,before,{}});
        psprecomp::GuestMemory scratch(rt.memory().size());scratch.copy_in(psprecomp::GuestMemory::kPhysicalBase,next->ram);
        auto render_output=output;
        if(layout==SasPcmMixer::Layout::stereo_dry && !before.effects.wet)render_output.ignore_wet_sends=true;
        next->after.mixer.render_enveloped(scratch,render_output);
        next->output.resize(static_cast<std::size_t>(bytes));scratch.copy_out(output.address,next->output);
        shared->render_serial=next->serial;shared->render_pending=true;job_=std::move(next);
    }
    void complete(Caller caller,std::uint64_t now){
        if(!job_)throw std::runtime_error("SAS diagnostic job absent");
        const auto &j=*job_;auto &rt=*j.runtime;
        if(caller!=j.caller || now<j.deadline || !j.state->render_pending || j.state->render_serial!=j.serial ||
           !same_cpu(rt.cpu(),j.cpu) || rt.memory().bytes()!=j.ram || j.state->cores!=j.cores)
            throw std::runtime_error("SAS diagnostic job completion unavailable");
        // Existing checked RAM, fixed-size core assignment, and v0 only. The
        // outer scheduler still has to decide when/how to resume this context.
        static_assert(std::is_nothrow_copy_assignable_v<SasCoreServices::Core>);
        rt.memory().copy_in(j.address,j.output);j.state->cores.at(j.core)=j.after;rt.cpu().set_gpr(2,0);
        j.state->render_pending=false;job_.reset();
    }
    void cancel()noexcept{
        if(job_ && job_->state->render_serial==job_->serial)job_->state->render_pending=false;
        job_.reset();
    }
private:
    struct Job {
        psprecomp::Runtime *runtime;std::shared_ptr<SasCoreServices::State> state;Caller caller;
        std::uint64_t deadline,serial;std::uint32_t core,address;psprecomp::AllegrexContext cpu;
        std::vector<std::uint8_t> ram;std::map<std::uint32_t,SasCoreServices::Core> cores;
        SasCoreServices::Core after;std::vector<std::uint8_t> output;
    };
    std::unique_ptr<Job> job_;
    static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
        return a.gpr==b.gpr && a.pc==b.pc && a.hi==b.hi && a.lo==b.lo && a.fcr31==b.fcr31 && a.vfpu_ctrl==b.vfpu_ctrl &&
            std::bit_cast<std::array<std::uint32_t,32>>(a.fpr)==std::bit_cast<std::array<std::uint32_t,32>>(b.fpr) &&
            std::bit_cast<std::array<std::uint32_t,128>>(a.vfpu)==std::bit_cast<std::array<std::uint32_t,128>>(b.vfpu);
    }
};
}
