#include "output2-channel.hpp"
#include <iostream>
using Channel=ff4::Output2Channel;
constexpr unsigned a=0x08840000,b=0x08841000;constexpr Channel::Caller caller{0x109,7,true,false};
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
template<class F>static void refused(Channel &channel,psprecomp::GuestMemory &memory,F action){
    const auto state=channel.view();const auto bytes=memory.bytes();bool rejected=false;try{action();}catch(const std::runtime_error &){rejected=true;}
    check(rejected&&channel.view()==state&&memory.bytes()==bytes,"Refused operation mutated channel/RAM");
}
static void write(psprecomp::GuestMemory &mem,unsigned address,const std::vector<std::int32_t> &samples){for(unsigned i=0;i<samples.size();++i)mem.store16(address+2*i,static_cast<std::uint16_t>(samples[i]));}
int main(){try{
    psprecomp::GuestMemory mem;Channel c(mem);std::vector<std::int32_t> first(1024),second(1024);
    const std::array<int,8> edge{-32768,32767,-3,3,-1,1,0,0};for(unsigned i=0;i<1024;++i){first[i]=edge[i%8];second[i]=int(i)-512;}
    write(mem,a,first);write(mem,b,second);const auto original=mem.bytes();
    check(c.submit(0x8000,a,caller).result==Channel::not_reserved&&c.release_idle()==Channel::not_reserved,"Unreserved errors differ");
    check(c.submit(0x100000,a,caller).result==Channel::invalid_volume,"Volume validation order differs");
    check(c.reserve(16)==Channel::invalid_size&&c.reserve(4112)==Channel::invalid_size,"Reserve range validation differs");
    refused(c,mem,[&]{c.reserve(1024);});check(c.reserve(0x80000200)==0&&c.reserve(512)==Channel::already_reserved,"512/MSB/duplicate reserve differs");
    for(auto wrong:std::array<Channel::Caller,5>{{{0,7,true,false},{0x80000000,7,true,false},{0x109,0,true,false},{0x109,7,false,false},{0x109,7,true,true}}})refused(c,mem,[&]{c.submit(0x8000,a,wrong);});
    for(unsigned address:{a+1,0x04000000u,0x09ffff00u,0xfffffff0u})refused(c,mem,[&]{c.submit(0x8000,address,caller);});
    refused(c,mem,[&]{c.consume(0);});refused(c,mem,[&]{c.consume(1025);});
    check(c.submit(0x8000,0,caller).result==0&&c.consume(512).empty(),"Idle null/empty consumption invented output");
    auto reply=c.submit(0x8000,a,caller);check(reply.result==512&&!reply.wait_ticket&&c.view().queued==1&&!c.view().completion&&c.view().played==0,"First idle submission blocked or consumed early");
    check(mem.bytes()==original,"Submission changed guest PCM");
    reply=c.submit(0x8000,b,caller);check(reply.result==512&&reply.wait_ticket&&c.view().queued==2&&c.view().wait&&!c.view().wait->ready,"Second submission did not stage wait");const auto ticket=reply.wait_ticket;
    const auto full=c.view();check(c.submit(0x8000,a,caller).result==Channel::busy&&c.submit(0x8000,0,caller).result==Channel::busy&&c.view()==full,"Third/full-null did not refuse without mutation");
    check(c.submit(0x100000,0x04000000,caller).result==Channel::invalid_volume&&c.view()==full,"Full queue bypassed volume validation");
    refused(c,mem,[&]{c.take_completion(caller,ticket);});refused(c,mem,[&]{c.release_idle();});
    auto part=c.consume(128);check(part==std::vector<std::int32_t>(first.begin(),first.begin()+256)&&c.view().played==128&&!c.view().wait->ready,"Partial consumption completed too early");
    first[256]=1234;first[257]=-2345;mem.store16(a+512,1234);mem.store16(a+514,static_cast<std::uint16_t>(-2345));
    const auto changed=mem.bytes();part=c.consume(384);check(part==std::vector<std::int32_t>(first.begin()+256,first.end())&&c.view().queued==1&&c.view().played==0&&c.view().wait->ready&&!c.view().completion,"Late-read descriptor boundary/completion differs");
    for(auto wrong:std::array<Channel::Caller,4>{{{0x108,7,true,false},{0x109,8,true,false},{0x109,7,false,false},{0x109,7,true,true}}})refused(c,mem,[&]{c.take_completion(wrong,ticket);});
    refused(c,mem,[&]{c.take_completion(caller,ticket+1);});refused(c,mem,[&]{c.submit(0x8000,a,caller);});
    check(c.take_completion(caller,ticket)==512&&!c.view().wait,"Wait receipt lost result");refused(c,mem,[&]{c.take_completion(caller,ticket);});
    check(c.consume(512)==second&&c.view().queued==0&&c.view().completion&&mem.bytes()==changed,"Second buffer/FIFO/guest preservation differs");
    check(c.consume(512).empty()&&c.release_idle()==0&&c.reserve(512)==0,"Drain/release/re-reserve differs");
    // Global gain at consumption time: a later accepted output updates the SRC
    // channel's gain; queued descriptors retain addresses, not copied PCM/gain.
    c.submit(0x8000,a,caller);reply=c.submit(0x4000,b,caller);auto half=first;
    for(auto &sample:half)sample=sample>=0?sample/2:-((-sample+1)/2);
    check(c.consume(512)==half&&c.take_completion(caller,reply.wait_ticket)==512,"Live gain/negative rounding differs");
    c.consume(512);check(c.release_idle()==0&&c.reserve(512)==0,"Second reset failed");
    c.submit(0xfffff,a,caller);const auto amplified=c.consume(512);check(amplified[0]==-1048575&&amplified[1]>32767,"Wide volume product clipped or overflowed");
    check(c.release_idle()==0&&c.reserve(512)==0,"Amplified reset failed");
    // A null pointer waits for a completion without adding a descriptor.
    c.submit(0x8000,a,caller);reply=c.submit(0x1000,0,caller);check(reply.result==0&&reply.wait_ticket&&c.view().queued==1&&c.view().volume==0x8000,"Null wait altered volume/queue");
    c.consume(512);check(c.take_completion(caller,reply.wait_ticket)==0&&!c.view().completion,"Null wait completion differs");
    check(c.release_idle()==0&&c.reserve(512)==0,"Null reset failed");
    // Completing both queued buffers latches the second completion after the
    // first made the single waiter ready. Releasing cannot discard that waiter.
    c.submit(0x8000,a,caller);reply=c.submit(0x8000,b,caller);check(reply.wait_ticket>ticket,"Wait serial reused across release/reserve");
    auto both=c.consume(1024);auto expected=first;expected.insert(expected.end(),second.begin(),second.end());
    check(both==expected&&c.view().queued==0&&c.view().completion&&c.view().wait->ready,"Double descriptor completion latch differs");
    refused(c,mem,[&]{c.release_idle();});c.take_completion(caller,reply.wait_ticket);
    check(c.submit(0x8000,0,caller).result==0&&c.view().completion,"Idle null altered pending completion");
    check(c.release_idle()==0&&mem.bytes()==changed,"Final queue handling wrote guest memory");
    check(c.reserve(512)==0,"Alias test reserve failed");
    c.submit(0x8000,a|0x40000000,caller);check(c.consume(512)==first,"Canonical RAM alias did not read the queued source");
    c.submit(0,a,caller);const auto muted=c.consume(512);check(muted.size()==1024&&std::all_of(muted.begin(),muted.end(),[](auto sample){return sample==0;}),"Explicit zero gain dropped frames or emitted nonzero samples");
    check(c.release_idle()==0&&mem.bytes()==changed,"Alias/gain consumption wrote guest source");
    std::cout<<"Output2 diagnostic queue passed: reserve/errors, two descriptors, first immediate/second wait/third busy, late reads, partial/FIFO completion, null waits, gain and stale receipt guards\n";
    std::cout<<"Frame-driven only: no HLE binding, DMA clock, thread scheduling, device output or hardware parity claimed\n";
}catch(const std::exception &e){std::cerr<<"OUTPUT2 CHANNEL FAILURE: "<<e.what()<<'\n';return 1;}}
