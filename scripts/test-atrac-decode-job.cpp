#include "atrac-decode-job.hpp"
#include "thread-services.hpp"
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
using Adapter=ff4::AtracBufferInterface;using Job=ff4::AtracDecodeJob;
constexpr unsigned source=0x08840000,pcm=0x09800000,counts=0x09900000;
constexpr Adapter::Outputs output{pcm,counts,counts+4,counts+8};
constexpr Job::Caller caller{0x100,7,true,false};
static void seed(psprecomp::Runtime &rt,const std::vector<std::uint8_t> &input){
    rt.memory().copy_in(source,input);rt.memory().store32(counts,0xaaaa5555);rt.memory().store32(counts+4,0xbbbb6666);rt.memory().store32(counts+8,0xcccc7777);
    auto &cpu=rt.cpu();for(unsigned r=1;r<32;++r){cpu.set_gpr(r,0x12340000+r);cpu.set_fpr_bits(r,0x7fc00000+r);}
    for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
    cpu.pc=0x08a2f608;cpu.hi=0xabcdef01;cpu.lo=0x23456789;
    cpu.set_gpr(4,0);cpu.set_gpr(5,pcm);cpu.set_gpr(6,counts);cpu.set_gpr(7,counts+4);cpu.set_gpr(8,counts+8);cpu.set_gpr(29,0x09fff000);
}
int main(int argc,char **argv){try{
    check(argc==2,"Supply a private ATRAC3+ sample");std::ifstream file(argv[1],std::ios::binary);check(bool(file),"Private sample missing");
    const std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    psprecomp::Runtime rt;seed(rt,input);Adapter adapter(rt.memory());
    check(adapter.acquire(0x1000)==0&&adapter.acquire(0x1000)==1&&adapter.load_complete(rt.memory(),0,source,input.size())==0,"Job fixture setup failed");
    psprecomp::Runtime expected;seed(expected,input);Adapter oracle(expected.memory());check(oracle.acquire(0x1000)==0&&oracle.load_complete(expected.memory(),0,source,input.size())==0,"Oracle setup failed");
    const auto original_cpu=rt.cpu();const auto original_ram=rt.memory().bytes();
    Job job;
    auto unchanged=[&]{check(rt.memory().bytes()==original_ram&&ff4::ThreadServices::same_context(rt.cpu(),original_cpu)&&adapter.position(0)==0,"Prepare/cancel changed CPU/RAM/cursor");};
    auto refuse_prepare=[&](auto action){bool refused=false;try{action();}catch(const std::runtime_error &){refused=true;}
        check(refused&&!job.pending(),"Invalid prepare accepted/published job");unchanged();check(adapter.acquire(0x1000)==Adapter::no_id,"Failed prepare retained lease");};
    for(auto wrong:std::array<Job::Caller,5>{{{0,7,true,false},{0x80000000,7,true,false},{0x100,0,true,false},{0x100,7,false,false},{0x100,7,true,true}}})
        refuse_prepare([&]{job.prepare(rt,adapter,0,output,wrong,100,500);});
    refuse_prepare([&]{job.prepare(rt,adapter,0,output,caller,500,500);});
    refuse_prepare([&]{job.prepare(rt,adapter,7,output,caller,100,500);});
    refuse_prepare([&]{job.prepare(rt,adapter,1,output,caller,100,500);});
    refuse_prepare([&]{job.prepare(rt,adapter,0,{pcm+1,counts,counts+4,counts+8},caller,100,500);});
    refuse_prepare([&]{job.prepare(rt,adapter,0,{pcm,pcm|0x40000000,counts+4,counts+8},caller,100,500);});
    psprecomp::Runtime other;
    refuse_prepare([&]{job.prepare(other,adapter,0,output,caller,100,500);});
    job.prepare(rt,adapter,0,output,caller,100,500);check(job.pending()&&job.serial()==1,"Valid prepare absent/failed prepare spent serial");unchanged();const auto first_serial=job.serial();
    auto refuses_pending=[&](auto action){const auto before=rt.memory().bytes();const auto cpu=rt.cpu();bool refused=false;
        try{action();}catch(const std::runtime_error &){refused=true;}
        check(refused&&job.pending()&&job.serial()==first_serial&&rt.memory().bytes()==before&&ff4::ThreadServices::same_context(rt.cpu(),cpu)&&adapter.position(0)==0,"Pending refusal mutated job/caller/RAM");};
    const std::array<unsigned,1> query{counts};
    refuses_pending([&]{adapter.acquire(0x1000);});refuses_pending([&]{adapter.release(0);});
    refuses_pending([&]{adapter.release(1);});refuses_pending([&]{adapter.set_loops(0,0);});
    refuses_pending([&]{adapter.query(rt.memory(),0,Adapter::Query::next_samples,query);});
    refuses_pending([&]{adapter.query(rt.memory(),1,Adapter::Query::next_samples,query);});
    refuses_pending([&]{adapter.load_complete(rt.memory(),0,source,input.size());});
    refuses_pending([&]{adapter.decode_checked(rt.memory(),0,output);});
    refuses_pending([&]{job.prepare(rt,adapter,0,output,caller,100,500);});
    Job competing;refuses_pending([&]{competing.prepare(rt,adapter,0,output,caller,100,500);});check(!competing.pending(),"Competing job acquired lease");
    refuses_pending([&]{job.complete(caller,499);});
    for(auto wrong:std::array<Job::Caller,4>{{{0x101,7,true,false},{0x100,8,true,false},{0x100,7,false,false},{0x100,7,true,true}}})
        refuses_pending([&]{job.complete(wrong,500);});
    const std::array<std::function<void(psprecomp::AllegrexContext &)>,10> mutate{{
        [](auto &c){c.gpr[2]^=1;},[](auto &c){c.pc^=4;},[](auto &c){c.hi^=1;},[](auto &c){c.lo^=1;},
        [](auto &c){c.set_fpr_bits(3,c.fpr_bits(3)^1);},[](auto &c){c.vfpu[4]=std::bit_cast<float>(std::bit_cast<unsigned>(c.vfpu[4])^1);},
        [](auto &c){c.fcr31^=1;},[](auto &c){c.vfpu_ctrl[0]^=1;},[](auto &c){c.gpr[8]^=4;},[](auto &c){c.gpr[29]^=16;}
    }};
    for(const auto &change:mutate){change(rt.cpu());refuses_pending([&]{job.complete(caller,500);});rt.cpu()=original_cpu;}
    for(unsigned address:{source,pcm,counts,0x09a01000u}){const auto saved=rt.memory().load8(address);rt.memory().store8(address,saved^1);
        refuses_pending([&]{job.complete(caller,500);});rt.memory().store8(address,saved);}
    job.cancel();check(!job.pending(),"Cancellation kept job");unchanged();
    // Cancel does not undo someone else's changed memory/CPU.
    job.prepare(rt,adapter,0,output,caller,100,500);check(job.serial()>first_serial,"Cancelled lease token reused");
    rt.memory().store8(pcm,0x42);rt.cpu().gpr[2]^=1;auto changed=rt.memory().bytes();const auto changed_cpu=rt.cpu();
    job.cancel();check(rt.memory().bytes()==changed&&ff4::ThreadServices::same_context(rt.cpu(),changed_cpu)&&adapter.position(0)==0,"Cancel overwrote external RAM/CPU");
    rt.memory().store8(pcm,original_ram[pcm-psprecomp::GuestMemory::kPhysicalBase]);rt.cpu()=original_cpu;
    {Job scoped;scoped.prepare(rt,adapter,0,output,caller,100,500);}unchanged();
    job.prepare(rt,adapter,0,output,caller,100,500);unchanged();
    check(oracle.decode_checked(expected.memory(),0,output)==0,"Oracle first transfer failed");job.complete(caller,500);
    auto completed_cpu=original_cpu;completed_cpu.set_gpr(2,0);
    check(!job.pending()&&rt.memory().bytes()==expected.memory().bytes()&&ff4::ThreadServices::same_context(rt.cpu(),completed_cpu)&&adapter.position(0)==oracle.position(0)&&adapter.allocated(1),"Completion differs from exact direct transfer/v0-only boundary");
    bool refused=false;try{job.complete(caller,500);}catch(const std::runtime_error &){refused=true;}check(refused&&!job.pending(),"Double completion accepted");
    // Both direct cursors advance to EOF so a staged error can be compared.
    while(true){const auto result=adapter.decode_checked(rt.memory(),0,output),reference=oracle.decode_checked(expected.memory(),0,output);check(result==reference,"EOF walk result mismatch");if(result==Adapter::all_decoded)break;}
    rt.memory().store32(counts+8,0x11223344);expected.memory().store32(counts+8,0x11223344);
    rt.cpu().set_gpr(2,0x12345678);const auto eof_cpu=rt.cpu();const auto eof_ram=rt.memory().bytes();const auto eof_position=adapter.position(0);
    job.prepare(rt,adapter,0,output,caller,100,500);check(rt.memory().bytes()==eof_ram&&ff4::ThreadServices::same_context(rt.cpu(),eof_cpu)&&adapter.position(0)==eof_position,"EOF preparation published error outputs");
    check(oracle.decode_checked(expected.memory(),0,output)==Adapter::all_decoded,"EOF oracle failed");job.complete(caller,700);
    auto eof_expected=eof_cpu;eof_expected.set_gpr(2,Adapter::all_decoded);
    check(rt.memory().bytes()==expected.memory().bytes()&&ff4::ThreadServices::same_context(rt.cpu(),eof_expected)&&rt.memory().load32(counts+8)==0x11223344,"EOF staged write set/result wrong");
    // Shared slot/cache ownership survives destruction of the adapter facade.
    psprecomp::Runtime lifetime;seed(lifetime,input);Job retained;
    {auto temporary=std::make_unique<Adapter>(lifetime.memory());check(temporary->acquire(0x1000)==0&&temporary->load_complete(lifetime.memory(),0,source,input.size())==0,"Lifetime fixture failed");retained.prepare(lifetime,*temporary,0,output,caller,100,500);}
    retained.complete(caller,500);check(lifetime.memory().load32(counts)>0&&!retained.pending(),"Facade destruction lost pending owned state");
    std::cout<<"ATRAC staged decode passed: invisible prepare, exclusive lease, exact successful/EOF completion, early/stale/changed-state refusal, cancel/destructor/retry and facade lifetime\n";
    std::cout<<"Deadline 500 is a fixture; no HLE binding, PSP latency/ME scheduler, thread resume or normal module provider enabled\n";
}catch(const std::exception &e){std::cerr<<"ATRAC DECODE JOB FAILURE: "<<e.what()<<'\n';return 1;}}
