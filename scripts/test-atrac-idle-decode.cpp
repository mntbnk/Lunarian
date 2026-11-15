#include "atrac-idle-decode.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
namespace psprecomp {void register_generated_functions(Runtime &);}
using Adapter=ff4::AtracBufferInterface;using Driver=ff4::AtracIdleDecode;
constexpr unsigned source=0x08840000,pcm=0x09800000,counts=0x09900000,ret=0x09ffe000;
static unsigned continuation_count=0; // Test return callback must be a plain function pointer.
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct F {
    psprecomp::Runtime rt;ff4::ThreadServices threads;Adapter adapter{rt.memory()};std::unique_ptr<Driver> driver=std::make_unique<Driver>(threads);
    unsigned id=0;unsigned &returns=continuation_count;bool dispatch=true,callback=false;std::optional<std::uint64_t> delay=400,identity=17;
    ~F(){driver.reset();} // Policy captures must still be alive during cleanup.
    explicit F(const std::vector<std::uint8_t> &input){
        psprecomp::set_runtime_thread_identity(0,"fixture bootstrap");
        threads.allow_user_workers=true;threads.allow_wait_switches=true;threads.allow_vfpu_threads=true;threads.can_handoff=[&]{return dispatch;};threads.has_pending_callbacks=[&](auto){return callback;};
        threads.bind(rt);threads.bind_start(rt);psprecomp::register_generated_functions(rt);
        rt.register_function(ret,[](auto &runtime,auto &){++continuation_count;runtime.stop("Idle probe returned");},"probe_return");
        const std::array<std::uint8_t,14> name{'A','T','R','A','C',' ','f','i','x','t','u','r','e',0};rt.memory().copy_in(0x08820000,name);
        auto call=[&](unsigned entry,std::initializer_list<unsigned> args){unsigned i=4;for(auto arg:args)rt.cpu().set_gpr(i++,arg);rt.cpu().set_gpr(29,0x09fff000);rt.cpu().set_gpr(31,ret);rt.run(entry,1000);if(rt.stop_reason()!="Idle probe returned")throw std::runtime_error("Modeled thread import failed: "+rt.stop_reason());};
        call(0x08a2f7d0,{0x08820000,0x08810000,0x20,0x4000,0x4000,0});id=rt.cpu().gpr[2];check(threads.threads.contains(id),"Modeled CreateThread did not allocate ID");
        call(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"Modeled thread activation failed");
        rt.cpu()=threads.threads.at(id).context;psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);
        auto &cpu=rt.cpu();for(unsigned i=0;i<32;++i)cpu.set_fpr_bits(i,0x7fc00000+i);
        for(unsigned i=0;i<128;++i)cpu.vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
        cpu.pc=0x08a2f608;cpu.set_gpr(2,0xdeadbeef);cpu.set_gpr(4,0);cpu.set_gpr(5,pcm);cpu.set_gpr(6,counts);cpu.set_gpr(7,counts+4);cpu.set_gpr(8,counts+8);cpu.set_gpr(31,ret);
        threads.threads.at(id).context=cpu;threads.virtual_us=100;threads.timer_serial=5;
        rt.memory().copy_in(source,input);check(adapter.acquire(0x1000)==0&&adapter.load_complete(rt.memory(),0,source,input.size())==0,"Private track preload failed");
        rt.register_hle("sceAtrac3plus",0x6a8c3cd5,[&](auto &runtime,auto &ctx){driver->request(runtime,adapter,ctx.gpr[4],Adapter::output_arguments(ctx));});
    }
    void policy(){driver->latency=[&](auto info){check(info.id==0&&info.channels==2&&info.next_samples<=2048&&info.block_align>0,"Latency input wrong");return delay;};driver->latency_identity=[&]{return identity;};}
    void request(){rt.run(0x08a2f608,1000);}
};
int main(int argc,char **argv){try{
    check(argc==2||argc==3,"usage: test-atrac-idle-decode private-sample [--guards]");const bool guards=argc==3&&std::string(argv[2])=="--guards";
    std::ifstream file(argv[1],std::ios::binary);check(bool(file),"Private input missing");const std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    if(guards)for(unsigned scenario=0;scenario<21;++scenario){F f(input);f.policy();
        switch(scenario){
            case 0:f.driver->latency={};break;
            case 1:f.driver->latency_identity={};break;
            case 2:f.delay.reset();break;
            case 3:f.delay=0;break;
            case 4:f.identity.reset();break;
            case 5:f.threads.virtual_us=UINT64_MAX-10;break;
            case 6:f.dispatch=false;break;
            case 7:f.callback=true;break;
            case 8:f.threads.has_pending_callbacks={};break;
            case 9:f.threads.ready_queue.push_back(f.id);f.threads.ready_id=f.id;break;
            case 10:{auto peer=f.threads.threads.at(f.id);peer.running=false;f.threads.threads.emplace(f.id+1,peer);break;}
            case 11:f.threads.pending_idle_sleep=f.id;break;
            case 12:f.threads.timer_serial=UINT64_MAX;break;
            case 13:f.threads.allow_wait_switches=false;break;
            case 14:f.rt.cpu().set_gpr(29,pcm);break;
            case 15:f.threads.threads.at(f.id).started=false;break;
            case 16:f.rt.cpu().set_gpr(5,pcm+1);break;
            case 17:psprecomp::set_runtime_thread_identity(f.id+1,"wrong owner");break;
            case 18:f.driver->latency=[](auto)->std::optional<std::uint64_t>{throw std::runtime_error("policy failure");};break;
            case 19:f.driver->latency_identity=[]()->std::optional<std::uint64_t>{throw 7;};break;
            case 20:f.rt.cpu().set_gpr(31,ret+1);break;
        }
        const auto before=f.rt.memory().bytes();auto cpu=f.rt.cpu();cpu.pc=0x08a2f608;const auto now=f.threads.virtual_us,serial=f.threads.timer_serial;f.request();
        check(!f.driver->pending()&&f.rt.memory().bytes()==before&&ff4::ThreadServices::same_context(f.rt.cpu(),cpu)&&f.adapter.position(0)==0&&f.threads.virtual_us==now&&f.threads.timer_serial==serial&&f.threads.threads.at(f.id).running,"Request refusal changed RAM/CPU/playback/time/wait state");
    }
    {
        F f(input);f.policy();const auto before=f.rt.memory().bytes();const auto cpu=f.rt.cpu();const auto old_returns=f.returns;f.request();
        check(f.driver->pending()&&f.rt.stop_reason()=="ATRAC exclusive idle decode pending"&&!f.threads.current_id()&&f.threads.threads.at(f.id).delay_until==500&&f.threads.virtual_us==100&&f.threads.timer_serial==6&&f.rt.memory().bytes()==before&&f.adapter.position(0)==0&&f.returns==old_returns,"Import request published early output or ran caller continuation");
        const auto waiting=f.threads.threads.at(f.id);
        check(!f.driver->request(f.rt,f.adapter,0,Adapter::output_arguments(f.rt.cpu()))&&f.rt.stop_reason()=="ATRAC exclusive idle decode pending"&&f.driver->pending()&&f.driver->requests==1,"Duplicate host request damaged pending event");
        psprecomp::GuestMemory oracle_ram(f.rt.memory().size());oracle_ram.copy_in(psprecomp::GuestMemory::kPhysicalBase,before);Adapter oracle(oracle_ram);
        check(oracle.acquire(0x1000)==0&&oracle.load_complete(oracle_ram,0,source,input.size())==0&&oracle.decode_checked(oracle_ram,0,Adapter::output_arguments(cpu))==0,"Idle output oracle failed");
        auto refuse=[&]{const auto bytes=f.rt.memory().bytes();const auto current=f.rt.cpu();check(!f.driver->resume()&&f.driver->pending()&&f.rt.memory().bytes()==bytes&&ff4::ThreadServices::same_context(f.rt.cpu(),current)&&f.adapter.position(0)==0&&f.threads.virtual_us==100,"Invalid resume published state");};
        f.callback=true;refuse();f.callback=false;f.dispatch=false;refuse();f.dispatch=true;
        f.threads.threads.at(f.id).priority++;refuse();f.threads.threads.at(f.id)=waiting;
        f.threads.threads.at(f.id).context.set_fpr_bits(3,0x7fc09999);refuse();f.threads.threads.at(f.id)=waiting;
        f.threads.timer_serial++;refuse();f.threads.timer_serial--;
        f.threads.virtual_us++;check(!f.driver->resume(),"Changed clock accepted");f.threads.virtual_us--;
        f.identity=18;refuse();check(!f.driver->cancel(),"Changed policy canceled someone else's wait");f.identity=17;
        auto saved_policy=f.driver->latency;f.driver->latency={};refuse();f.driver->latency=saved_policy;
        auto saved_identity=f.driver->latency_identity;f.driver->latency_identity={};refuse();f.driver->latency_identity=saved_identity;
        f.driver->latency_identity=[]()->std::optional<std::uint64_t>{throw std::runtime_error("changed policy");};refuse();f.driver->latency_identity=saved_identity;
        f.rt.cpu().gpr[8]^=4;refuse();f.rt.cpu()=cpu;
        const auto old=f.rt.memory().load8(source);f.rt.memory().store8(source,old^1);refuse();f.rt.memory().store8(source,old);
        f.threads.ready_queue.push_back(f.id);refuse();f.threads.ready_queue.clear();
        check(f.driver->resume()&&!f.driver->pending()&&f.threads.current_id()==f.id&&f.threads.virtual_us==500&&f.threads.idle_resumes==1&&f.driver->completions==1&&!f.threads.delays&&!f.threads.expired_delays,"Wait expiry did not restore running thread/event time");
        auto expected_cpu=cpu;expected_cpu.set_gpr(2,0);expected_cpu.pc=ret;
        check(ff4::ThreadServices::same_context(f.rt.cpu(),expected_cpu)&&ff4::ThreadServices::same_context(f.rt.cpu(),f.threads.threads.at(f.id).context)&&f.rt.memory().bytes()==oracle_ram.bytes()&&f.adapter.position(0)==oracle.position(0)&&f.rt.memory().load32(counts)>0&&!f.threads.threads.at(f.id).delay_until&&f.threads.threads.at(f.id).timer_order==0,"Resume did not publish exact PCM/cursor and checked continuation");
        check(!f.driver->resume(),"Completion repeated");f.rt.run(f.rt.cpu().pc,1000);check(f.returns==old_returns+1&&f.rt.stop_reason()=="Idle probe returned","Explicit continuation dispatch failed");
    }
    {
        F f(input);f.policy();const auto before=f.rt.memory().bytes();const auto cpu=f.rt.cpu();f.request();check(f.driver->pending()&&f.driver->cancel()&&!f.driver->pending()&&f.threads.current_id()==f.id&&f.threads.virtual_us==100&&f.threads.timer_serial==6&&f.rt.memory().bytes()==before&&ff4::ThreadServices::same_context(f.rt.cpu(),cpu)&&f.adapter.position(0)==0,"Cancel changed output/result/time or failed to restore thread");
        f.request();check(f.driver->pending(),"Canceled call could not retry");f.driver.reset();check(f.threads.current_id()==f.id&&!f.threads.threads.at(f.id).delay_until&&f.adapter.position(0)==0,"Unchanged destructor failed cancellation");
    }
    if(guards){
        {
            F f(input);f.policy();while(f.adapter.next_frames(0))check(f.adapter.decode_checked(f.rt.memory(),0,Adapter::output_arguments(f.rt.cpu()))==0,"EOF setup decode failed");
            f.rt.memory().store32(counts+8,0x12345678);const auto before=f.rt.memory().bytes();const auto cpu=f.rt.cpu();f.request();
            check(f.driver->pending()&&f.rt.memory().bytes()==before&&ff4::ThreadServices::same_context(f.rt.cpu(),cpu),"EOF import published before wait expired");
            auto expected=before;for(unsigned b=0;b<4;++b){expected[counts-psprecomp::GuestMemory::kPhysicalBase+b]=0;expected[counts+4-psprecomp::GuestMemory::kPhysicalBase+b]=b==0?1:0;}
            auto context=cpu;context.set_gpr(2,Adapter::all_decoded);context.pc=ret;
            check(f.driver->resume()&&f.rt.memory().bytes()==expected&&ff4::ThreadServices::same_context(f.rt.cpu(),context)&&f.threads.virtual_us==500,"EOF wait/resume result or write set wrong");
        }
        F f(input);f.policy();f.request();check(f.driver->pending(),"Stale-identity fixture failed");psprecomp::set_runtime_thread_identity(f.id+1,"external switch");
        check(!f.driver->resume()&&!f.driver->cancel(),"Stale identity resumed/canceled wait");f.driver.reset();
        check(f.rt.stop_reason()=="ATRAC idle destroyed with unresolved wait metadata"&&f.threads.threads.at(f.id).delay_until.has_value(),"Unresolved destructor hid waiting-state failure");
    }
    std::cout<<"ATRAC idle import tests passed: modeled Create/Start stack, frozen preparation, policy/context guards, real PCM at event expiry, saved caller return, cancellation/retry and explicit continuation\n";
    std::cout<<"Zero game-body units; import trampolines and 400us policy are diagnostic. No normal provider, PSP timing, shared ME or multi-thread playback claimed\n";
}catch(const std::exception &e){std::cerr<<"ATRAC IDLE DECODE FAILURE: "<<e.what()<<'\n';return 1;}}
