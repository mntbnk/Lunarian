#include "controller-read-services.hpp"
#include "controller-sampling-clock.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ControllerConfigServices config;
    std::shared_ptr<ff4::ControllerSamples> samples=std::make_shared<ff4::ControllerSamples>(config.state,ff4::ControllerSamples::Input{0,128,128},0);
    std::shared_ptr<bool> allowed=std::make_shared<bool>(true);
    ff4::ControllerReadServices service{samples,[flag=allowed]{return *flag;}};
    Fixture(){service.bind(rt);for(unsigned i=1;i<32;++i)rt.cpu().gpr[i]=0x12340000+i;
        rt.cpu().set_fpr_bits(3,0x7fc01234);rt.cpu().vfpu[17]=std::bit_cast<float>(0x7fc05678u);}
    void call(bool peek,unsigned pointer,unsigned count,const std::vector<std::uint8_t> &published,unsigned result,bool refused=false){
        auto &cpu=rt.cpu();cpu.gpr[4]=pointer;cpu.gpr[5]=count;auto expected=cpu;
        const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        if(!refused){expected.set_gpr(2,result);const auto offset=psprecomp::GuestMemory::canonical(pointer)-psprecomp::GuestMemory::kPhysicalBase;
            std::copy(published.begin(),published.end(),ram.begin()+offset);}
        rt.invoke_import("sceCtrl",peek?0x3a622550:0x1f803938,cpu);
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(cpu,expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"read service full CPU/RAM/result");
    }
};
int main(){try{
    const std::vector<std::uint8_t> seed{0,0,0,0,0,0,0,0,128,128,0,0,0,0,0,0};
    {Fixture f;f.call(true,0x08001000,1,seed,1);check(f.samples->unread()==1,"peek consumed seed");
     f.call(false,0x88001000,8,seed,1);check(!f.samples->unread() && f.service.state->reads==1 && f.service.state->peeks==1,"partial seed consumption");
     auto valid=f.samples->prepare(1,true);f.call(false,0x08002000,8,{},0,true);
     check(f.rt.stop_reason()=="Controller read wait backend unavailable" && f.samples->commit(*valid),"empty read must remain unsupported and atomic");}
    {Fixture f;f.config.state->mode=1;ff4::ControllerSamplingClock clock(*f.samples,0);
     check(clock.sample_at(17502,{0xff004000,7,249}),"supply timed fixture record");
     const std::vector<std::uint8_t> record{0x5e,0x44,0,0,0,0x40,0,0,7,249,0,0,0,0,0,0};
     f.call(true,0xa8002000,1,record,1);f.call(false,0x08002000,1,record,1);check(!f.samples->unread(),"read discards older record");}
    for(const auto args:{std::pair{0u,1u},{0x08001002u,1u},{0x04000000u,1u},{0x08001000u,0u},{0x08001000u,65u},{0x09fffff0u,2u}}){
        Fixture f;auto valid=f.samples->prepare(1,false);f.call(false,args.first,args.second,{},0,true);
        check(f.samples->unread()==1 && f.samples->commit(*valid) && !f.service.state->reads,"bad buffer/count consumed sample");
    }
    {Fixture f;*f.allowed=false;auto valid=f.samples->prepare(1,false);f.call(false,0x08001000,1,{},0,true);
     check(f.rt.stop_reason()=="Controller read context unsupported" && f.samples->commit(*valid),"unsafe read context consumed sample");}
    {Fixture f;*f.allowed=false;f.call(true,0x08001000,1,seed,1);check(f.samples->unread()==1,"peek incorrectly requires waitable context");}
    {Fixture f;std::vector<std::uint8_t> history;for(unsigned i=0;i<64;++i)history.insert(history.end(),seed.begin(),seed.end());
     f.call(true,0xa9fffc00,64,history,64);check(f.samples->unread()==1,"maximum peek at end of RAM consumed data");}
    {Fixture f;for(unsigned i=1;i<=3;++i)check(f.samples->append({i,0,0},i),"multiple fixture samples");
     const std::vector<std::uint8_t> latest{2,0,0,0,2,0,0,0,128,128,0,0,0,0,0,0,3,0,0,0,3,0,0,0,128,128,0,0,0,0,0,0};
     f.call(false,0x08001000,2,latest,2);check(!f.samples->unread(),"multi-record return/consumption");}
    {psprecomp::Runtime rt;std::weak_ptr<ff4::ControllerReadServices::State> weak;
     {ff4::ControllerConfigServices cfg;auto samples=std::make_shared<ff4::ControllerSamples>(cfg.state,ff4::ControllerSamples::Input{0,128,128},0);
      ff4::ControllerReadServices temporary(samples,[]{return true;});weak=temporary.state;temporary.bind(rt);}
     rt.cpu().gpr[4]=0x08001000;rt.cpu().gpr[5]=1;rt.invoke_import("sceCtrl",0x1f803938,rt.cpu());
     check(!weak.expired() && rt.cpu().gpr[2]==1 && weak.lock()->reads==1,"captured read backend lifetime");}
    {bool missing_buffer=false,missing_guard=false;
     try{ff4::ControllerReadServices bad(nullptr,[]{return true;});}catch(const std::invalid_argument &){missing_buffer=true;}
     auto state=std::make_shared<ff4::ControllerConfigServices::State>();auto samples=std::make_shared<ff4::ControllerSamples>(state,ff4::ControllerSamples::Input{0,128,128},0);
     try{ff4::ControllerReadServices bad(samples,{});}catch(const std::invalid_argument &){missing_guard=true;}
     check(missing_buffer && missing_guard,"backend must require buffer and permission guard");}
    std::cout<<"Controller available-buffer HLE: timed record bytes/masking, read/peek returns, aliases, multi-record publication, atomic buffer/context/empty refusal and lifetime passed\n";
}catch(const std::exception &error){std::cerr<<"Controller read failure: "<<error.what()<<'\n';return 1;}}
