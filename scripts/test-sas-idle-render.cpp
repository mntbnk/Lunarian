#include "sas-idle-render.hpp"
#include <iostream>
using S=ff4::SasCoreServices;using E=ff4::SasEnvelope;using M=ff4::SasPcmMixer;
static constexpr unsigned core=0x08b08980,source=0x08850000,out=0x08840000,id=0x100;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
struct F {
    psprecomp::Runtime rt;ff4::ThreadServices threads;S services;ff4::SasIdleRender render{threads};
    bool dispatch=true,callback=false;
    F(){
        services.enable_guarded_probe_core();services.bind(rt);
        auto call=[&](unsigned nid,std::vector<unsigned> args){for(unsigned i=0;i<args.size();++i)rt.cpu().gpr[4+i]=args[i];rt.invoke_import("sceSasCore",nid,rt.cpu());check(!rt.stopped() && !rt.cpu().gpr[2],"host service setup failed");};
        call(0x42778a9f,{core,64,32,0,44100});
        std::array<std::uint8_t,32> vag;vag.fill(0x44);vag[0]=vag[16]=0;vag[1]=6;vag[17]=3;rt.memory().copy_in(source,vag);
        call(0x440ca7d8,{core,0,4096,4096,0,0});call(0x019b25eb,{core,0,15,E::maximum,0,0,E::maximum/2});
        call(0x5f9529f6,{core,0,E::maximum});call(0x99944089,{core,0,source,32,1});call(0x76f01aca,{core,0});
        threads.allow_wait_switches=true;threads.can_handoff=[&]{return dispatch;};threads.has_pending_callbacks=[&](auto){return callback;};
        threads.virtual_us=100;threads.timer_serial=5;
        ff4::DormantThread t{"unit fixture",0x08810000,0x30,0,0,0x09e00000,0x1000};t.started=true;t.running=true;
        rt.cpu().pc=t.entry;rt.cpu().gpr[29]=t.stack_base+0xc00;rt.cpu().gpr[31]=t.entry+4;rt.cpu().gpr[2]=0xdeadbeef;
        for(unsigned i=0;i<32;++i)rt.cpu().set_fpr_bits(i,0x7fc00000+i);
        t.context=rt.cpu();threads.threads.emplace(id,t);psprecomp::set_runtime_thread_identity(id,t.name);
    }
    void policy(){render.latency=[](const auto &)->std::optional<std::uint64_t>{return 400;};}
    auto ram(){return rt.memory().bytes();}
    bool request(M::Output output={out,64}){return render.request(rt,services,core,output);}
};
int main(){try{
    for(unsigned scenario=0;scenario<16;++scenario){
        F f;f.policy();M::Output output{out,64};
        switch(scenario){
        case 0:f.render.latency={};break;
        case 1:f.render.latency=[](const auto &)->std::optional<std::uint64_t>{return {};};break;
        case 2:f.render.latency=[](const auto &)->std::optional<std::uint64_t>{return 0;};break;
        case 3:f.threads.virtual_us=UINT64_MAX-100;break;
        case 4:f.dispatch=false;break;
        case 5:f.callback=true;break;
        case 6:f.threads.ready_queue.push_back(id);f.threads.ready_id=id;break;
        case 7:{auto second=f.threads.threads.at(id);second.running=false;f.threads.threads.emplace(id+1,second);break;}
        case 8:f.threads.pending_idle_sleep=id;break;
        case 9:psprecomp::set_runtime_thread_identity(id+1,"wrong owner");break;
        case 10:f.threads.timer_serial=UINT64_MAX;break;
        case 11:f.threads.allow_wait_switches=false;break;
        case 12:f.rt.cpu().gpr[29]=out;break;
        case 13:f.threads.threads.at(id).started=false;break;
        case 14:f.services.state->cores.at(core).vag_sources[0]=false;break;
        case 15:output.address=core;break;
        }
        const auto bytes=f.ram();const auto cpu=f.rt.cpu();const auto cores=f.services.state->cores;
        const auto serial=f.threads.timer_serial,time=f.threads.virtual_us;
        check(!f.request(output) && !f.render.pending() && !f.services.state->render_pending && f.services.state->cores==cores && f.ram()==bytes &&
            ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && f.threads.timer_serial==serial && f.threads.virtual_us==time && f.threads.threads.at(id).running,
            "unsupported request must preserve caller/core/RAM/clock/event state");
    }
    {
        F f;f.policy();const auto bytes=f.ram();const auto cores=f.services.state->cores;const auto cpu=f.rt.cpu();
        check(f.request() && !f.threads.current_id() && f.threads.threads.at(id).delay_until==500 && f.threads.virtual_us==100 &&
            f.threads.timer_serial==6 && f.ram()==bytes && f.services.state->cores==cores,"request must stage exclusive waiting event without output/clock advance");
        const auto waiting=f.threads.threads.at(id);
        auto refuse=[&]{const auto before=f.ram();const auto state=f.services.state->cores;const auto context=f.rt.cpu();
            check(!f.render.resume() && f.render.pending() && f.ram()==before && f.services.state->cores==state &&
                ff4::ThreadServices::same_context(f.rt.cpu(),context) && f.threads.virtual_us==100,"invalid resume must not commit output/context/clock");};
        f.callback=true;refuse();f.callback=false;f.dispatch=false;refuse();f.dispatch=true;
        f.threads.threads.at(id).priority++;refuse();f.threads.threads.at(id)=waiting;
        f.threads.threads.at(id).context.set_fpr_bits(3,0x7fc09999);refuse();f.threads.threads.at(id)=waiting;
        f.threads.timer_serial++;refuse();f.threads.timer_serial--;
        f.services.state->render_serial++;refuse();check(!f.render.cancel(),"stale sound lease cannot cancel a different owner");f.services.state->render_serial--;
        f.rt.cpu().gpr[8]^=1;refuse();f.rt.cpu()=cpu;
        const auto old=f.rt.memory().load8(source);f.rt.memory().store8(source,old^1);refuse();f.rt.memory().store8(source,old);
        check(f.render.resume() && !f.render.pending() && f.threads.current_id()==id && f.threads.virtual_us==500 &&
            !f.threads.threads.at(id).delay_until && f.threads.idle_resumes==1 && f.render.completions==1 && !f.threads.delays && !f.threads.expired_delays,
            "completion must expire sound event and restore one running thread without fake DelayThread");
        auto expected=cpu;expected.set_gpr(2,0);expected.pc=cpu.gpr[31];
        check(ff4::ThreadServices::same_context(f.rt.cpu(),expected) && ff4::ThreadServices::same_context(f.rt.cpu(),f.threads.threads.at(id).context) &&
            f.rt.memory().load16(out+33*4)==16384 && f.services.state->cores.at(core).mixer.status(0).cursor==31,"completion must publish real samples and checked caller continuation");
        check(!f.render.resume(),"completion cannot repeat");
    }
    {
        F f;f.policy();const auto bytes=f.ram();const auto cores=f.services.state->cores;const auto cpu=f.rt.cpu();
        check(f.request() && f.render.cancel() && f.threads.current_id()==id && !f.threads.threads.at(id).delay_until &&
            f.threads.virtual_us==100 && f.threads.timer_serial==6 && f.render.cancellations==1 && !f.services.state->render_pending &&
            f.ram()==bytes && f.services.state->cores==cores && ff4::ThreadServices::same_context(f.rt.cpu(),cpu),"cancel must restore runnable import context without output/result/clock advance");
    }
    {
        F f;const auto bytes=f.ram();const auto cores=f.services.state->cores;const auto cpu=f.rt.cpu();
        {ff4::SasIdleRender temporary(f.threads);temporary.latency=[](const auto &)->std::optional<std::uint64_t>{return 400;};
            check(temporary.request(f.rt,f.services,core,{out,64}),"destructor cancellation request failed");}
        check(f.threads.current_id()==id && !f.threads.threads.at(id).delay_until && !f.services.state->render_pending &&
            f.threads.virtual_us==100 && f.ram()==bytes && f.services.state->cores==cores && ff4::ThreadServices::same_context(f.rt.cpu(),cpu),
            "destroying an unchanged pending driver must cancel its own event/lease without publishing sound");
    }
    {
        F f;f.policy();std::optional<std::uint64_t> identity=17;f.render.latency_identity=[&]{return identity;};
        check(f.request(),"identified policy request failed");const auto bytes=f.ram();const auto cores=f.services.state->cores;const auto cpu=f.rt.cpu();
        identity=18;check(!f.render.resume() && !f.render.cancel(),"changed policy identity must refuse completion/cancel");
        identity.reset();check(!f.render.resume(),"unknown policy identity must refuse completion");
        f.render.latency_identity={};check(!f.render.resume(),"removing policy identity cannot bypass a pending guard");
        check(f.render.pending() && f.ram()==bytes && f.services.state->cores==cores && ff4::ThreadServices::same_context(f.rt.cpu(),cpu) && f.threads.virtual_us==100,
            "identity failures must preserve pending caller/core/RAM/clock");
        identity=17;f.render.latency_identity=[&]{return identity;};check(f.render.resume(),"restored diagnostic identity must permit completion");
    }
    {
        F f;f.policy();check(f.request(),"duplicate-request fixture");
        check(!f.request() && f.rt.stop_reason()=="SAS exclusive idle render pending" && f.render.pending(),"duplicate request on same stopped runtime must not clobber stop reason");
        f.threads.pending_idle_controller=id;check(!f.render.resume(),"pending_idle_controller must refuse resume");f.threads.pending_idle_controller.reset();
        f.threads.pending_idle_semaphore=ff4::ThreadServices::IdleSemaphore{id,0x4000};check(!f.render.resume(),"pending_idle_semaphore must refuse resume");f.threads.pending_idle_semaphore.reset();
        f.threads.threads.at(id).waiting_controller=true;check(!f.render.resume(),"mutated waiting_controller must refuse resume");f.threads.threads.at(id).waiting_controller=false;
        f.render.latency={};check(!f.render.resume(),"cleared latency policy must refuse resume");f.policy();
        check(f.render.resume(),"resume succeeds after restoring state");
    }
    {
        F f;f.render.latency=[](const auto &)->std::optional<std::uint64_t>{throw std::runtime_error("boom");};
        check(!f.request() && f.rt.stopped() && f.rt.stop_reason().find("boom")!=std::string::npos && !f.render.pending(),"throwing latency policy must stop cleanly");
    }
    {
        F f;bool throw_id=false;
        {ff4::SasIdleRender temporary(f.threads);temporary.latency=[](const auto &)->std::optional<std::uint64_t>{return 400;};
            temporary.latency_identity=[&]()->std::optional<std::uint64_t>{if(throw_id)throw std::runtime_error("id boom");return 7;};
            check(temporary.request(f.rt,f.services,core,{out,64}),"throwing-destructor fixture");
            throw_id=true;}
        check(f.rt.stopped() && f.rt.stop_reason()=="SAS idle destroyed with unresolved wait metadata","destructor with throwing/invalid wait must stop runtime instead of terminating");
    }
    std::cout<<"Exclusive SAS idle-event tests passed: request guards, saved-thread wait/expiry/resume, context/clock/policy/state refusals, real PCM, cancellation and no duplicate event\n";
    std::cout<<"Unit thread records and 400us latency are fixtures; actual modeled thread creation/start and AOT caller flow are exercised separately\n";
}catch(const std::exception &e){std::cerr<<"SAS IDLE EVENT FAILURE: "<<e.what()<<'\n';return 1;}}
