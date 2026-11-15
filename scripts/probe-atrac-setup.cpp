#include "atrac-idle-setdata.hpp"
#include "kernel-mutex-services.hpp"
#include "psprecomp/elf32.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
namespace psprecomp {void register_generated_functions(Runtime &);}
using Adapter=ff4::AtracBufferInterface;using Driver=ff4::AtracIdleSetData;
constexpr unsigned source=0x09000000,object=0x09910000,mutex=0x09911000,name=0x09912000,ret=0x09ffe000,entry=0x0892a328;
static unsigned returns=0;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::KernelMutexServices locks;Adapter adapter{rt.memory()};
    std::unique_ptr<Driver> driver=std::make_unique<Driver>(threads);
    unsigned id=0,stack=0,cache_calls=0,id_calls=0,load_calls=0;bool dispatch=true,callback=false;
    std::optional<std::uint64_t> delay=700,identity=29;
    std::vector<unsigned> queries;std::vector<std::uint8_t> import_ram;psprecomp::AllegrexContext import_cpu;
    ~Fixture(){driver.reset();} // Keep policy captures/registries alive through cleanup.
    Fixture(const char *path,const std::vector<std::uint8_t> &input){
        auto elf=psprecomp::Elf32Image::from_file(path);const auto reloc=elf.load_and_relocate(rt.memory());const auto module=elf.find_module_info(rt.memory());
        check(module&&!reloc.invalid&&!reloc.unsupported,"ELF relocation failed");psprecomp::register_generated_functions(rt);
        threads.allow_user_workers=true;threads.allow_wait_switches=true;threads.allow_vfpu_threads=true;
        threads.can_handoff=[&]{return dispatch;};threads.has_pending_callbacks=[&](auto){return callback;};threads.bind(rt);threads.bind_start(rt);
        locks.current_thread=[&]{return threads.current_id().value_or(0);};locks.bind(rt);
        rt.register_function(ret,[](auto &r,auto &){++returns;r.stop("Setup probe returned");},"setup_probe_return");
        psprecomp::set_runtime_thread_identity(0,"setup bootstrap");rt.cpu().set_gpr(28,module->gp);
        const std::array<std::uint8_t,12> text{'A','T','R','A','C',' ','s','e','t','u','p',0};rt.memory().copy_in(name,text);
        auto call=[&](unsigned pc,std::initializer_list<unsigned> args){unsigned r=4;for(auto v:args)rt.cpu().set_gpr(r++,v);rt.cpu().set_gpr(29,0x09fff000);rt.cpu().set_gpr(31,ret);rt.run(pc,1000);check(rt.stop_reason()=="Setup probe returned","Thread creation/start failed");};
        call(0x08a2f7d0,{name,entry,0x20,0x4000,0x4000,0});id=rt.cpu().gpr[2];call(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"Worker activation failed");
        rt.cpu()=threads.threads.at(id).context;psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);stack=rt.cpu().gpr[29];
        // Caller-owned lock/source storage is explicit fixture data; all mutex
        // construction and lock/unlock instructions are original native units.
        rt.cpu().set_gpr(4,mutex);rt.cpu().set_gpr(5,name);rt.cpu().set_gpr(6,1);rt.cpu().set_gpr(31,ret);rt.run(0x08931e08,1000);
        check(rt.stop_reason()=="Setup probe returned"&&locks.creates==1&&rt.memory().load32(mutex)==1&&rt.memory().load32(mutex+4)==0x5000,"Native kernel mutex construction failed");
        rt.memory().copy_in(source,input);rt.memory().zero(object,0xe0);rt.memory().store32(object+4,mutex);rt.memory().store32(object+12,source);rt.memory().store32(object+16,input.size());
        for(unsigned r=0;r<32;++r)rt.cpu().set_fpr_bits(r,0x7fc00000+r);
        for(unsigned r=0;r<128;++r)rt.cpu().vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
        rt.cpu().hi=0xabcdef01;rt.cpu().lo=0x23456789;
        threads.virtual_us=100;threads.timer_serial=5;
        rt.register_hle("sceAtrac3plus",0x780f88d1,[&](auto &,auto &c){check(c.gpr[4]==0x1000,"Unreviewed codec fallback");++id_calls;c.set_gpr(2,adapter.acquire(c.gpr[4]));});
        rt.register_hle("sceAtrac3plus",0x0e2a73ab,[&](auto &r,auto &c){
            ++load_calls;check(c.gpr[4]==0&&c.gpr[5]==source&&c.gpr[6]==input.size()&&c.gpr[31]==0x0892a3b8,"Native SetData argument/return ABI differs");
            check(locks.objects.at(0x5000).count==1&&locks.objects.at(0x5000).owner==id&&r.memory().load32(mutex+8)==1,"Native source lock not held at load");
            import_ram=r.memory().bytes();import_cpu=c;driver->request(r,adapter,c.gpr[4],c.gpr[5],c.gpr[6]);
        });
        auto query=[&](unsigned nid,Adapter::Query kind,unsigned count){rt.register_hle("sceAtrac3plus",nid,[&,nid,kind,count](auto &r,auto &c){
            check(c.gpr[4]==0&&locks.objects.at(0x5000).count==1&&locks.objects.at(0x5000).owner==id,"Native query lacks live source lock");
            std::array<unsigned,3> outputs{c.gpr[5],c.gpr[6],c.gpr[7]};queries.push_back(nid);c.set_gpr(2,adapter.query(r.memory(),0,kind,std::span(outputs).first(count)));
        });};
        query(0xeca32a99,Adapter::Query::second_buffer_needed,0);query(0xa2bba8be,Adapter::Query::sound_samples,3);
        query(0x36faabfb,Adapter::Query::next_samples,1);query(0xb3b5d042,Adapter::Query::output_channels,1);query(0x9ae849a7,Adapter::Query::remaining_frames,1);
    }
    void policy(){driver->latency=[&](auto in){check(in.id==0&&in.source==source&&in.length==rt.memory().load32(object+16),"SetData latency inputs differ");return delay;};driver->latency_identity=[&]{return identity;};}
    void cache(){
        // Only this explicit fixture corridor: CPU/AOT/HLE share one coherent
        // RAM array. There are no separate dirty/stale cache copies to flush.
        rt.register_hle("UtilsForUser",0x34b9fa9e,[&](auto &r,auto &c){check(c.gpr[4]==source&&c.gpr[5]==r.memory().load32(object+16)&&r.memory().contains(source,c.gpr[5]),"Cache range outside reviewed source");++cache_calls;});
    }
    void start(){auto &c=rt.cpu();for(unsigned r=16;r<=23;++r)c.set_gpr(r,0x12340000+r);c.set_gpr(4,object);c.set_gpr(29,stack);c.set_gpr(31,ret);rt.run(entry,10000);}
};
static void native_setup(const char *path,const std::vector<std::uint8_t> &input){
    Fixture f(path,input);f.policy();const auto before=f.rt.memory().bytes();const auto initial=f.rt.cpu();const auto old_returns=returns;
    f.start();std::cout<<"Native setup initial boundary: "<<f.rt.stop_reason()<<'\n';
    check(!f.driver->pending()&&f.rt.cpu().pc==0x08a2f748&&f.rt.stop_reason()=="Missing HLE import UtilsForUser::sceKernelDcacheWritebackInvalidateRange"&&f.id_calls==0&&f.locks.objects.at(0x5000).count==1,"Native setup did not expose unbound cache requirement");
    f.cache();f.rt.run(f.rt.cpu().pc,10000);
    check(f.driver->pending()&&f.rt.stop_reason()=="ATRAC exclusive idle SetData pending"&&f.rt.memory().bytes()==f.import_ram&&ff4::ThreadServices::same_context(f.rt.cpu(),f.import_cpu)&&f.threads.virtual_us==100&&f.threads.timer_serial==6&&!f.threads.current_id()&&returns==old_returns,"SetData wait published early state/continuation");
    check(f.rt.memory().load32(object+0xac)==0&&f.rt.memory().load32(object+0x28)==0&&f.adapter.allocated(0),"Native ID publication/setup state differs");
    bool unavailable=false;try{(void)f.adapter.position(0);}catch(const std::runtime_error &){unavailable=true;}check(unavailable,"Staged track visible before completion");
    const auto waiting=f.threads.threads.at(f.id);const auto cpu=f.rt.cpu();
    auto refused=[&]{const auto bytes=f.rt.memory().bytes();const auto current=f.rt.cpu();check(!f.driver->resume()&&f.driver->pending()&&bytes==f.rt.memory().bytes()&&ff4::ThreadServices::same_context(current,f.rt.cpu())&&f.threads.virtual_us==100,"Invalid SetData resume changed state");};
    check(!f.driver->request(f.rt,f.adapter,0,source,input.size())&&f.rt.stop_reason()=="ATRAC exclusive idle SetData pending","Duplicate request damaged pending wait");
    f.callback=true;refused();f.callback=false;f.dispatch=false;refused();f.dispatch=true;f.identity=30;refused();f.identity=29;
    f.identity.reset();refused();check(!f.driver->cancel(),"Missing policy identity allowed cancellation");f.identity=29;
    f.threads.threads.at(f.id).priority++;refused();f.threads.threads.at(f.id)=waiting;f.threads.timer_serial++;refused();f.threads.timer_serial--;
    f.rt.memory().store8(source,input[0]^1);refused();f.rt.memory().store8(source,input[0]);f.rt.cpu().gpr[2]^=1;refused();f.rt.cpu()=cpu;
    check(f.driver->resume()&&f.adapter.position(0)==0&&f.threads.current_id()==f.id&&f.threads.virtual_us==800&&f.locks.objects.at(0x5000).count==1,"SetData resume lost track/time/lock");
    auto resumed=cpu;resumed.set_gpr(2,0);resumed.pc=0x0892a3b8;check(ff4::ThreadServices::same_context(f.rt.cpu(),resumed)&&f.rt.memory().bytes()==f.import_ram,"SetData resume changed extra CPU/RAM");
    f.rt.run(f.rt.cpu().pc,10000);
    auto verify=[&](unsigned state){check(f.rt.stop_reason()=="Setup probe returned"&&f.rt.memory().load32(object+0x28)==state&&f.rt.cpu().gpr[2]==0&&f.rt.cpu().gpr[29]==f.stack&&f.rt.cpu().gpr[31]==ret&&f.rt.cpu().gpr[28]==initial.gpr[28],"Native setup state/epilogue differs");
        for(unsigned r=16;r<=23;++r)check(f.rt.cpu().gpr[r]==0x12340000+r,"Native setup damaged callee-saved register");
        auto ancillary=f.rt.cpu();ancillary.gpr=initial.gpr;ancillary.pc=initial.pc;check(ff4::ThreadServices::same_context(ancillary,initial),"Native setup damaged HI/LO/FPU/VFPU state");
        check(f.locks.objects.at(0x5000).count==0&&f.locks.objects.at(0x5000).owner==0xffffffff&&f.rt.memory().load32(mutex+8)==0,"Native setup did not release real mutex");};
    verify(1);for(unsigned state=2;state<=4;++state){f.start();verify(state);}f.start();verify(0);
    const auto &info=f.adapter.info(0);check(f.rt.memory().load32(object+0xb8)==info.sample_count-1&&f.rt.memory().load32(object+0xbc)==(info.loop?info.loop->start:0xffffffffu)&&f.rt.memory().load32(object+0xc0)==(info.loop?info.loop->end:0xffffffffu)&&f.rt.memory().load32(object+0x24)==4,"Native metadata/state handoff differs");
    check(f.rt.memory().load32(f.stack-32)==f.adapter.next_frames(0)&&f.rt.memory().load32(f.stack-28)==2&&f.rt.memory().load32(f.stack-24)==0xffffffffu,"Native next-sample/channel/remain outputs differ");
    check(f.queries==std::vector<unsigned>{0xeca32a99,0xa2bba8be,0x36faabfb,0xb3b5d042,0x9ae849a7}&&f.id_calls==1&&f.load_calls==1&&f.cache_calls==1&&f.locks.locks==5&&f.locks.unlocks==5&&f.driver->completions==1&&f.threads.virtual_us==800&&returns==old_returns+5,"Native setup call/event counts differ");
    // Exact record/mutex checks plus whole RAM outside the explicit native stack
    // scratch region. Stack residue from original helper calls is not asserted.
    auto expected=before;auto put=[&](unsigned a,unsigned v){for(unsigned i=0;i<4;++i)expected[a-psprecomp::GuestMemory::kPhysicalBase+i]=(v>>(8*i))&255;};
    put(object+0xac,0);put(object+0x24,4);put(object+0xb8,info.sample_count-1);put(object+0xbc,info.loop?info.loop->start:0xffffffffu);put(object+0xc0,info.loop?info.loop->end:0xffffffffu);
    const auto &after=f.rt.memory().bytes();const auto stack_offset=f.stack-128-psprecomp::GuestMemory::kPhysicalBase;std::copy_n(after.begin()+stack_offset,128,expected.begin()+stack_offset);
    check(expected==after,"Native setup modified RAM outside record/stack contract");
    std::cout<<"Native source setup passed: real mutex, explicit coherent-cache corridor, ID acquisition, delayed SetData, five metadata queries and five native returns; 700us is fixture timing\n";
}
static void guards(const char *path,const std::vector<std::uint8_t> &input){
    for(unsigned scenario=0;scenario<23;++scenario){Fixture f(path,input);f.policy();check(f.adapter.acquire(0x1000)==0,"Guard decoder allocation failed");
        f.rt.register_hle("sceAtrac3plus",0x0e2a73ab,[&](auto &r,auto &c){f.driver->request(r,f.adapter,c.gpr[4],c.gpr[5],c.gpr[6]);});
        auto &cpu=f.rt.cpu();cpu.set_gpr(4,0);cpu.set_gpr(5,source);cpu.set_gpr(6,input.size());cpu.set_gpr(31,ret);cpu.pc=0x08a2f5f0;
        switch(scenario){
            case 0:f.driver->latency={};break;case 1:f.driver->latency_identity={};break;
            case 2:f.delay.reset();break;case 3:f.delay=0;break;case 4:f.identity.reset();break;
            case 5:f.threads.virtual_us=UINT64_MAX-10;break;case 6:f.dispatch=false;break;case 7:f.callback=true;break;
            case 8:f.threads.has_pending_callbacks={};break;case 9:f.threads.ready_queue.push_back(f.id);f.threads.ready_id=f.id;break;
            case 10:{auto peer=f.threads.threads.at(f.id);peer.running=false;f.threads.threads.emplace(f.id+1,peer);break;}
            case 11:f.threads.pending_idle_sleep=f.id;break;case 12:f.threads.timer_serial=UINT64_MAX;break;
            case 13:f.threads.allow_wait_switches=false;break;case 14:cpu.set_gpr(29,source);break;
            case 15:f.threads.threads.at(f.id).started=false;break;case 16:cpu.set_gpr(5,0x04000000);break;
            case 17:psprecomp::set_runtime_thread_identity(f.id+1,"wrong SetData owner");break;
            case 18:f.driver->latency=[](auto)->std::optional<std::uint64_t>{throw std::runtime_error("policy failure");};break;
            case 19:f.driver->latency_identity=[]()->std::optional<std::uint64_t>{throw 7;};break;
            case 20:cpu.set_gpr(31,ret+1);break;case 21:cpu.set_gpr(6,16);break;case 22:cpu.set_gpr(4,7);break;
        }
        const auto bytes=f.rt.memory().bytes();const auto initial=cpu;const auto now=f.threads.virtual_us,serial=f.threads.timer_serial;
        f.rt.run(0x08a2f5f0,1000);
        check(!f.driver->pending()&&bytes==f.rt.memory().bytes()&&ff4::ThreadServices::same_context(initial,cpu)&&f.threads.virtual_us==now&&f.threads.timer_serial==serial&&f.threads.threads.at(f.id).running,"Request guard published SetData/CPU/RAM/wait state");
        check(f.adapter.acquire(0x1000)==1,"Rejected request retained exclusive lease");
    }
    {
        Fixture f(path,input);f.policy();f.cache();f.start();check(f.driver->pending(),"Native cancellation fixture failed");
        const auto bytes=f.rt.memory().bytes();const auto cpu=f.rt.cpu();const auto old_returns=returns;
        check(f.driver->cancel()&&!f.driver->pending()&&f.threads.current_id()==f.id&&f.threads.virtual_us==100&&f.threads.timer_serial==6&&f.rt.memory().bytes()==bytes&&ff4::ThreadServices::same_context(cpu,f.rt.cpu())&&f.locks.objects.at(0x5000).count==1,"Native cancellation changed data/time/caller lock");
        f.rt.run(f.rt.cpu().pc,1000);check(f.driver->pending()&&f.threads.timer_serial==7&&f.driver->requests==2,"Canceled native import did not retry");
        check(f.driver->resume(),"Retried SetData did not resume");f.rt.run(f.rt.cpu().pc,1000);
        check(f.rt.stop_reason()=="Setup probe returned"&&f.rt.memory().load32(object+0x28)==1&&f.locks.objects.at(0x5000).count==0&&f.load_calls==2&&f.driver->cancellations==1&&returns==old_returns+1,"Retried native continuation/lock release differs");
    }
    {
        Fixture f(path,input);f.policy();f.cache();f.start();const auto bytes=f.rt.memory().bytes();const auto cpu=f.rt.cpu();check(f.driver->pending(),"Destructor fixture failed");
        f.driver.reset();check(f.threads.current_id()==f.id&&f.threads.virtual_us==100&&bytes==f.rt.memory().bytes()&&ff4::ThreadServices::same_context(cpu,f.rt.cpu())&&f.locks.objects.at(0x5000).count==1&&f.adapter.acquire(0x1000)==1,"Valid destructor lost caller state/lease");
    }
    {
        Fixture f(path,input);f.policy();f.cache();f.start();const auto bytes=f.rt.memory().bytes();const auto cpu=f.rt.cpu();check(f.driver->pending(),"Unresolved destructor fixture failed");
        f.identity.reset();f.driver.reset();check(f.rt.stop_reason()=="ATRAC idle destroyed with unresolved wait metadata"&&!f.threads.current_id()&&f.threads.threads.at(f.id).delay_until==800&&f.threads.virtual_us==100&&bytes==f.rt.memory().bytes()&&ff4::ThreadServices::same_context(cpu,f.rt.cpu())&&f.locks.objects.at(0x5000).count==1&&f.adapter.acquire(0x1000)==1,"Unresolved destructor fabricated thread cleanup or retained lease");
    }
    std::cout<<"SetData wait guards passed: 23 rejected requests, native cancellation/retry, valid cleanup and explicit unresolved destructor halt\n";
}
int main(int argc,char **argv){try{check(argc==3||argc==4,"usage: probe-atrac-setup elf private-sample [--guards]");std::ifstream file(argv[2],std::ios::binary);check(bool(file),"Private source missing");const std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    if(argc==4){check(std::string(argv[3])=="--guards","Unexpected option");guards(argv[1],input);}else native_setup(argv[1],input);
}catch(const std::exception &e){std::cerr<<"ATRAC SETUP FAILURE: "<<e.what()<<'\n';return 1;}}
