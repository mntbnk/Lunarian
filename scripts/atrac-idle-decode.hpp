#pragma once
#include "atrac-decode-job.hpp"
#include "thread-services.hpp"
namespace ff4 {
// Exclusive one-thread diagnostic integration. No default timing, other
// threads/events, shared ME queue or normal game binding are provided.
class AtracIdleDecode {
public:
    struct LatencyInput {std::uint32_t id,channels,block_align,next_samples;};
    explicit AtracIdleDecode(ThreadServices &threads):threads_(threads){}
    ~AtracIdleDecode(){if(wait_&&!cancel())wait_->runtime->stop("ATRAC idle destroyed with unresolved wait metadata");}
    std::function<std::optional<std::uint64_t>(LatencyInput)> latency;
    std::function<std::optional<std::uint64_t>()> latency_identity;
    bool pending()const{return wait_.has_value();}
    unsigned requests=0,completions=0,cancellations=0;
    bool request(psprecomp::Runtime &rt,AtracBufferInterface &adapter,std::uint32_t decoder,AtracBufferInterface::Outputs output){
        if(wait_){
            // A host duplicate while already stopped must not destroy the
            // original pending stop reason. Executing a reentrant import is
            // outside the exclusive corridor and must stop explicitly.
            if(&rt!=wait_->runtime||!rt.stopped())rt.stop("ATRAC idle reentry unsupported");
            return false;
        }
        try{
            if(!latency||!latency_identity){rt.stop("ATRAC idle latency policy unavailable");return false;}
            const auto id=threads_.current_id();const auto generation=psprecomp::runtime_thread_switch_generation();
            if(wait_||!id||!quiet()||!threads_.allow_wait_switches||!threads_.threads.at(*id).started||threads_.threads.at(*id).vblank_wait||
               psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*id)||!generation||!threads_.valid_switch_call(rt,rt.cpu())||callbacks(*id)||threads_.timer_serial==UINT64_MAX){
                rt.stop("ATRAC exclusive idle context unavailable");return false;
            }
            const auto &info=adapter.info(decoder);
            const auto delay=latency({decoder,info.channels,info.block_align,adapter.next_frames(decoder)}),identity=latency_identity();
            if(!delay||!*delay||*delay>UINT64_MAX-threads_.virtual_us||!identity){rt.stop("ATRAC idle latency policy unavailable");return false;}
            const auto &thread=threads_.threads.at(*id);const auto sp=rt.cpu().gpr[29];
            if(sp<thread.stack_base||std::uint64_t(sp)+16>std::uint64_t(thread.stack_base)+thread.stack_size){rt.stop("ATRAC idle caller stack unavailable");return false;}
            const auto deadline=threads_.virtual_us+*delay;
            Wait next{&rt,*id,generation,threads_.virtual_us,deadline,threads_.timer_serial+1,thread.timer_order,0,*identity,thread};
            next.saved.context=rt.cpu();next.saved.running=false;next.saved.delay_until=deadline;next.saved.timer_order=next.order;
            job_.prepare(rt,adapter,decoder,output,{*id,generation},threads_.virtual_us,deadline);next.lease=job_.serial();
            static_assert(std::is_nothrow_move_constructible_v<Wait>);
            auto &waiting=threads_.threads.at(*id);waiting.context=rt.cpu();waiting.running=false;waiting.delay_until=deadline;waiting.timer_order=next.order;
            threads_.timer_serial=next.order;wait_.emplace(std::move(next));++requests;rt.stop("ATRAC exclusive idle decode pending");return true;
        }catch(const std::exception &e){rt.stop(std::string("ATRAC idle preparation refused: ")+e.what());return false;}
        catch(...){rt.stop("ATRAC idle preparation refused: unknown policy exception");return false;}
    }
    bool resume(){
        if(!valid_wait())return false;
        auto &w=*wait_;auto &rt=*w.runtime;
        try{job_.complete({w.id,w.generation},w.deadline);}catch(const std::exception &){return false;}
        rt.cpu().pc=rt.cpu().gpr[31];auto &thread=threads_.threads.at(w.id);
        thread.context=rt.cpu();thread.running=true;thread.delay_until.reset();thread.timer_order=w.old_order;
        threads_.virtual_us=w.deadline;++threads_.idle_resumes;++completions;wait_.reset();return true;
    }
    bool cancel(){
        if(!valid_wait())return false;
        auto &w=*wait_;auto &thread=threads_.threads.at(w.id);
        job_.cancel();thread.context=w.runtime->cpu();thread.running=true;thread.delay_until.reset();thread.timer_order=w.old_order;
        w.runtime->stop("ATRAC exclusive idle decode canceled");++cancellations;wait_.reset();return true;
    }
private:
    struct Wait {
        psprecomp::Runtime *runtime;std::uint32_t id;std::uint64_t generation,start,deadline,order,old_order,lease,identity;DormantThread saved;
    };
    ThreadServices &threads_;AtracDecodeJob job_;std::optional<Wait> wait_;
    bool quiet()const{return threads_.threads.size()==1&&threads_.ready_queue.empty()&&!threads_.ready_id&&!threads_.pending_handoff&&!threads_.pending_idle_delay&&!threads_.pending_idle_sleep;}
    bool callbacks(unsigned id)const{return !threads_.has_pending_callbacks||threads_.has_pending_callbacks(id);}
    static bool same_thread(const DormantThread &a,const DormantThread &b){
        return a.name==b.name&&a.entry==b.entry&&a.priority==b.priority&&a.attributes==b.attributes&&a.gp==b.gp&&a.stack_base==b.stack_base&&a.stack_size==b.stack_size&&
            a.ready==b.ready&&a.running==b.running&&ThreadServices::same_context(a.context,b.context)&&a.waiting_semaphore==b.waiting_semaphore&&a.sleeping==b.sleeping&&
            a.wakeup_count==b.wakeup_count&&a.delay_until==b.delay_until&&a.vblank_wait==b.vblank_wait&&a.timer_order==b.timer_order&&a.started==b.started&&a.waiting_umd==b.waiting_umd;
    }
    bool valid_wait()const{
        try{
            if(!wait_||!quiet()||!latency||!latency_identity)return false;
            const auto &w=*wait_;const auto found=threads_.threads.find(w.id);
            return found!=threads_.threads.end()&&job_.pending()&&job_.serial()==w.lease&&threads_.allow_wait_switches&&threads_.can_handoff&&threads_.can_handoff()&&
                latency_identity()==std::optional<std::uint64_t>{w.identity}&&!callbacks(w.id)&&threads_.virtual_us==w.start&&threads_.timer_serial==w.order&&
                psprecomp::runtime_thread_uid()==static_cast<std::int32_t>(w.id)&&psprecomp::runtime_thread_switch_generation()==w.generation&&
                w.runtime->stopped()&&w.runtime->stop_reason()=="ATRAC exclusive idle decode pending"&&same_thread(found->second,w.saved)&&ThreadServices::same_context(w.runtime->cpu(),w.saved.context);
        }catch(...){return false;}
    }
};
}
