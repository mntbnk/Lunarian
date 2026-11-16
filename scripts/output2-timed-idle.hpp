#pragma once
#include "output2-timeline.hpp"
#include "thread-services.hpp"
namespace ff4 {
// Explicit ideal-sample profile, exclusive worker and stopped native boundaries.
// Runtime, threads and timeline must outlive cleanup. No normal binding/sink.
class Output2TimedIdle {
public:
    using Event=Output2Timeline::Event;
    struct Step {Output2Timeline::Block block;bool resumed;};
    Output2TimedIdle(ThreadServices &threads,Output2Timeline &timeline):threads_(threads),timeline_(timeline){}
    Output2TimedIdle(const Output2TimedIdle &)=delete;Output2TimedIdle &operator=(const Output2TimedIdle &)=delete;
    ~Output2TimedIdle(){if(wait_){wait_->runtime->stop("Output2 timed driver destroyed with unresolved wait");timeline_.leased_=false;}}
    bool pending()const{return wait_.has_value();}
    unsigned immediate=0,waits=0,blocks=0,completions=0;
    bool request(psprecomp::Runtime &rt,unsigned volume,unsigned address){
        if(wait_){if(&rt!=wait_->runtime||!rt.stopped())rt.stop("Output2 timed reentry unsupported");return false;}
        try{
            const auto id=caller(rt);if(!id||timeline_.leased_||threads_.timer_serial==UINT64_MAX){rt.stop("Output2 timed caller unavailable");return false;}
            const auto generation=psprecomp::runtime_thread_switch_generation();
            Output2Timeline next(rt.memory());copy(next);
            const auto reply=next.submit(volume,address,{*id,generation},threads_.virtual_us);
            if(!reply.wait_ticket){publish(next);rt.cpu().set_gpr(2,reply.result);++immediate;return true;}
            auto phase=next.clock_;const auto remaining=512-next.view().played;
            if(!remaining||(remaining%64))throw std::runtime_error("Output2 partial phase unsupported");
            for(unsigned n=64;n<remaining;n+=64)phase.advance(*phase.next());
            const auto deadline=phase.next()->deadline;
            const auto thread=threads_.threads.at(*id);
            Wait saved{&rt,*id,generation,threads_.virtual_us,deadline,threads_.timer_serial+1,thread.timer_order,
                reply.wait_ticket,rt.cpu(),rt.memory().bytes(),thread,next.channel_.state_,next.next(),next.observed_};
            saved.thread.context=rt.cpu();saved.thread.running=false;saved.thread.delay_until=deadline;saved.thread.timer_order=saved.order;
            static_assert(std::is_nothrow_move_constructible_v<Wait>);
            publish(next);timeline_.leased_=true;auto &parked=threads_.threads.at(*id);
            parked.context=rt.cpu();parked.running=false;parked.delay_until=deadline;parked.timer_order=saved.order;
            threads_.timer_serial=saved.order;wait_.emplace(std::move(saved));++waits;rt.stop("Output2 timed completion pending");return true;
        }catch(const std::exception &e){rt.stop(std::string("Output2 timed request refused: ")+e.what());return false;}
        catch(...){rt.stop("Output2 timed request refused: unknown context exception");return false;}
    }
    // Call only after Runtime::run unwinds. This idle corridor may jump virtual
    // time to one scheduled block; the caller stays parked until the receipt.
    std::optional<Step> step(Event event){
        if(!valid()||timeline_.next()!=event)return {};
        try{
            auto &w=*wait_;Output2Timeline next(w.runtime->memory());copy(next);auto block=next.tick(event,event.deadline);
            const auto receipt=next.view().wait;const bool ready=receipt&&receipt->ready;
            if(!receipt||ready!=(event.deadline==w.deadline)||event.deadline>w.deadline)return {};
            const auto result=ready?next.take_completion({w.id,w.generation},w.ticket):0;
            if(!valid())return {};
            publish(next);threads_.virtual_us=event.deadline;++blocks;
            if(ready){
                timeline_.leased_=false;auto &cpu=w.runtime->cpu();cpu.set_gpr(2,result);cpu.pc=cpu.gpr[31];
                auto &thread=threads_.threads.at(w.id);thread.context=cpu;thread.running=true;thread.delay_until.reset();thread.timer_order=w.old_order;
                ++threads_.idle_resumes;++completions;wait_.reset();
            }else{w.now=event.deadline;w.queued=timeline_.channel_.state_;w.next=timeline_.next();w.observed=timeline_.observed_;}
            return Step{std::move(block),ready};
        }catch(...){return {};}
    }
    // Caller/instruction accounting owns time while running. It must stop native
    // execution and service all due blocks before a subsequent output syscall.
    std::optional<Output2Timeline::Block> service_running(psprecomp::Runtime &rt,Event event){
        try{
            if(wait_||timeline_.leased_||!rt.stopped()||!caller(rt)||timeline_.next()!=event||threads_.virtual_us<event.deadline)return {};
            Output2Timeline next(rt.memory());copy(next);auto block=next.tick(event,threads_.virtual_us);publish(next);++blocks;return block;
        }catch(...){return {};}
    }
private:
    struct Wait {
        psprecomp::Runtime *runtime;unsigned id;std::uint64_t generation,now,deadline,order,old_order,ticket;
        psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;DormantThread thread;Output2Channel::State queued;
        std::optional<Event> next;std::uint64_t observed;
    };
    ThreadServices &threads_;Output2Timeline &timeline_;std::optional<Wait> wait_;
    void copy(Output2Timeline &to)const{to.channel_.state_=timeline_.channel_.state_;to.clock_=timeline_.clock_;to.observed_=timeline_.observed_;}
    void publish(const Output2Timeline &from){timeline_.channel_.state_=from.channel_.state_;timeline_.clock_=from.clock_;timeline_.observed_=from.observed_;}
    bool quiet()const{return threads_.threads.size()==1&&threads_.ready_queue.empty()&&!threads_.ready_id&&!threads_.pending_handoff&&!threads_.pending_idle_delay&&!threads_.pending_idle_sleep;}
    std::optional<unsigned> caller(psprecomp::Runtime &rt)const{
        const auto id=threads_.current_id();
        if(!id||!quiet()||!threads_.allow_wait_switches||!threads_.can_handoff||!threads_.can_handoff()||!threads_.has_pending_callbacks||threads_.has_pending_callbacks(*id)||
           !threads_.threads.at(*id).started||threads_.threads.at(*id).vblank_wait||psprecomp::runtime_thread_uid()!=static_cast<std::int32_t>(*id)||!psprecomp::runtime_thread_switch_generation()||
           !threads_.valid_switch_call(rt,rt.cpu())||&timeline_.memory_!=&rt.memory())return {};
        const auto &t=threads_.threads.at(*id);const auto sp=rt.cpu().gpr[29];if(sp<t.stack_base||std::uint64_t(sp)+16>std::uint64_t(t.stack_base)+t.stack_size)return {};return id;
    }
    static bool same_thread(const DormantThread &a,const DormantThread &b){
        return a.name==b.name&&a.entry==b.entry&&a.priority==b.priority&&a.attributes==b.attributes&&a.gp==b.gp&&a.stack_base==b.stack_base&&a.stack_size==b.stack_size&&a.ready==b.ready&&a.running==b.running&&
            ThreadServices::same_context(a.context,b.context)&&a.waiting_semaphore==b.waiting_semaphore&&a.sleeping==b.sleeping&&a.wakeup_count==b.wakeup_count&&a.delay_until==b.delay_until&&
            a.vblank_wait==b.vblank_wait&&a.timer_order==b.timer_order&&a.started==b.started&&a.waiting_umd==b.waiting_umd;
    }
    bool valid()const{
        try{
            if(!wait_||!quiet())return false;
            const auto &w=*wait_;const auto found=threads_.threads.find(w.id);
            return found!=threads_.threads.end()&&timeline_.leased_&&timeline_.channel_.state_==w.queued&&timeline_.next()==w.next&&timeline_.observed_==w.observed&&
                threads_.allow_wait_switches&&threads_.can_handoff&&threads_.can_handoff()&&threads_.has_pending_callbacks&&!threads_.has_pending_callbacks(w.id)&&
                threads_.virtual_us==w.now&&threads_.timer_serial==w.order&&psprecomp::runtime_thread_uid()==static_cast<std::int32_t>(w.id)&&psprecomp::runtime_thread_switch_generation()==w.generation&&
                w.runtime->stopped()&&w.runtime->stop_reason()=="Output2 timed completion pending"&&same_thread(found->second,w.thread)&&ThreadServices::same_context(w.runtime->cpu(),w.cpu)&&w.runtime->memory().bytes()==w.ram;
        }catch(...){return false;}
    }
};
}
