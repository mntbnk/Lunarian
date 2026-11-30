#pragma once
#include "controller-samples.hpp"
#include "thread-services.hpp"
#include "controller-sampling-clock.hpp"
#include <functional>
namespace ff4 {
// Buffered reads plus bounded controller waits with a ready peer or opted-in idle reader.
// No seed, sample production or host device is supplied.
struct ControllerReadServices {
    struct WaitingRead {std::uint32_t owner,pointer,count;psprecomp::AllegrexContext context;};
    struct State {
        std::shared_ptr<ControllerSamples> samples;
        std::function<bool(std::uint32_t)> can_read;
        std::shared_ptr<ThreadServices> threads;
        std::optional<WaitingRead> waiting;
        unsigned reads=0,peeks=0,refused=0,waits=0,wakes=0;
    };
    std::shared_ptr<State> state;
    static std::function<bool(std::uint32_t)> wrap_guard(std::function<bool()> fn){
        if(!fn)return {};
        return [f=std::move(fn)](std::uint32_t){return f();};
    }
    ControllerReadServices(std::shared_ptr<ControllerSamples> samples,std::function<bool(std::uint32_t)> can_read,std::shared_ptr<ThreadServices> threads={})
        :state(std::make_shared<State>(State{std::move(samples),std::move(can_read),std::move(threads),{}})){
        if(!state->samples || !state->can_read)throw std::invalid_argument("Controller read backend requires buffer and context guard");
    }
    template<class Fn> requires std::invocable<Fn> && (!std::invocable<Fn,std::uint32_t>)
    ControllerReadServices(std::shared_ptr<ControllerSamples> samples,Fn can_read,std::shared_ptr<ThreadServices> threads={})
        :ControllerReadServices(std::move(samples),wrap_guard(std::move(can_read)),std::move(threads)){}
    bool cancel_pending_wait(){
        if(!state->waiting)return false;
        state->waiting.reset();
        if(state->waits)--state->waits;
        return true;
    }
    bool complete_idle_wait(psprecomp::Runtime &rt){
        auto &s=*state;
        if(!s.threads || !s.waiting || s.samples->unread()!=1 || s.samples->last_sample_time()!=s.threads->virtual_us ||
           !s.can_read(s.waiting->owner) || !s.threads->can_resume_idle_controller(rt,s.waiting->owner))return false;
        const auto &request=*s.waiting;const auto &saved=s.threads->threads.at(request.owner).context;
        if(!ThreadServices::same_context(saved,request.context) || request.pointer!=request.context.gpr[4] || request.count!=request.context.gpr[5] ||
           !request.count || request.count>64 ||
           (request.pointer&3) || psprecomp::GuestMemory::canonical(request.pointer)<psprecomp::GuestMemory::kPhysicalBase ||
           !rt.memory().contains(request.pointer,std::size_t(request.count)*16))return false;
        const auto transfer=s.samples->prepare(1,false);if(!transfer || transfer->needs_wait())return false;
        auto record=transfer->samples()[0];record.buttons&=0x00ffffffu;const auto bytes=record.bytes();
        if(!s.samples->commit(*transfer))return false;
        rt.memory().copy_in(request.pointer,bytes);
        // No scheduler state changed since preflight; single virtual CPU.
        if(!s.threads->resume_idle_controller(rt,request.owner,1))throw std::runtime_error("Controller wake preflight invalidated");
        s.waiting.reset();++s.reads;++s.wakes;return true;
    }
    std::optional<ThreadServices::Handoff> sample_and_resume_idle(psprecomp::Runtime &rt,ControllerSamplingClock &clock,
        ControllerSamples::Input input,std::optional<std::uint64_t> other_event={}){
        auto &s=*state;
        if(!s.threads || !s.waiting || s.samples->unread() || !clock.uses_samples(*s.samples) || !clock.next_deadline() || !s.can_read(s.waiting->owner))return {};
        const auto request=*s.waiting;const auto target=s.threads->threads.find(request.owner);
        if(target==s.threads->threads.end() || !ThreadServices::same_context(target->second.context,request.context) ||
           request.pointer!=request.context.gpr[4] || request.count!=request.context.gpr[5] ||
           !request.count || request.count>64 || (request.pointer&3) ||
           psprecomp::GuestMemory::canonical(request.pointer)<psprecomp::GuestMemory::kPhysicalBase ||
           !rt.memory().contains(request.pointer,std::size_t(request.count)*16))return {};
        const auto at=*clock.next_deadline();
        return s.threads->resume_idle_at_controller_event(rt,request.owner,at,[&]{
            auto record=clock.sample_for_waiter(at,input);if(!record)return false;
            record->buttons&=0x00ffffffu;const auto bytes=record->bytes();rt.memory().copy_in(request.pointer,bytes);
            s.waiting.reset();++s.reads;++s.wakes;return true;
        },other_event);
    }
    void bind(psprecomp::Runtime &rt){
        for(const auto [nid,peek]:{std::pair{0x1f803938u,false},std::pair{0x3a622550u,true}}){
            rt.register_hle("sceCtrl",nid,[s=state,peek](auto &runtime,auto &cpu){
                auto refuse=[&](const char *why){++s->refused;runtime.stop(why);};
                const auto pointer=cpu.gpr[4],count=cpu.gpr[5];auto &memory=runtime.memory();
                const auto physical=psprecomp::GuestMemory::canonical(pointer);
                if(!count || count>64 || (pointer&3) || physical<psprecomp::GuestMemory::kPhysicalBase ||
                   !memory.contains(pointer,std::size_t(count)*16)){
                    refuse("Controller sample destination/count unsupported");return;
                }
                const auto caller=s->threads?s->threads->current_id().value_or(0):0u;
                if(!peek && !s->can_read(caller)){refuse("Controller read context unsupported");return;}
                if(!peek && s->waiting){refuse("Controller reader wake pending");return;}
                const auto transfer=s->samples->prepare(count,peek);
                if(!transfer){refuse("Controller read transfer unsupported");return;}
                if(transfer->needs_wait()){
                    if(!s->threads){refuse("Controller read wait backend unavailable");return;}
                    const auto owner=s->threads->current_id();
                    if(!owner || !s->threads->can_request_controller_wait(runtime,cpu)){
                        refuse("Controller read wait scheduling unavailable");return;
                    }
                    if(!s->threads->request_wait(runtime,cpu,ThreadServices::WaitKind::controller)){++s->refused;return;}
                    s->waiting=WaitingRead{*owner,pointer,count,cpu};++s->waits;return;
                }
                std::vector<std::uint8_t> output;output.reserve(transfer->samples().size()*16);
                for(auto record:transfer->samples()){
                    // Pinned reference user mask: system disc/media/remote
                    // transport bits above bit23 are not exposed by this API.
                    record.buttons&=0x00ffffffu;const auto bytes=record.bytes();
                    output.insert(output.end(),bytes.begin(),bytes.end());
                }
                if(!s->samples->commit(*transfer)){refuse("Controller sample transfer became stale");return;}
                memory.copy_in(pointer,output);cpu.set_gpr(2,static_cast<std::uint32_t>(transfer->samples().size()));
                if(peek)++s->peeks;else ++s->reads;
            });
        }
    }
};
}
