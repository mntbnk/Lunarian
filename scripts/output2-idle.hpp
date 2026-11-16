#pragma once
#include "output2-channel.hpp"
#include "thread-services.hpp"
#include <functional>
namespace ff4 {
// One-worker diagnostic corridor. Dependencies/policy captures must outlive
// cleanup. No normal binding, hardware clock or shared event queue is provided.
// Policies are trusted side-effect-free callbacks; change identity when their
// meaning changes. This is not a concurrent/reentrant callback environment.
class Output2Idle {
public:
    struct Event {unsigned frames;std::uint64_t after_us;};
    std::function<std::optional<Event>(Output2Channel::View)> event_policy;
    std::function<std::optional<std::uint64_t>()> policy_identity;
    Output2Idle(ThreadServices &threads,Output2Channel &channel):threads_(threads),channel_(channel){}
    Output2Idle(const Output2Idle &)=delete;Output2Idle &operator=(const Output2Idle &)=delete;
    ~Output2Idle(){
        if(wait_){wait_->runtime->stop("Output2 driver destroyed with unresolved wait");channel_.leased_=false;}
    }
    bool pending()const{return wait_.has_value();}
    unsigned immediate=0,waits=0,completions=0;
    bool request(psprecomp::Runtime &rt,unsigned volume,unsigned address){
        if(wait_){if(&rt!=wait_->runtime||!rt.stopped())rt.stop("Output2 wait reentry unsupported");return false;}
        try{
            const auto id=threads_.current_id();const auto generation=psprecomp::runtime_thread_switch_generation();
            if(!id||!quiet()||!threads_.allow_wait_switches||!threads_.threads.at(*id).started||threads_.threads.at(*id).vblank_wait||
               psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*id)||!generation||!threads_.valid_switch_call(rt,rt.cpu())||
               callbacks(*id)||threads_.timer_serial==UINT64_MAX||&channel_.memory_!=&rt.memory()||channel_.leased_){
                rt.stop("Output2 exclusive caller unavailable");return false;
            }
            if(!event_policy||!policy_identity){rt.stop("Output2 event policy unavailable");return false;}
            const auto identity=policy_identity();if(!identity){rt.stop("Output2 event policy unavailable");return false;}
            const auto thread=threads_.threads.at(*id);const auto sp=rt.cpu().gpr[29];
            if(sp<thread.stack_base||std::uint64_t(sp)+16>std::uint64_t(thread.stack_base)+thread.stack_size){rt.stop("Output2 caller stack unavailable");return false;}
            Output2Channel candidate(rt.memory());candidate.state_=channel_.state_;
            const auto reply=candidate.submit(volume,address,{*id,generation});
            if(!reply.wait_ticket){channel_.state_=candidate.state_;rt.cpu().set_gpr(2,reply.result);++immediate;return true;}
            const auto plan=event_policy(candidate.view());
            if(!plan||plan->frames!=Output2Channel::frames-candidate.state_.played||!plan->after_us||plan->after_us>UINT64_MAX-threads_.virtual_us){
                rt.stop("Output2 completion event unavailable");return false;
            }
            Wait next{&rt,*id,generation,threads_.virtual_us,threads_.virtual_us+plan->after_us,
                threads_.timer_serial+1,thread.timer_order,*identity,reply.wait_ticket,plan->frames,
                rt.cpu(),rt.memory().bytes(),thread,candidate.state_};
            next.saved.context=rt.cpu();next.saved.running=false;next.saved.delay_until=next.deadline;next.saved.timer_order=next.order;
            static_assert(std::is_nothrow_move_constructible_v<Wait>);
            channel_.state_=candidate.state_;channel_.leased_=true;
            auto &parked=threads_.threads.at(*id);parked.context=rt.cpu();parked.running=false;parked.delay_until=next.deadline;parked.timer_order=next.order;
            threads_.timer_serial=next.order;wait_.emplace(std::move(next));++waits;rt.stop("Output2 exclusive completion pending");return true;
        }catch(const std::exception &e){rt.stop(std::string("Output2 request refused: ")+e.what());return false;}
        catch(...){rt.stop("Output2 request refused: unknown policy exception");return false;}
    }
    std::optional<std::vector<std::int32_t>> resume(){
        if(!valid())return {};
        try{
            auto &w=*wait_;auto &rt=*w.runtime;
            Output2Channel candidate(rt.memory());candidate.state_=channel_.state_;
            auto pcm=candidate.consume(w.frames);const auto result=candidate.take_completion({w.id,w.generation},w.ticket);
            if(!valid())return {};
            channel_.state_=candidate.state_;channel_.leased_=false;
            rt.cpu().set_gpr(2,result);rt.cpu().pc=rt.cpu().gpr[31];auto &thread=threads_.threads.at(w.id);
            thread.context=rt.cpu();thread.running=true;thread.delay_until.reset();thread.timer_order=w.old_order;
            threads_.virtual_us=w.deadline;++threads_.idle_resumes;++completions;wait_.reset();return pcm;
        }catch(...){return {};}
    }
private:
    struct Wait {
        psprecomp::Runtime *runtime;unsigned id;std::uint64_t generation,start,deadline,order,old_order,identity,ticket;unsigned frames;
        psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;DormantThread saved;Output2Channel::State queued;
    };
    ThreadServices &threads_;Output2Channel &channel_;std::optional<Wait> wait_;
    bool quiet()const{return threads_.threads.size()==1&&threads_.ready_queue.empty()&&!threads_.ready_id&&!threads_.pending_handoff&&!threads_.pending_idle_delay&&!threads_.pending_idle_sleep;}
    bool callbacks(unsigned id)const{return !threads_.has_pending_callbacks||threads_.has_pending_callbacks(id);}
    static bool same_thread(const DormantThread &a,const DormantThread &b){
        return a.name==b.name&&a.entry==b.entry&&a.priority==b.priority&&a.attributes==b.attributes&&a.gp==b.gp&&a.stack_base==b.stack_base&&a.stack_size==b.stack_size&&
            a.ready==b.ready&&a.running==b.running&&ThreadServices::same_context(a.context,b.context)&&a.waiting_semaphore==b.waiting_semaphore&&a.sleeping==b.sleeping&&
            a.wakeup_count==b.wakeup_count&&a.delay_until==b.delay_until&&a.vblank_wait==b.vblank_wait&&a.timer_order==b.timer_order&&a.started==b.started&&a.waiting_umd==b.waiting_umd;
    }
    bool valid()const{
        try{
            if(!wait_||!quiet()||!event_policy||!policy_identity)return false;
            const auto &w=*wait_;const auto found=threads_.threads.find(w.id);
            return found!=threads_.threads.end()&&channel_.leased_&&channel_.state_==w.queued&&threads_.allow_wait_switches&&threads_.can_handoff&&threads_.can_handoff()&&
                policy_identity()==std::optional<std::uint64_t>{w.identity}&&!callbacks(w.id)&&threads_.virtual_us==w.start&&threads_.timer_serial==w.order&&
                psprecomp::runtime_thread_uid()==static_cast<std::int32_t>(w.id)&&psprecomp::runtime_thread_switch_generation()==w.generation&&w.runtime->stopped()&&
                w.runtime->stop_reason()=="Output2 exclusive completion pending"&&same_thread(found->second,w.saved)&&ThreadServices::same_context(w.runtime->cpu(),w.cpu)&&w.runtime->memory().bytes()==w.ram;
        }catch(...){return false;}
    }
};
}
