#pragma once
#include "sas-render-job.hpp"
#include "thread-services.hpp"

namespace ff4 {
// Exclusive single-thread integration only. No other thread/event may run
// while the RAM-snapshot job is pending. Latency policy is mandatory; none is
// installed by default and a caller must not confuse test latency with PSP time.
class SasIdleRender {
public:
    explicit SasIdleRender(ThreadServices &threads):threads_(threads){}
    ~SasIdleRender(){if(wait_&&!cancel())wait_->runtime->stop("SAS idle destroyed with unresolved wait metadata");}
    std::function<std::optional<std::uint64_t>(const SasCoreServices::Core &)> latency;
    std::function<std::optional<std::uint64_t>()> latency_identity;
    bool pending()const{return wait_.has_value();}
    unsigned requests=0,completions=0,cancellations=0;
    bool request(psprecomp::Runtime &rt,SasCoreServices &services,std::uint32_t core,SasPcmMixer::Output output){
        if(wait_){
            // A host duplicate while already stopped must not destroy the
            // original pending stop reason. Executing a reentrant import is
            // outside the exclusive corridor and must stop explicitly.
            if(&rt!=wait_->runtime||!rt.stopped())rt.stop("SAS idle reentry unsupported");
            return false;
        }
        try{
            if(!latency){rt.stop("SAS idle latency policy unavailable");return false;}
            const auto id=threads_.current_id();const auto generation=psprecomp::runtime_thread_switch_generation();
            const auto found=services.state->cores.find(psprecomp::GuestMemory::canonical(core));
            if(wait_ || !id || found==services.state->cores.end() || !quiet() || !threads_.allow_wait_switches ||
               !threads_.threads.at(*id).started || threads_.threads.at(*id).vblank_wait ||
               psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*id) || !generation ||
               !threads_.valid_switch_call(rt,rt.cpu()) || callbacks(*id) || threads_.timer_serial==UINT64_MAX){
                rt.stop("SAS exclusive idle context unavailable");return false;
            }
            const auto delay=latency(found->second);
            const auto identity=latency_identity?latency_identity():std::optional<std::uint64_t>{};
            if(!delay || !*delay || *delay>UINT64_MAX-threads_.virtual_us || (latency_identity && !identity)){
                rt.stop("SAS idle latency policy unavailable");return false;
            }
            const auto &thread=threads_.threads.at(*id);const auto sp=rt.cpu().gpr[29];
            if(sp<thread.stack_base || std::uint64_t(sp)+16>std::uint64_t(thread.stack_base)+thread.stack_size){
                rt.stop("SAS idle caller stack unavailable");return false;
            }
            const auto deadline=threads_.virtual_us+*delay;
            // Allocate all saved metadata before acquiring the job lease.
            Wait next{&rt,*id,generation,threads_.virtual_us,deadline,threads_.timer_serial+1,thread.timer_order,thread,services.state,0,bool(latency_identity),identity};
            next.saved.context=rt.cpu();next.saved.running=false;next.saved.delay_until=deadline;next.saved.timer_order=next.order;
            job_.prepare(rt,services,core,{*id,generation},output,threads_.virtual_us,deadline);
            next.lease=services.state->render_serial;
            // Only fixed-size metadata changes after preparation; saved strings
            // were copied before taking the lease, and moving Wait cannot throw.
            static_assert(std::is_nothrow_move_constructible_v<Wait>);
            auto &waiting=threads_.threads.at(*id);
            waiting.context=rt.cpu();waiting.running=false;waiting.delay_until=deadline;waiting.timer_order=next.order;
            threads_.timer_serial=next.order;wait_.emplace(std::move(next));++requests;
            rt.stop("SAS exclusive idle render pending");return true;
        }catch(const std::exception &e){rt.stop(std::string("SAS idle preparation refused: ")+e.what());return false;}
        catch(...){rt.stop("SAS idle preparation refused: unknown policy exception");return false;}
    }
    bool resume(){
        if(!valid_wait())return false;
        auto &w=*wait_;auto &rt=*w.runtime;
        try{job_.complete({w.id,w.generation},w.deadline);}catch(const std::runtime_error &){return false;}
        rt.cpu().pc=rt.cpu().gpr[31];auto &thread=threads_.threads.at(w.id);
        thread.context=rt.cpu();thread.running=true;thread.delay_until.reset();thread.timer_order=w.old_order;
        threads_.virtual_us=w.deadline;++threads_.idle_resumes;++completions;wait_.reset();return true;
    }
    bool cancel(){
        if(!valid_wait())return false;
        auto &w=*wait_;auto &thread=threads_.threads.at(w.id);
        job_.cancel();thread.running=true;thread.delay_until.reset();thread.timer_order=w.old_order;
        thread.context=w.runtime->cpu();w.runtime->stop("SAS exclusive idle render canceled");
        ++cancellations;wait_.reset();return true;
    }
private:
    struct Wait {
        psprecomp::Runtime *runtime;std::uint32_t id;std::uint64_t generation,start,deadline,order,old_order;DormantThread saved;
        std::shared_ptr<SasCoreServices::State> sound;std::uint64_t lease;
        bool has_identity;std::optional<std::uint64_t> identity;
    };
    ThreadServices &threads_;SasRenderJob job_;std::optional<Wait> wait_;
    bool quiet()const{return threads_.threads.size()==1 && threads_.ready_queue.empty() && !threads_.ready_id &&
        !threads_.has_pending_transition();}
    bool callbacks(unsigned id)const{return !threads_.has_pending_callbacks || threads_.has_pending_callbacks(id);}
    static bool same_thread(const DormantThread &a,const DormantThread &b){return ThreadServices::same_thread(a,b);}
    bool valid_wait()const{
        try{
            if(!wait_ || !quiet() || !latency)return false;
            const auto &w=*wait_;const auto found=threads_.threads.find(w.id);
            return found!=threads_.threads.end() && job_.pending() && w.sound->render_pending && w.sound->render_serial==w.lease && threads_.allow_wait_switches && threads_.can_handoff &&
                bool(latency_identity)==w.has_identity && (!w.has_identity || latency_identity()==w.identity) &&
                threads_.can_handoff() && !callbacks(w.id) && threads_.virtual_us==w.start && threads_.timer_serial==w.order &&
                psprecomp::runtime_thread_uid()==static_cast<std::int32_t>(w.id) && psprecomp::runtime_thread_switch_generation()==w.generation &&
                w.runtime->stopped() && w.runtime->stop_reason()=="SAS exclusive idle render pending" &&
                same_thread(found->second,w.saved) && ThreadServices::same_context(w.runtime->cpu(),w.saved.context);
        }catch(...){return false;}
    }
};
}
