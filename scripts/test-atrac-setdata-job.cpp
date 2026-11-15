#include "atrac-setdata-job.hpp"
#include "thread-services.hpp"
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
using Adapter=ff4::AtracBufferInterface;using Job=ff4::AtracSetDataJob;
constexpr unsigned source=0x08840000,pcm=0x09800000,counts=0x09900000;
constexpr Adapter::Outputs output{pcm,counts,counts+4,counts+8};
constexpr Job::Caller caller{0x100,7,true,false};
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
template<class Action>static void refuses(Action action){bool rejected=false;try{action();}catch(const std::runtime_error &){rejected=true;}check(rejected,"Expected refusal absent");}
static void seed(psprecomp::Runtime &rt,const std::vector<std::uint8_t> &input){
    rt.memory().copy_in(source,input);auto &cpu=rt.cpu();
    for(unsigned r=1;r<32;++r){cpu.set_gpr(r,0x12340000+r);cpu.set_fpr_bits(r,0x7fc00000+r);}
    for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
    cpu.pc=0x08a2f5f0;cpu.hi=0xabcdef01;cpu.lo=0x23456789;
    cpu.set_gpr(4,0);cpu.set_gpr(5,source);cpu.set_gpr(6,input.size());cpu.set_gpr(29,0x09fff000);
}
int main(int argc,char **argv){try{
    check(argc==2,"Supply a private ATRAC3+ sample");std::ifstream file(argv[1],std::ios::binary);check(bool(file),"Private sample missing");
    const std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    psprecomp::Runtime rt;seed(rt,input);Adapter adapter(rt.memory());check(adapter.acquire(0x1000)==0&&adapter.acquire(0x1000)==1,"ID setup failed");
    const auto original_cpu=rt.cpu();const auto original_ram=rt.memory().bytes();Job job;
    auto unchanged=[&]{check(rt.memory().bytes()==original_ram&&ff4::ThreadServices::same_context(rt.cpu(),original_cpu),"Staging changed guest CPU/RAM");};
    auto invalid=[&](auto action){refuses(action);check(!job.pending(),"Failed prepare published job");unchanged();check(adapter.acquire(0x1000)==Adapter::no_id,"Failed prepare retained lease");};
    for(auto wrong:std::array<Job::Caller,5>{{{0,7,true,false},{0x80000000,7,true,false},{0x100,0,true,false},{0x100,7,false,false},{0x100,7,true,true}}})
        invalid([&]{job.prepare(rt,adapter,0,source,input.size(),wrong,100,500);});
    invalid([&]{job.prepare(rt,adapter,0,source,input.size(),caller,500,500);});
    invalid([&]{job.prepare(rt,adapter,7,source,input.size(),caller,100,500);});
    invalid([&]{job.prepare(rt,adapter,0,source,0,caller,100,500);});
    invalid([&]{job.prepare(rt,adapter,0,source,16,caller,100,500);});
    invalid([&]{job.prepare(rt,adapter,0,0x04000000,input.size(),caller,100,500);});
    invalid([&]{job.prepare(rt,adapter,0,0x09fffff0,input.size(),caller,100,500);});
    psprecomp::Runtime other;invalid([&]{job.prepare(other,adapter,0,source,input.size(),caller,100,500);});
    job.prepare(rt,adapter,0,source,input.size(),caller,100,500);check(job.pending()&&job.serial()==1,"Fresh staged load missing/serial spent by failures");unchanged();
    refuses([&]{(void)adapter.position(0);}); // Candidate must remain invisible.
    const auto first_serial=job.serial();
    auto pending_refusal=[&](auto action){const auto bytes=rt.memory().bytes();const auto cpu=rt.cpu();refuses(action);
        check(job.pending()&&job.serial()==first_serial&&bytes==rt.memory().bytes()&&ff4::ThreadServices::same_context(cpu,rt.cpu()),"Pending refusal changed state");};
    const std::array<unsigned,1> query{counts};
    pending_refusal([&]{adapter.acquire(0x1000);});pending_refusal([&]{adapter.release(0);});pending_refusal([&]{adapter.release(1);});
    pending_refusal([&]{adapter.load_complete(rt.memory(),1,source,input.size());});pending_refusal([&]{adapter.set_loops(0,0);});
    pending_refusal([&]{adapter.query(rt.memory(),0,Adapter::Query::next_samples,query);});pending_refusal([&]{adapter.decode_checked(rt.memory(),0,output);});
    pending_refusal([&]{job.prepare(rt,adapter,0,source,input.size(),caller,100,500);});
    Job competing;pending_refusal([&]{competing.prepare(rt,adapter,1,source,input.size(),caller,100,500);});check(!competing.pending(),"Second SetData job acquired lease");
    ff4::AtracDecodeJob decode;pending_refusal([&]{decode.prepare(rt,adapter,0,output,caller,100,500);});check(!decode.pending(),"Decode job acquired SetData lease");
    pending_refusal([&]{job.complete(caller,499);});
    for(auto wrong:std::array<Job::Caller,4>{{{0x101,7,true,false},{0x100,8,true,false},{0x100,7,false,false},{0x100,7,true,true}}})pending_refusal([&]{job.complete(wrong,500);});
    const std::array<std::function<void(psprecomp::AllegrexContext &)>,9> changes{{
        [](auto &c){c.gpr[2]^=1;},[](auto &c){c.pc^=4;},[](auto &c){c.hi^=1;},[](auto &c){c.lo^=1;},
        [](auto &c){c.set_fpr_bits(3,c.fpr_bits(3)^1);},[](auto &c){c.vfpu[4]=std::bit_cast<float>(std::bit_cast<unsigned>(c.vfpu[4])^1);},
        [](auto &c){c.fcr31^=1;},[](auto &c){c.vfpu_ctrl[0]^=1;},[](auto &c){c.gpr[29]^=16;}
    }};
    for(const auto &change:changes){change(rt.cpu());pending_refusal([&]{job.complete(caller,500);});rt.cpu()=original_cpu;}
    for(unsigned address:{source,pcm,counts,0x09a01000u}){const auto saved=rt.memory().load8(address);rt.memory().store8(address,saved^1);
        pending_refusal([&]{job.complete(caller,500);});rt.memory().store8(address,saved);}
    job.cancel();unchanged();check(!job.pending(),"Cancel retained job");refuses([&]{(void)adapter.position(0);});
    {Job scoped;scoped.prepare(rt,adapter,0,source,input.size(),caller,100,500);}unchanged();refuses([&]{(void)adapter.position(0);});
    job.prepare(rt,adapter,0,source,input.size(),caller,100,500);check(job.serial()>first_serial,"Cancelled lease serial reused");
    job.complete(caller,700);auto completed_cpu=original_cpu;completed_cpu.set_gpr(2,0);
    check(!job.pending()&&rt.memory().bytes()==original_ram&&ff4::ThreadServices::same_context(rt.cpu(),completed_cpu)&&adapter.position(0)==0&&adapter.allocated(1),"SetData completion altered more than track/v0");
    refuses([&]{job.complete(caller,700);});
    // Compare first PCM after staged load to the existing direct-load path.
    psprecomp::Runtime reference;seed(reference,input);Adapter oracle(reference.memory());check(oracle.acquire(0x1000)==0&&oracle.load_complete(reference.memory(),0,source,input.size())==0,"Reference load failed");
    check(adapter.decode_checked(rt.memory(),0,output)==0&&oracle.decode_checked(reference.memory(),0,output)==0,"First staged-load decode failed");
    check(rt.memory().bytes()==reference.memory().bytes()&&adapter.position(0)==oracle.position(0),"Staged load PCM differs from direct load");
    const auto old_position=adapter.position(0);const auto before_replace=rt.memory().bytes();const auto replace_cpu=rt.cpu();
    auto corrupt=input;const auto info=adapter.info(0);
    std::fill(corrupt.begin()+info.data_offset,corrupt.begin()+info.data_offset+info.data_bytes,0xff);
    rt.memory().copy_in(source,corrupt);const auto corrupt_ram=rt.memory().bytes();
    std::cout<<"Testing corrupt SetData replacement; decoder rejection is expected\n"<<std::flush;
    refuses([&]{job.prepare(rt,adapter,0,source,corrupt.size(),caller,100,500);});
    check(!job.pending()&&adapter.position(0)==old_position&&rt.memory().bytes()==corrupt_ram&&ff4::ThreadServices::same_context(rt.cpu(),replace_cpu)&&adapter.acquire(0x1000)==Adapter::no_id,"Decoder failure changed old track/guest state or retained lease");
    rt.memory().copy_in(psprecomp::GuestMemory::kPhysicalBase,before_replace);
    // Malformed replacement must retain the old usable cursor/cache and lease.
    refuses([&]{job.prepare(rt,adapter,0,source,16,caller,100,500);});check(!job.pending()&&adapter.position(0)==old_position&&rt.memory().bytes()==before_replace,"Failed replacement destroyed old data");
    job.prepare(rt,adapter,0,source,input.size(),caller,100,500);check(adapter.position(0)==old_position,"Replacement published early");
    job.cancel();check(adapter.position(0)==old_position,"Cancelled replacement reset cursor");
    job.prepare(rt,adapter,0,source,input.size(),caller,100,500);
    rt.memory().store8(pcm,0x42);rt.cpu().gpr[2]^=1;const auto altered=rt.memory().bytes();const auto altered_cpu=rt.cpu();
    job.cancel();check(rt.memory().bytes()==altered&&ff4::ThreadServices::same_context(rt.cpu(),altered_cpu)&&adapter.position(0)==old_position,"Cancel rolled back external state");
    rt.memory().copy_in(psprecomp::GuestMemory::kPhysicalBase,before_replace);rt.cpu()=replace_cpu;
    job.prepare(rt,adapter,0,source,input.size(),caller,100,500);job.complete(caller,500);check(adapter.position(0)==0&&rt.memory().bytes()==before_replace,"Replacement completion failed to reset track only");
    // A pending decode blocks SetData through the same exclusive registry lease.
    decode.prepare(rt,adapter,0,output,caller,100,500);refuses([&]{job.prepare(rt,adapter,0,source,input.size(),caller,100,500);});check(!job.pending()&&decode.pending(),"SetData stole decode lease");decode.cancel();
    // Publication owns decoded PCM rather than borrowing mutable guest source.
    check(oracle.load_complete(reference.memory(),0,source,input.size())==0,"Oracle reset failed");rt.memory().store8(source,0);
    check(adapter.decode_checked(rt.memory(),0,output)==0&&oracle.decode_checked(reference.memory(),0,output)==0,"Owned load lost source");
    rt.memory().store8(source,input[0]);check(rt.memory().bytes()==reference.memory().bytes(),"Owned staged PCM depends on later source writes");
    psprecomp::Runtime lifetime;seed(lifetime,input);Job retained;
    {auto facade=std::make_unique<Adapter>(lifetime.memory());check(facade->acquire(0x1000)==0,"Lifetime ID failed");retained.prepare(lifetime,*facade,0,source,input.size(),caller,100,500);}
    const auto lifetime_ram=lifetime.memory().bytes();retained.complete(caller,500);check(!retained.pending()&&lifetime.memory().bytes()==lifetime_ram&&lifetime.cpu().gpr[2]==0,"Facade lifetime invalidated pending load");
    std::cout<<"ATRAC staged SetData passed: invisible fresh/replacement load, real PCM, shared decode/load exclusion, exact CPU/RAM guards, cancel/retry and owned lifetime\n";
    std::cout<<"Deadline is a fixture; no SetData binding, normal source loading, PSP latency/shared-ME scheduling or module provider enabled\n";
}catch(const std::exception &e){std::cerr<<"ATRAC SETDATA JOB FAILURE: "<<e.what()<<'\n';return 1;}}
