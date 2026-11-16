#include "controller-config-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ControllerConfigServices config;
    Fixture(){
        config.bind(rt);for(unsigned i=1;i<32;++i)rt.cpu().gpr[i]=0x12340000+i;
        rt.cpu().set_fpr_bits(3,0x7fc01234);rt.cpu().vfpu[17]=std::bit_cast<float>(0x7fc05678u);
    }
    void result(std::uint32_t nid,std::uint32_t a,std::uint32_t b,std::uint32_t expected){
        auto &cpu=rt.cpu();cpu.gpr[4]=a;cpu.gpr[5]=b;auto before=cpu;before.set_gpr(2,expected);
        const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        rt.invoke_import("sceCtrl",nid,cpu);
        check(!rt.stopped() && ff4::ThreadServices::same_context(cpu,before) &&
              std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"config result/full CPU/RAM");
    }
};
int main(){
    {Fixture f;
     f.result(0x1f4011e6,1,0,0);f.result(0x1f4011e6,1,0,1);f.result(0x1f4011e6,0,0,1);
     f.result(0x6a2774f3,0,0,0);f.result(0xa7144800,100,0xffffffff,0);
     check(f.config.state->mode==0 && f.config.state->cycle==0 && f.config.state->idle_reset==100 && f.config.state->idle_back==-1,"retained settings");
     f.result(0xa7144800,128,128,0);f.result(0xa7144800,0xffffffff,0xffffffff,0);}
    for(const auto mode:{2u,0xffffffffu}){Fixture f;f.result(0x1f4011e6,mode,0,ff4::ControllerConfigServices::invalid_mode);check(f.config.state->mode==0 && !f.config.state->modes,"invalid mode mutated settings");}
    for(const auto cycle:{1u,5554u,20001u,0xffffffffu}){Fixture f;f.result(0x6a2774f3,cycle,0,ff4::ControllerConfigServices::invalid_value);check(f.config.state->cycle==0 && !f.config.state->cycles,"invalid cycle mutated settings");}
    for(const auto args:{std::pair{129u,0u},{0u,129u},{0xfffffffeu,0u},{0u,0xfffffffeu}}){Fixture f;f.result(0xa7144800,args.first,args.second,ff4::ControllerConfigServices::invalid_value);check(f.config.state->idle_reset==-1 && f.config.state->idle_back==-1 && !f.config.state->thresholds,"invalid threshold mutated settings");}
    for(const auto cycle:{5555u,10000u,20000u}){
        Fixture f;f.rt.cpu().gpr[4]=cycle;const auto before=f.rt.cpu();f.rt.invoke_import("sceCtrl",0x6a2774f3,f.rt.cpu());
        check(f.rt.stop_reason()=="Controller periodic sampling backend unavailable" && ff4::ThreadServices::same_context(before,f.rt.cpu()) &&
              !f.config.state->cycle && !f.config.state->cycles,"periodic sampler refusal");
    }
    for(const auto nid:{0x1f803938u,0x3a622550u}){Fixture f;const auto before=f.rt.cpu();f.rt.invoke_import("sceCtrl",nid,f.rt.cpu());check(f.rt.stop_reason().starts_with("Missing HLE import sceCtrl::") && ff4::ThreadServices::same_context(before,f.rt.cpu()),"polling must remain unbound");}
    {psprecomp::Runtime rt;std::weak_ptr<ff4::ControllerConfigServices::State> weak;
     {ff4::ControllerConfigServices temporary;weak=temporary.state;temporary.bind(rt);}
     rt.cpu().gpr[4]=1;rt.invoke_import("sceCtrl",0x1f4011e6,rt.cpu());check(!weak.expired() && weak.lock()->mode==1 && rt.cpu().gpr[2]==0,"handler state lifetime");}
    std::cout<<"Controller mode/cycle-zero/idle state, previous returns, range errors, full CPU/RAM, periodic/polling refusal and handler lifetime passed\n";
}
