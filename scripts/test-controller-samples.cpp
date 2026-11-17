#include "controller-samples.hpp"
#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
using Queue=ff4::ControllerSamples;
static std::shared_ptr<ff4::ControllerConfigServices::State> config(){return std::make_shared<ff4::ControllerConfigServices::State>();}
int main(){try{
    {Queue q(config(),{0,128,128},0);check(q.unread()==1,"explicit seed unread");
     auto initial=q.prepare(8,false);check(initial && initial->samples().size()==1 && initial->samples()[0].timestamp==0,"partial initial read");
     check(q.commit(*initial) && !q.unread() && !q.commit(*initial),"consume once");
     auto empty=q.prepare(8,false);check(empty && empty->needs_wait() && !q.commit(*empty) && !q.unread(),"empty read needs real wait");
     check(q.append({0x4000,20,240},17502) && !q.commit(*empty),"new sample invalidates empty plan");
     auto read=q.prepare(8,false);check(read->samples().size()==1 && read->samples()[0].buttons==0x4000 && read->samples()[0].timestamp==17502,"read real appended record");}
    {Queue q(config(),{0x1234,128,128},0);
     for(unsigned i=1;i<=5;++i)check(q.append({i,0,255},i),"append history");
     auto peek=q.prepare(3,true);check(peek->samples().size()==3 && peek->samples()[0].buttons==3 && peek->samples()[2].buttons==5,"peek latest chronological");
     check(q.commit(*peek) && q.unread()==6,"peek preserves read head");
     auto read=q.prepare(2,false);check(read->samples()[0].buttons==4 && read->samples()[1].buttons==5,"short read selects newest");
     check(q.commit(*read) && !q.unread() && !q.commit(*peek),"short read discards older unread and invalidates plans");
     auto history=q.prepare(64,true);check(history->samples().size()==64 && history->samples()[0].buttons==0x1234 && history->samples()[63].buttons==5 && q.commit(*history),"peek seeded history after consumption");
     check(!q.prepare(0,false) && !q.prepare(65,true) && !q.unread(),"unsupported sizes unchanged");}
    {Queue q(config(),{0,128,128},0);
     for(unsigned i=1;i<=200;++i)check(q.append({i,128,128},i),"wrap append");
     check(q.unread()==63,"ring retains 63 unread");
     auto read=q.prepare(64,false);check(read->samples().size()==63,"maximum partial read");
     for(unsigned i=0;i<63;++i)check(read->samples()[i].timestamp==138+i && read->samples()[i].buttons==138+i,"overflow chronological retained range");
     auto peek=q.prepare(64,true);check(peek->samples()[0].timestamp==137 && peek->samples()[63].timestamp==200,"peek full 64 history");
     check(q.commit(*read) && !q.unread(),"wrap read consumption");}
    {psprecomp::Runtime rt;ff4::ControllerConfigServices cfg;cfg.bind(rt);auto s=cfg.state;
     Queue q(s,{0,1,254},0);auto seed=q.prepare(1,true);check(seed->samples()[0].x==128 && seed->samples()[0].y==128,"digital seed centered");
     rt.cpu().gpr[4]=1;rt.invoke_import("sceCtrl",0x1f4011e6,rt.cpu());check(!rt.stopped() && rt.cpu().gpr[2]==0,"real analog setter");
     check(q.append({0xffffffff,1,254},0x100000005ull),"64-bit time append");
     auto p=q.prepare(1,false);const auto bytes=p->samples()[0].bytes();
     check(bytes==std::array<std::uint8_t,16>{5,0,0,0,255,255,255,255,1,254,0,0,0,0,0,0},"16-byte little-endian ABI, timestamp wrap and reserved zero");
     check(!q.append({0,2,3},0x100000005ull) && !q.append({0,2,3},4) && q.commit(*p),"invalid time is atomic and preserves plan");
     rt.cpu().gpr[4]=0;rt.invoke_import("sceCtrl",0x1f4011e6,rt.cpu());check(!rt.stopped() && rt.cpu().gpr[2]==1,"real digital setter");
     check(q.append({0,0,255},0x100000006ull),"digital sample");auto digital=q.prepare(1,true);check(digital->samples()[0].x==128 && digital->samples()[0].y==128,"mode change affects future sample");
     s->cycle=5555;check(!q.append({1,2,3},0x100000007ull) && q.commit(*digital),"periodic backend unavailable without mutation");}
    {Queue a(config(),{1,128,128},0),b(config(),{2,128,128},0);auto p=a.prepare(1,false);check(!b.commit(*p) && b.unread()==1 && a.commit(*p),"cross-queue transfer refused");}
    {auto s=config();std::weak_ptr<ff4::ControllerConfigServices::State> weak=s;Queue q(s,{0,128,128},0);s.reset();
     check(!weak.expired() && q.append({1,0,0},std::numeric_limits<std::uint64_t>::max()),"shared state lifetime and maximum time");
     auto p=q.prepare(1,true);check(p->samples()[0].timestamp==0xffffffffu && !q.append({2,0,0},1) && q.commit(*p),"full time cannot wrap backwards");}
    {bool threw=false;try{Queue q(nullptr,{0,0,0},0);}catch(const std::invalid_argument &){threw=true;}check(threw,"missing shared configuration refused");}
    {Queue q(config(),{0,128,128},0);ff4::ControllerSamplingClock clock(q,0);
     auto seed=q.prepare(1,false);check(q.commit(*seed),"consume seed before clock events");
     for(const auto deadline:{17502ull,34185ull,50868ull,67552ull,84235ull,100918ull}){
         check(clock.next_deadline()==deadline,"clock exact diagnostic cadence");
         auto before=q.prepare(1,true);const auto unread=q.unread();
         check(!clock.sample_at(deadline-1,{1,0,0}) && !clock.sample_at(deadline+1,{1,0,0}) &&
               clock.next_deadline()==deadline && q.unread()==unread,"early/late event leaves clock and queue unchanged");
         check(q.commit(*before),"refused event preserves prepared transfer");
         check(clock.sample_at(deadline,{0x4000,0,255}),"exact scheduled sample");
         auto record=q.prepare(8,false);check(record->samples().size()==1 && record->samples()[0].timestamp==deadline && record->samples()[0].buttons==0x4000,"clock publishes supplied sample once");
         check(!clock.sample_at(deadline,{1,0,0}) && q.commit(*record),"duplicate deadline refused atomically");
     }}
    {auto s=config();Queue q(s,{0,128,128},17502);ff4::ControllerSamplingClock clock(q,17502);
     check(clock.next_deadline()==34185,"clock created on boundary targets next event");
     auto initial=q.prepare(1,false);check(q.commit(*initial),"consume explicit seed");
     s->cycle=5555;check(!clock.sample_at(34185,{1,2,3}) && clock.next_deadline()==34185 && !q.unread(),"unsupported periodic mode preserves deadline");
     s->cycle=0;s->mode=1;check(clock.sample_at(34185,{1,2,3}),"retry exact event after configuration restored");
     auto p=q.prepare(1,true);check(p->samples()[0].x==2 && p->samples()[0].y==3,"clock respects shared analog state");}
    {const auto maximum=std::numeric_limits<std::uint64_t>::max();Queue q(config(),{0,128,128},maximum);
     ff4::ControllerSamplingClock clock(q,maximum);auto initial=q.prepare(1,false);
     check(!clock.next_deadline() && !clock.sample_at(maximum,{1,0,0}) && q.commit(*initial),"clock exhaustion refuses without mutation");}
    check(ff4::ControllerSamplingClock::next_sample_deadline(16684)==17502 &&
          ff4::ControllerSamplingClock::next_sample_deadline(17501)==17502 &&
          ff4::ControllerSamplingClock::next_sample_deadline(17502)==34185 &&
          ff4::ControllerSamplingClock::next_sample_deadline(34184)==34185,"end-of-vblank boundary arithmetic");
    {Queue q(config(),{0,128,128},16000);auto seed=q.prepare(1,false);check(q.commit(*seed),"consume seed for direct waiter delivery");
     auto stale=q.prepare(1,true);const auto record=q.append_for_waiter({0x4000,1,2},17502);
     check(record && record->timestamp==17502 && record->buttons==0x4000 && record->x==128 && !q.unread() && !q.commit(*stale),"atomic append/consume waiter record");
     auto history=q.prepare(1,true);check(history->samples()[0].timestamp==17502 && q.commit(*history),"waiter record retained in history");
     check(q.append({1,2,3},17503),"normal unread sample");auto valid=q.prepare(1,false);
     check(!q.append_for_waiter({4,5,6},17504) && q.commit(*valid),"direct waiter delivery must not discard unread samples");}
    std::cout<<"Controller sample ring and clock: read/peek/overflow, direct waiter publication, atomic plans, ABI, shared mode and exact phase/refusals passed\n";
}catch(const std::exception &error){std::cerr<<"Controller sample test failure: "<<error.what()<<'\n';return 1;}}
