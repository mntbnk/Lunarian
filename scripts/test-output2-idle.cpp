#include "output2-idle.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
constexpr unsigned a=0x09000000,b=0x09001000,name=0x09910000,ret=0x09ffe000,output=0x08a2f538;
static unsigned returns=0;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
struct F {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::Output2Channel channel{rt.memory()};
    std::unique_ptr<ff4::Output2Idle> driver=std::make_unique<ff4::Output2Idle>(threads,channel);
    unsigned id=0,stack=0;bool dispatch=true,callback=false;std::optional<std::uint64_t> identity=37;
    std::optional<ff4::Output2Idle::Event> event=ff4::Output2Idle::Event{512,200};
    std::vector<std::int32_t> first,second;
    ~F(){driver.reset();}
    explicit F(const char *path){
        const auto image=psprecomp::Elf32Image::from_file(path);const auto reloc=image.load_and_relocate(rt.memory());const auto module=image.find_module_info(rt.memory());check(module&&!reloc.invalid&&!reloc.unsupported,"ELF relocation failed");
        psprecomp::register_generated_functions(rt);threads.allow_user_workers=true;threads.allow_wait_switches=true;threads.allow_vfpu_threads=true;
        threads.can_handoff=[&]{return dispatch;};threads.has_pending_callbacks=[&](auto){return callback;};
        threads.memory=ff4::UserMemory{0x08804000,0x0a000000};
        check(threads.memory.reserve(0x08804000,0x08c00000-0x08804000,"ELF/BSS corridor")&&threads.memory.reserve(0x09fe0000,0x20000,"root return")&&threads.memory.reserve(a,4096,"PCM A")&&threads.memory.reserve(b,4096,"PCM B")&&threads.memory.reserve(name,256,"thread name"),"Fixture reservations failed");
        threads.bind(rt);threads.bind_start(rt);rt.register_function(ret,[](auto &r,auto &){++returns;r.stop("Output2 idle probe returned");},"output2_idle_return");
        const std::array<std::uint8_t,12> text{'O','u','t','p','u','t','2',' ','i','d','l',0};rt.memory().copy_in(name,text);
        psprecomp::set_runtime_thread_identity(0,"output2 bootstrap");rt.cpu().set_gpr(28,module->gp);
        auto call=[&](unsigned pc,std::initializer_list<unsigned> args){unsigned r=4;for(auto value:args)rt.cpu().set_gpr(r++,value);rt.cpu().set_gpr(29,0x09fff000);rt.cpu().set_gpr(31,ret);rt.run(pc,1000);check(rt.stop_reason()=="Output2 idle probe returned","Modeled thread setup failed");};
        call(0x08a2f7d0,{name,output,0x20,0x4000,0x4000,0});id=rt.cpu().gpr[2];call(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"Worker activation failed");
        rt.cpu()=threads.threads.at(id).context;psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);stack=rt.cpu().gpr[29];
        for(unsigned r=0;r<32;++r)rt.cpu().set_fpr_bits(r,0x7fc00000+r);
        for(unsigned r=0;r<128;++r)rt.cpu().vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
        threads.virtual_us=100;threads.timer_serial=5;rt.cpu().set_gpr(31,ret);
        first.resize(1024);second.resize(1024);for(unsigned i=0;i<1024;++i){first[i]=int(i)-512;second[i]=512-int(i);rt.memory().store16(a+2*i,static_cast<std::uint16_t>(first[i]));rt.memory().store16(b+2*i,static_cast<std::uint16_t>(second[i]));}
        rt.register_hle("sceAudio",0x01562ba3,[&](auto &,auto &cpu){cpu.set_gpr(2,channel.reserve(cpu.gpr[4]));});
        rt.register_hle("sceAudio",0x2d53f36e,[&](auto &runtime,auto &cpu){driver->request(runtime,cpu.gpr[4],cpu.gpr[5]);});
        rt.cpu().set_gpr(4,512);rt.run(0x08a2f530,1000);check(rt.stop_reason()=="Output2 idle probe returned"&&rt.cpu().gpr[2]==0,"Real reserve import failed");
        driver->event_policy=[&](auto view){check(view.wait&&!view.wait->ready&&view.queued>=1,"Event policy queue input differs");return event;};driver->policy_identity=[&]{return identity;};
    }
    void invoke(unsigned address){rt.cpu().set_gpr(4,0x8000);rt.cpu().set_gpr(5,address);rt.cpu().set_gpr(29,stack);rt.cpu().set_gpr(31,ret);rt.cpu().set_gpr(2,0xdeadbeef);rt.run(output,1000);}
    void first_call(){const auto bytes=rt.memory().bytes();const auto before=returns;invoke(a);check(rt.stop_reason()=="Output2 idle probe returned"&&rt.cpu().gpr[2]==512&&!driver->pending()&&channel.view().queued==1&&threads.virtual_us==100&&threads.timer_serial==5&&bytes==rt.memory().bytes()&&returns==before+1,"First output did not return immediately/arm without consumption");}
};
int main(int argc,char **argv){try{
    check(argc==2,"usage: test-output2-idle private-elf");
    for(unsigned scenario=0;scenario<22;++scenario){F f(argv[1]);f.first_call();
        switch(scenario){
            case 0:f.driver->event_policy={};break;case 1:f.driver->policy_identity={};break;case 2:f.identity.reset();break;
            case 3:f.event.reset();break;case 4:f.event=ff4::Output2Idle::Event{512,0};break;
            case 5:f.event=ff4::Output2Idle::Event{511,200};break;case 6:f.threads.virtual_us=UINT64_MAX-10;break;
            case 7:f.dispatch=false;break;case 8:f.callback=true;break;case 9:f.threads.has_pending_callbacks={};break;
            case 10:f.threads.ready_queue.push_back(f.id);f.threads.ready_id=f.id;break;
            case 11:{auto peer=f.threads.threads.at(f.id);peer.running=false;f.threads.threads.emplace(f.id+1,peer);break;}
            case 12:f.threads.pending_idle_sleep=f.id;break;case 13:f.threads.timer_serial=UINT64_MAX;break;
            case 14:f.threads.allow_wait_switches=false;break;case 15:f.threads.threads.at(f.id).started=false;break;
            case 16:psprecomp::set_runtime_thread_identity(f.id+1,"wrong Output2 caller");break;
            case 17:f.driver->event_policy=[](auto)->std::optional<ff4::Output2Idle::Event>{throw std::runtime_error("event failure");};break;
            case 18:f.driver->policy_identity=[]()->std::optional<std::uint64_t>{throw 7;};break;
            case 19:f.rt.cpu().set_gpr(31,ret+1);break;case 20:f.rt.cpu().set_gpr(29,a);break;case 21:f.rt.cpu().set_gpr(5,b+1);break;
        }
        auto &cpu=f.rt.cpu();cpu.pc=output;cpu.set_gpr(4,0x8000);if(scenario!=21)cpu.set_gpr(5,b);cpu.set_gpr(2,0xdeadbeef);
        const auto bytes=f.rt.memory().bytes();const auto initial=cpu;const auto state=f.channel.view();const auto now=f.threads.virtual_us,serial=f.threads.timer_serial;
        f.rt.run(output,1000);check(!f.driver->pending()&&f.channel.view()==state&&bytes==f.rt.memory().bytes()&&ff4::ThreadServices::same_context(cpu,initial)&&f.threads.virtual_us==now&&f.threads.timer_serial==serial&&f.threads.threads.at(f.id).running,"Request guard altered queue/CPU/RAM/wait state");
    }
    {
        F f(argv[1]);f.first_call();f.first[4]=1234;f.rt.memory().store16(a+8,1234); // Legal write after immediate return, before waiting.
        const auto bytes=f.rt.memory().bytes();const auto old_returns=returns;f.invoke(b);const auto cpu=f.rt.cpu(),waiting=f.threads.threads.at(f.id).context;const auto thread=f.threads.threads.at(f.id);const auto state=f.channel.view();
        check(f.driver->pending()&&!f.threads.current_id()&&f.rt.cpu().gpr[2]==0xdeadbeef&&f.threads.virtual_us==100&&f.threads.timer_serial==6&&f.threads.threads.at(f.id).delay_until==300&&f.rt.memory().bytes()==bytes&&returns==old_returns,"Second output did not freeze unpublished result");
        auto refuse=[&]{const auto memory=f.rt.memory().bytes();const auto current=f.rt.cpu();check(!f.driver->resume()&&f.driver->pending()&&f.channel.view()==state&&f.rt.memory().bytes()==memory&&ff4::ThreadServices::same_context(current,f.rt.cpu())&&f.threads.virtual_us==100,"Invalid completion published queue/PCM/CPU/time");};
        check(!f.driver->request(f.rt,0x8000,b)&&f.rt.stop_reason()=="Output2 exclusive completion pending","Duplicate request damaged wait");
        f.callback=true;refuse();f.callback=false;f.dispatch=false;refuse();f.dispatch=true;f.identity=38;refuse();f.identity=37;
        f.identity.reset();refuse();f.identity=37;const auto policy=f.driver->event_policy;f.driver->event_policy={};refuse();f.driver->event_policy=policy;
        f.threads.threads.at(f.id).priority++;refuse();f.threads.threads.at(f.id)=thread;f.threads.timer_serial++;refuse();f.threads.timer_serial--;
        f.rt.cpu().gpr[2]^=1;refuse();f.rt.cpu()=cpu;f.rt.cpu().set_fpr_bits(3,1);refuse();f.rt.cpu()=cpu;
        f.rt.cpu().vfpu[3]=std::bit_cast<float>(std::bit_cast<unsigned>(f.rt.cpu().vfpu[3])^1);refuse();f.rt.cpu()=cpu;
        f.rt.memory().store8(a,f.rt.memory().load8(a)^1);refuse();f.rt.memory().copy_in(psprecomp::GuestMemory::kPhysicalBase,bytes);
        for(auto action:std::array<std::function<void()>,5>{{[&]{f.channel.reserve(512);},[&]{f.channel.release_idle();},[&]{f.channel.submit(0x8000,a,{f.id,1});},[&]{f.channel.consume(512);},[&]{f.channel.take_completion({f.id,1},state.wait->ticket);}}}){
            bool rejected=false;try{action();}catch(const std::runtime_error &){rejected=true;}check(rejected&&f.channel.view()==state,"Pending lease allowed external mutation");
        }
        const auto pcm=f.driver->resume();check(pcm&&*pcm==f.first&&!f.driver->pending()&&f.channel.view().queued==1&&!f.channel.view().wait&&f.threads.current_id()==f.id&&f.threads.virtual_us==300&&f.threads.timer_serial==6,"Real completion/FIFO/sample output differs");
        auto expected=cpu;expected.set_gpr(2,512);expected.pc=ret;check(ff4::ThreadServices::same_context(f.rt.cpu(),expected)&&f.rt.memory().bytes()==bytes&&ff4::ThreadServices::same_context(f.threads.threads.at(f.id).context,expected)&&ff4::ThreadServices::same_context(cpu,waiting),"Completion changed extra CPU/RAM/context");
        f.rt.run(f.rt.cpu().pc,1000);check(returns==old_returns+1,"Saved caller continuation did not execute");
        f.invoke(a);check(f.driver->pending(),"Repeated queue output did not wait");const auto next=f.driver->resume();check(next&&*next==f.second&&f.threads.virtual_us==500&&f.driver->waits==2&&f.driver->completions==2&&f.threads.delays==0,"Repeated event fabricated timing/delay syscall");f.rt.run(f.rt.cpu().pc,1000);
    }
    {
        F f(argv[1]);f.first_call();check(f.channel.consume(128).size()==256,"Partial event fixture failed");f.event=ff4::Output2Idle::Event{384,150};f.invoke(b);const auto pcm=f.driver->resume();check(pcm&&*pcm==std::vector<std::int32_t>(f.first.begin()+256,f.first.end())&&f.threads.virtual_us==250,"Partial descriptor completion did not consume exactly the remainder");f.rt.run(f.rt.cpu().pc,1000);
    }
    {
        F f(argv[1]);f.first_call();f.rt.cpu().set_gpr(4,0x8000);f.rt.cpu().set_gpr(5,0);f.rt.cpu().set_gpr(31,ret);f.rt.run(output,1000);check(f.driver->pending(),"Null drain import did not wait");const auto pcm=f.driver->resume();check(pcm&&*pcm==f.first&&f.rt.cpu().gpr[2]==0&&f.channel.view().queued==0,"Null wait result/consumption differs");f.rt.run(ret,1000);
    }
    {
        F f(argv[1]);check(f.channel.release_idle()==0,"Unreserved fixture failed");const auto state=f.channel.view();f.invoke(a);
        check(f.rt.stop_reason()=="Output2 idle probe returned"&&f.rt.cpu().gpr[2]==ff4::Output2Channel::not_reserved&&f.channel.view()==state&&!f.driver->pending(),"Unreserved import fabricated queue/wait success");
        check(f.channel.reserve(512)==0,"Error fixture reserve failed");f.rt.cpu().set_gpr(4,0x100000);f.rt.cpu().set_gpr(5,a);f.rt.cpu().set_gpr(31,ret);f.rt.run(output,1000);
        check(f.rt.stop_reason()=="Output2 idle probe returned"&&f.rt.cpu().gpr[2]==ff4::Output2Channel::invalid_volume&&f.channel.view().queued==0&&!f.driver->pending(),"Invalid volume import changed queue/wait");
    }
    {
        F f(argv[1]);f.first_call();psprecomp::Runtime other;other.cpu()=f.rt.cpu();const auto state=f.channel.view();const auto cpu=f.rt.cpu();
        check(!f.driver->request(other,0x8000,b)&&!f.driver->pending()&&f.channel.view()==state&&ff4::ThreadServices::same_context(f.rt.cpu(),cpu),"Wrong Runtime stole channel or caller context");
    }
    {
        F f(argv[1]);f.first_call();f.invoke(b);const auto bytes=f.rt.memory().bytes();const auto cpu=f.rt.cpu();const auto state=f.channel.view();f.driver.reset();
        check(f.rt.stop_reason()=="Output2 driver destroyed with unresolved wait"&&!f.threads.current_id()&&f.threads.threads.at(f.id).delay_until==300&&f.channel.view()==state&&f.rt.memory().bytes()==bytes&&ff4::ThreadServices::same_context(cpu,f.rt.cpu()),"Destructor fabricated cancellation/completion");
        check(f.channel.reserve(512)==ff4::Output2Channel::already_reserved,"Destructor retained internal event lease");
    }
    std::cout<<"Output2 exclusive import/event tests passed: first immediate, frozen second wait, exact PCM/CPU/time completion, FIFO reuse, partial/null events, 22 request guards and explicit unresolved destruction\n";
    std::cout<<"200us/150us are fixtures; zero game-body units, no DMA phase/call cost, normal provider, multi-thread output or Windows audio\n";
}catch(const std::exception &e){std::cerr<<"OUTPUT2 IDLE FAILURE: "<<e.what()<<'\n';return 1;}}
