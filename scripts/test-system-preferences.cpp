#include "system-preferences-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::SystemPreferencesServices prefs;
    Fixture(unsigned language=1,unsigned button=1):prefs(language,button){prefs.bind(rt);for(unsigned i=1;i<32;++i)rt.cpu().gpr[i]=0x12340000+i;rt.cpu().set_fpr_bits(3,0x7fc01234);rt.cpu().vfpu[17]=std::bit_cast<float>(0x7fc05678u);}
    void call(unsigned nid,unsigned a,unsigned b,bool refused=false){
        auto &cpu=rt.cpu();cpu.gpr[4]=a;cpu.gpr[5]=b;auto expected=cpu;
        const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        if(!refused){expected.set_gpr(2,0);if(nid==0x24fd7bcf){
            auto word=[&](unsigned p,unsigned value){std::memcpy(ram.data()+(psprecomp::GuestMemory::canonical(p)-psprecomp::GuestMemory::kPhysicalBase),&value,4);};
            word(a,prefs.state->language);word(b,prefs.state->button);
        }}
        rt.invoke_import("sceImpose",nid,cpu);
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(cpu,expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"preference full CPU/RAM/result");
    }
};
int main(){
    for(unsigned language=0;language<=11;++language)for(unsigned button=0;button<=1;++button){
        Fixture f(language,button);f.call(0x24fd7bcf,0x08001000,0x08001004);
        const auto changed_language=(language+1)%12,changed_button=1-button;
        f.call(0x36aa6e91,changed_language,changed_button);
        check(f.prefs.state->language==changed_language && f.prefs.state->button==changed_button,"setter retained values");
        f.call(0x24fd7bcf,0x88001000,0xa8001004);check(f.prefs.state->gets==2 && f.prefs.state->sets==1,"call counts");
    }
    for(const auto args:{std::pair{0u,0x08001004u},{0x08001000u,0u},{0x08001000u,0x08001002u},
        {0x08001000u,0x88001000u},{0x08001000u,0x0a000000u},{0x04000000u,0x08001000u},{0xfffffffcu,0x08001000u}}){
        Fixture f;f.call(0x24fd7bcf,args.first,args.second,true);check(!f.prefs.state->gets && f.prefs.state->refused==1,"invalid outputs refused atomically");
    }
    for(const auto args:{std::pair{12u,0u},{1u,2u},{0xffffffffu,1u}}){Fixture f;f.call(0x36aa6e91,args.first,args.second,true);check(f.prefs.state->language==1 && f.prefs.state->button==1 && !f.prefs.state->sets,"unsupported values preserved settings");}
    for(const auto args:{std::pair{12u,0u},{0u,2u}}){bool threw=false;try{ff4::SystemPreferencesServices p(args.first,args.second);}catch(const std::invalid_argument &){threw=true;}check(threw,"invalid profile rejected");}
    {psprecomp::Runtime rt;std::weak_ptr<ff4::SystemPreferencesServices::State> weak;
     {ff4::SystemPreferencesServices temporary(0,0);weak=temporary.state;temporary.bind(rt);}
     rt.cpu().gpr[4]=2;rt.cpu().gpr[5]=1;rt.invoke_import("sceImpose",0x36aa6e91,rt.cpu());check(!weak.expired() && weak.lock()->language==2 && rt.cpu().gpr[2]==0,"handler state lifetime");}
    std::cout<<"Virtual PSP preferences: profiles, changed-value round trips, RAM aliases, atomic refusals, full CPU/RAM and handler lifetime passed\n";
}
