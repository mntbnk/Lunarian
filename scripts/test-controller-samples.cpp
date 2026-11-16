#include "controller-samples.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
using Queue=ff4::ControllerSamples;
static std::shared_ptr<ff4::ControllerConfigServices::State> config(){return std::make_shared<ff4::ControllerConfigServices::State>();}
int main(){
    {Queue q(config(),{0,128,128},0);check(q.unread()==1,"explicit seed unread");
     auto initial=q.prepare(8,false);check(initial && initial->samples().size()==1 && initial->samples()[0].timestamp==0,"partial initial read");
     check(q.commit(*initial) && !q.unread() && !q.commit(*initial),"consume once");
     auto empty=q.prepare(8,false);check(empty && empty->needs_wait() && !q.commit(*empty) && !q.unread(),"empty read needs real wait");
     check(q.append({0x4000,20,240},16684) && !q.commit(*empty),"new sample invalidates empty plan");
     auto read=q.prepare(8,false);check(read->samples().size()==1 && read->samples()[0].buttons==0x4000 && read->samples()[0].timestamp==16684,"read real appended record");}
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
    std::cout<<"Controller sample ring: partial/newest reads, non-consuming peeks, wrap/overflow, empty wait indication, atomic plans, ABI and shared-mode sampling passed\n";
}
