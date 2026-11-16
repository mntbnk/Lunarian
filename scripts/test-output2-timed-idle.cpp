#include "output2-timed-idle.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
constexpr unsigned a=0x09000000,b=0x09001000,name=0x09910000,ret=0x09ffe000,output=0x08a2f538;
static unsigned returns=0;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
struct F {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::Output2Timeline timeline{rt.memory()};
    std::unique_ptr<ff4::Output2TimedIdle> driver=std::make_unique<ff4::Output2TimedIdle>(threads,timeline);
    unsigned id=0,stack=0;bool dispatch=true,callback=false;std::vector<std::int32_t> first,second;
    ~F(){driver.reset();}
    explicit F(const char *path){
        const auto image=psprecomp::Elf32Image::from_file(path);const auto reloc=image.load_and_relocate(rt.memory());const auto module=image.find_module_info(rt.memory());check(module&&!reloc.invalid&&!reloc.unsupported,"ELF relocation failed");
        psprecomp::register_generated_functions(rt);threads.allow_user_workers=true;threads.allow_wait_switches=true;threads.allow_vfpu_threads=true;
        threads.can_handoff=[&]{return dispatch;};threads.has_pending_callbacks=[&](auto){return callback;};threads.memory=ff4::UserMemory{0x08804000,0x0a000000};
        check(threads.memory.reserve(0x08804000,0x08c00000-0x08804000,"ELF/BSS corridor")&&threads.memory.reserve(0x09fe0000,0x20000,"root return")&&threads.memory.reserve(a,4096,"PCM A")&&threads.memory.reserve(b,4096,"PCM B")&&threads.memory.reserve(name,256,"name"),"Fixture reservations failed");
        threads.bind(rt);threads.bind_start(rt);rt.register_function(ret,[](auto &r,auto &){++returns;r.stop("Timed output probe returned");},"timed_output_return");
        const std::array<std::uint8_t,13> text{'T','i','m','e','d',' ','o','u','t','p','u','t',0};rt.memory().copy_in(name,text);
        psprecomp::set_runtime_thread_identity(0,"timed output bootstrap");rt.cpu().set_gpr(28,module->gp);
        auto call=[&](unsigned pc,std::initializer_list<unsigned> args){unsigned r=4;for(auto value:args)rt.cpu().set_gpr(r++,value);rt.cpu().set_gpr(29,0x09fff000);rt.cpu().set_gpr(31,ret);rt.run(pc,1000);check(rt.stop_reason()=="Timed output probe returned","Modeled thread setup failed");};
        call(0x08a2f7d0,{name,output,0x20,0x4000,0x4000,0});id=rt.cpu().gpr[2];call(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"Worker activation failed");rt.cpu()=threads.threads.at(id).context;psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);stack=rt.cpu().gpr[29];
        for(unsigned r=0;r<32;++r)rt.cpu().set_fpr_bits(r,0x7fc00000+r);
        for(unsigned r=0;r<128;++r)rt.cpu().vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
        first.resize(1024);second.resize(1024);for(unsigned i=0;i<1024;++i){first[i]=int(i)-512;second[i]=512-int(i);rt.memory().store16(a+i*2,static_cast<std::uint16_t>(first[i]));rt.memory().store16(b+i*2,static_cast<std::uint16_t>(second[i]));}
        rt.cpu().set_gpr(31,ret);threads.virtual_us=100;threads.timer_serial=5;
        rt.register_hle("sceAudio",0x01562ba3,[&](auto &,auto &cpu){cpu.set_gpr(2,timeline.reserve(cpu.gpr[4]));});rt.cpu().set_gpr(4,512);rt.run(0x08a2f530,1000);check(rt.stop_reason()=="Timed output probe returned"&&rt.cpu().gpr[2]==0,"Reserve import failed");
        rt.register_hle("sceAudio",0x2d53f36e,[&](auto &runtime,auto &cpu){driver->request(runtime,cpu.gpr[4],cpu.gpr[5]);});
    }
    void invoke(unsigned address){auto &cpu=rt.cpu();cpu.set_gpr(4,0x8000);cpu.set_gpr(5,address);cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);cpu.set_gpr(2,0xdeadbeef);rt.run(output,1000);}
    void start(){const auto memory=rt.memory().bytes();invoke(a);check(rt.stop_reason()=="Timed output probe returned"&&!driver->pending()&&rt.cpu().gpr[2]==512&&timeline.next()->deadline==1552&&threads.virtual_us==100&&memory==rt.memory().bytes(),"First output failed to arm without consumption");}
};
int main(int argc,char **argv){try{
    check(argc==2,"usage: test-output2-timed-idle private-elf");
    for(unsigned scenario=0;scenario<18;++scenario){F f(argv[1]);f.start();
        switch(scenario){
            case 0:f.dispatch=false;break;case 1:f.callback=true;break;case 2:f.threads.has_pending_callbacks={};break;
            case 3:f.threads.ready_queue.push_back(f.id);f.threads.ready_id=f.id;break;
            case 4:{auto peer=f.threads.threads.at(f.id);peer.running=false;f.threads.threads.emplace(f.id+1,peer);break;}
            case 5:f.threads.pending_idle_sleep=f.id;break;case 6:f.threads.timer_serial=UINT64_MAX;break;case 7:f.threads.allow_wait_switches=false;break;
            case 8:f.threads.threads.at(f.id).started=false;break;case 9:f.rt.cpu().set_gpr(29,a);break;case 10:f.rt.cpu().set_gpr(31,ret+1);break;
            case 11:psprecomp::set_runtime_thread_identity(f.id+1,"wrong timed caller");break;case 12:f.rt.cpu().set_gpr(5,b+1);break;
            case 13:f.threads.virtual_us=1552;break;case 14:f.threads.virtual_us=99;break;case 15:f.threads.threads.at(f.id).vblank_wait=true;break;
            case 16:f.threads.threads.at(f.id).running=false;break;case 17:f.threads.can_handoff=[]()->bool{throw 7;};break;
        }
        auto &cpu=f.rt.cpu();cpu.pc=output;cpu.set_gpr(4,0x8000);cpu.set_gpr(2,0xdeadbeef);if(scenario!=12)cpu.set_gpr(5,b);
        const auto memory=f.rt.memory().bytes();const auto initial=cpu;const auto view=f.timeline.view();const auto event=f.timeline.next();const auto now=f.threads.virtual_us,serial=f.threads.timer_serial;
        f.rt.run(output,1000);check(!f.driver->pending()&&memory==f.rt.memory().bytes()&&ff4::ThreadServices::same_context(cpu,initial)&&f.timeline.view()==view&&f.timeline.next()==event&&f.threads.virtual_us==now&&f.threads.timer_serial==serial,"Rejected output published state");
    }
    {
        F f(argv[1]);f.start();const auto cpu_before=f.rt.cpu();const auto memory_before=f.rt.memory().bytes();const auto first_event=*f.timeline.next();
        check(!f.driver->service_running(f.rt,first_event),"Early running event consumed samples");f.threads.virtual_us=first_event.deadline;
        auto first=f.driver->service_running(f.rt,first_event);check(first&&first->samples==std::vector<std::int32_t>(f.first.begin(),f.first.begin()+128)&&ff4::ThreadServices::same_context(f.rt.cpu(),cpu_before)&&f.rt.memory().bytes()==memory_before&&f.threads.current_id()==f.id&&f.threads.timer_serial==5,"Running event changed CPU/RAM/owner");
        auto rendered=first->samples;f.first[128]=1234;f.rt.memory().store16(a+256,1234);f.threads.virtual_us=2000;const auto old_returns=returns;f.invoke(b);
        check(f.driver->pending()&&!f.threads.current_id()&&f.threads.threads.at(f.id).delay_until==11710&&f.timeline.next()->index==2&&f.rt.cpu().gpr[2]==0xdeadbeef&&returns==old_returns,"Wait lost original anchor or published result");
        const auto memory=f.rt.memory().bytes();const auto cpu=f.rt.cpu();const auto thread=f.threads.threads.at(f.id);const auto view=f.timeline.view();const auto event=*f.timeline.next();
        auto refuse=[&](auto token){const auto current=f.rt.cpu();const auto bytes=f.rt.memory().bytes();check(!f.driver->step(token)&&f.driver->pending()&&f.timeline.view()==view&&f.timeline.next()==event&&ff4::ThreadServices::same_context(f.rt.cpu(),current)&&f.rt.memory().bytes()==bytes&&f.threads.virtual_us==2000,"Invalid block committed queue/CPU/RAM/time");};
        auto stale=event;stale.epoch++;refuse(stale);f.callback=true;refuse(event);f.callback=false;f.dispatch=false;refuse(event);f.dispatch=true;
        f.threads.threads.at(f.id).priority++;refuse(event);f.threads.threads.at(f.id)=thread;f.threads.timer_serial++;refuse(event);f.threads.timer_serial--;
        f.rt.cpu().gpr[2]^=1;refuse(event);f.rt.cpu()=cpu;f.rt.cpu().vfpu[3]=std::bit_cast<float>(std::bit_cast<unsigned>(f.rt.cpu().vfpu[3])^1);refuse(event);f.rt.cpu()=cpu;
        f.rt.memory().store8(a,f.rt.memory().load8(a)^1);refuse(event);f.rt.memory().copy_in(psprecomp::GuestMemory::kPhysicalBase,memory);
        bool leased=false;try{f.timeline.tick(event,event.deadline);}catch(const std::runtime_error &){leased=true;}check(leased&&!f.driver->service_running(f.rt,event)&&!f.driver->request(f.rt,0x8000,b)&&f.rt.stop_reason()=="Output2 timed completion pending","Wait lease/reentry was bypassed");
        for(unsigned index=2;index<=8;++index){auto step=f.driver->step(*f.timeline.next());check(step&&step->block.event.index==index&&step->resumed==(index==8)&&f.rt.memory().bytes()==memory,"Block step changed event/boundary/RAM");rendered.insert(rendered.end(),step->block.samples.begin(),step->block.samples.end());if(index<8)check(f.rt.cpu().gpr[2]==0xdeadbeef&&!f.threads.current_id(),"Caller resumed before descriptor completion");}
        auto expected=cpu;expected.set_gpr(2,512);expected.pc=ret;check(rendered==f.first&&ff4::ThreadServices::same_context(f.rt.cpu(),expected)&&f.threads.current_id()==f.id&&f.threads.virtual_us==11710&&f.timeline.next()->index==9&&f.timeline.view().queued==1&&f.driver->blocks==8&&f.driver->completions==1,"First clocked completion differs");
        f.rt.run(ret,1000);check(returns==old_returns+1,"Saved caller continuation not executed");
        // Simulated CPU accounting advances time. Service all overdue blocks at
        // stopped native boundaries; each retains its scheduled event timestamp.
        f.threads.virtual_us=20000;std::vector<std::int32_t> second;
        while(f.timeline.next()->deadline<=20000){auto block=f.driver->service_running(f.rt,*f.timeline.next());check(bool(block),"Late running block refused");second.insert(second.end(),block->samples.begin(),block->samples.end());}
        check(f.timeline.view().played==320&&f.timeline.next()->index==14,"Late running catch-up lost phase");
        f.threads.virtual_us=20001;f.invoke(a);check(f.driver->pending()&&f.threads.threads.at(f.id).delay_until==23320,"Repeated wait reanchored phase");
        while(f.driver->pending()){auto step=f.driver->step(*f.timeline.next());check(bool(step),"Repeated block failed");second.insert(second.end(),step->block.samples.begin(),step->block.samples.end());}
        check(second==f.second&&f.threads.virtual_us==23320&&f.driver->blocks==16&&f.driver->completions==2&&f.threads.idle_resumes==2&&f.threads.timer_serial==7&&f.threads.delays==0,"Repeated wait/PCM/clock differs");f.rt.run(ret,1000);
    }
    {
        F f(argv[1]);f.start();f.invoke(0);std::vector<std::int32_t> pcm;while(f.driver->pending()){auto step=f.driver->step(*f.timeline.next());check(bool(step),"Null drain event failed");pcm.insert(pcm.end(),step->block.samples.begin(),step->block.samples.end());}
        check(pcm==f.first&&f.rt.cpu().gpr[2]==0&&!f.timeline.next()&&f.timeline.view().queued==0,"Null drain did not finish idle");f.rt.run(ret,1000);
        f.threads.virtual_us=12000;f.invoke(a);check(!f.driver->pending()&&f.timeline.next()->index==1&&f.timeline.next()->epoch==2&&f.timeline.next()->deadline==13452,"New idle start did not arm fresh phase");
    }
    {
        F f(argv[1]);f.start();psprecomp::Runtime other;other.cpu()=f.rt.cpu();const auto view=f.timeline.view();const auto event=*f.timeline.next();
        check(!f.driver->request(other,0x8000,b)&&!f.driver->pending()&&f.timeline.view()==view&&f.timeline.next()==event,"Wrong Runtime submitted to timeline");
        f.threads.virtual_us=event.deadline;check(!f.driver->service_running(other,event)&&f.timeline.view()==view&&f.timeline.next()==event,"Wrong Runtime consumed timeline");
    }
    {
        F f(argv[1]);f.start();f.invoke(b);auto step=f.driver->step(*f.timeline.next());check(step&&!step->resumed,"Partial destroy fixture failed");const auto view=f.timeline.view();const auto event=f.timeline.next();const auto cpu=f.rt.cpu();const auto memory=f.rt.memory().bytes();f.driver.reset();
        check(f.rt.stop_reason()=="Output2 timed driver destroyed with unresolved wait"&&!f.threads.current_id()&&f.threads.virtual_us==1552&&f.timeline.view()==view&&f.timeline.next()==event&&f.rt.memory().bytes()==memory&&ff4::ThreadServices::same_context(cpu,f.rt.cpu()),"Destructor rolled back partial consumption or fabricated wake");check(f.timeline.reserve(512)==ff4::Output2Channel::already_reserved,"Destructor retained lease");
    }
    std::cout<<"Timed Output2 import integration passed: running 64-frame service, anchored waits, intermediate blocks without wake, exact descriptor completion, late catch-up, null/restart, 18 request guards and partial unresolved halt\n";
    std::cout<<"Ideal sample clock; CPU-time advances are fixtures, zero game-body units, no real instruction hook, shared scheduler or Windows output\n";
}catch(const std::exception &e){std::cerr<<"TIMED OUTPUT2 FAILURE: "<<e.what()<<'\n';return 1;}}
