#include "output2-timeline.hpp"
#include <iostream>
using Clock=ff4::Output2BlockClock;using Timeline=ff4::Output2Timeline;using Channel=ff4::Output2Channel;
constexpr Channel::Caller caller{0x109,7,true,false};constexpr unsigned a=0x09000000,b=0x09001000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
template<class F>static void rejected(F action){bool refused=false;try{action();}catch(const std::runtime_error &){refused=true;}check(refused,"Expected event refusal absent");}
int main(){try{
    Clock clock;check(!clock.next(),"New clock active");clock.arm(100);const auto first=*clock.next();check(first.deadline==1552&&first.index==1&&first.frames==64,"First rational deadline differs");
    rejected([&]{clock.arm(100);});auto stale=first;stale.epoch++;rejected([&]{clock.advance(stale);});check(clock.next()==first,"Refusal changed phase");
    for(unsigned tick=1;tick<=4410;++tick){const auto event=*clock.next();check(event.index==tick&&event.deadline==100+(std::uint64_t(tick)*640000+440)/441,"Sample clock drifted with repeated rounding");if(tick%441==0)check(event.deadline==100+std::uint64_t(tick/441)*640000,"Rational exact phase differs");clock.advance(event);}
    clock.disarm();clock.arm(100);check(clock.next()->epoch!=first.epoch,"Restart reused event identity");rejected([&]{clock.advance(first);});
    Clock overflow;rejected([&]{overflow.arm(UINT64_MAX-1000);});check(!overflow.next(),"Overflow published clock");overflow.arm(UINT64_MAX-1552);const auto last=*overflow.next();rejected([&]{overflow.advance(last);});check(overflow.next()==last,"Horizon failure consumed event");
    psprecomp::GuestMemory memory;std::vector<std::int32_t> pcm_a(1024),pcm_b(1024);
    for(unsigned i=0;i<1024;++i){pcm_a[i]=int(i)-512;pcm_b[i]=512-int(i);memory.store16(a+i*2,static_cast<std::uint16_t>(pcm_a[i]));memory.store16(b+i*2,static_cast<std::uint16_t>(pcm_b[i]));}
    Timeline timeline(memory);check(timeline.reserve(512)==0,"Timeline reserve failed");
    const auto reply=timeline.submit(0x8000,a,caller,100);check(reply.result==512&&!reply.wait_ticket&&timeline.next()->deadline==1552,"First output did not arm phase");
    const auto bytes=memory.bytes();auto unchanged=[&](auto action){const auto view=timeline.view();const auto next=timeline.next();rejected(action);check(timeline.view()==view&&timeline.next()==next&&memory.bytes()==bytes,"Refused event mutated queue, phase or RAM");};
    unchanged([&]{timeline.tick(*timeline.next(),1551);});unchanged([&]{auto event=*timeline.next();event.index++;timeline.tick(event,1552);});
    unchanged([&]{timeline.submit(0x8000,b,caller,99);});unchanged([&]{timeline.submit(0x8000,b,caller,1552);});
    // Read several hardware-sized blocks without a second output call or waiter.
    std::vector<std::int32_t> rendered;for(unsigned n=0;n<3;++n){const auto event=*timeline.next();auto block=timeline.tick(event,event.deadline);check(block.event==event&&block.samples.size()==128,"Tick changed event identity/count");rendered.insert(rendered.end(),block.samples.begin(),block.samples.end());}
    check(timeline.view().played==192&&timeline.view().queued==1,"Running-CPU consumption required a wait");
    const auto phase_before=*timeline.next();const auto waiting=timeline.submit(0x8000,b,caller,5000);
    check(waiting.wait_ticket&&timeline.next()==phase_before,"Second output reset existing audio phase");
    const auto full=timeline.view();check(timeline.submit(0x8000,a,caller,5001).result==Channel::busy&&timeline.next()==phase_before&&timeline.view()==full,"Busy submission changed phase or descriptors");
    // A queued descriptor is read at each tick, not copied when submitted.
    pcm_a[384]=1234;memory.store16(a+384*2,1234);const auto changed=memory.bytes();
    for(unsigned n=4;n<=8;++n){const auto event=*timeline.next();const auto block=timeline.tick(event,event.deadline);rendered.insert(rendered.end(),block.samples.begin(),block.samples.end());check(timeline.view().wait->ready==(n==8),"Wait completed away from descriptor boundary");}
    check(rendered==pcm_a&&timeline.view().queued==1&&timeline.take_completion(caller,waiting.wait_ticket)==512,"First descriptor/receipt differs");
    check(timeline.next()->index==9&&timeline.next()->deadline==100+(9ull*640000+440)/441,"Descriptor transition reset phase");
    // Late service retains every scheduled deadline; it does not reanchor to now.
    std::vector<std::int32_t> second;while(timeline.next()){const auto event=*timeline.next();auto block=timeline.tick(event,30000);second.insert(second.end(),block.samples.begin(),block.samples.end());}
    check(second==pcm_b&&timeline.view().queued==0&&timeline.view().completion&&memory.bytes()==changed,"Late catch-up dropped/repeated PCM or changed RAM");
    timeline.submit(0x8000,a,caller,31000);check(timeline.next()->index==1&&timeline.next()->epoch!=phase_before.epoch&&timeline.next()->deadline==32452,"Idle restart failed to create a fresh phase");
    const auto restart=*timeline.next();rejected([&]{timeline.tick(phase_before,32452);});check(timeline.next()==restart,"Old-phase event advanced restart");
    rejected([&]{timeline.release_idle();});check(timeline.next()==restart,"Rejected active release disarmed phase");
    while(timeline.next()){const auto event=*timeline.next();timeline.tick(event,event.deadline);}
    check(timeline.release_idle()==0&&!timeline.next(),"Idle release failed");
    Timeline horizon(memory);horizon.reserve(512);const auto empty=horizon.view();rejected([&]{horizon.submit(0x8000,a,caller,UINT64_MAX-1000);});check(horizon.view()==empty&&!horizon.next(),"Failed arm left a submitted descriptor");
    Timeline last_tick(memory);last_tick.reserve(512);last_tick.submit(0x8000,a,caller,UINT64_MAX-1552);const auto last_event=*last_tick.next();const auto last_view=last_tick.view();
    rejected([&]{last_tick.tick(last_event,last_event.deadline);});check(last_tick.next()==last_event&&last_tick.view()==last_view&&memory.bytes()==changed,"Next-deadline overflow partially consumed PCM");
    std::cout<<"Output2 timeline passed: 64-frame/44100-Hz rational phase, idle start/restart, ongoing consumption, no submission rephase, late FIFO catch-up and atomic stale/overflow refusal\n";
    std::cout<<"Ideal sample profile only; no CPU-cycle rounding, cross-channel DMA phase, kernel waits, normal provider or device output claimed\n";
}catch(const std::exception &e){std::cerr<<"OUTPUT2 TIMELINE FAILURE: "<<e.what()<<'\n';return 1;}}
