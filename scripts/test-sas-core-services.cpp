#include "sas-core-services.hpp"
#include <iostream>
using S=ff4::SasCoreServices;
static constexpr unsigned core=0x08820000,src=0x08830000,out=0x08840000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static bool same_cpu(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b){
    return a.gpr==b.gpr && a.hi==b.hi && a.lo==b.lo && a.pc==b.pc && a.fcr31==b.fcr31 &&
        a.vfpu_ctrl==b.vfpu_ctrl &&
        std::bit_cast<std::array<std::uint32_t,32>>(a.fpr)==std::bit_cast<std::array<std::uint32_t,32>>(b.fpr) &&
        std::bit_cast<std::array<std::uint32_t,128>>(a.vfpu)==std::bit_cast<std::array<std::uint32_t,128>>(b.vfpu);
}
struct FixtureLayout:ff4::SasGuestCoreLayout {
    unsigned calls=0;int failure=0;
    std::array<std::uint8_t,bytes> build(ff4::SasCoreSettings settings)override{
        ++calls;if(failure==1)throw std::runtime_error("fixture preparation failed");if(failure==2)throw 7;
        std::array<std::uint8_t,bytes> result;
        for(unsigned i=0;i<bytes;++i)result[i]=(i*17+settings.grain+settings.output_mode+settings.sample_rate)&255;
        return result;
    }
};
struct Fixture {
    psprecomp::Runtime rt;S services;
    Fixture(std::shared_ptr<FixtureLayout> layout={}){
        for(unsigned i=1;i<32;++i){rt.cpu().gpr[i]=0x12340000+i;rt.cpu().set_fpr_bits(i,0x7fc00000+i);}
        rt.cpu().hi=0xabcd1234;rt.cpu().lo=0x4321dcba;rt.cpu().fcr31=0x12345678;
        for(unsigned i=0;i<128;++i)rt.cpu().vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
        for(unsigned i=0;i<16;++i)rt.cpu().vfpu_ctrl[i]=0x87650000+i;
        rt.cpu().pc=0x08810000;services.state->layout=layout;services.bind(rt);
        rt.register_function(0x08810000,[](auto &rt,auto &cpu){
            rt.invoke_import("sceSasCore",cpu.gpr[18],cpu);if(!rt.stopped())rt.stop("SAS fixture returned");
        },"sas_fixture");
    }
    auto ram(){const auto bytes=rt.memory().bytes();return std::vector<std::uint8_t>(bytes.begin(),bytes.end());}
    auto call(unsigned nid,std::array<unsigned,5> args){
        rt.cpu().gpr[18]=nid;for(unsigned i=0;i<5;++i)rt.cpu().gpr[4+i]=args[i];
        const auto before=rt.cpu();rt.run(0x08810000,10);return before;
    }
    void result(unsigned nid,std::array<unsigned,5> args,unsigned value,bool unchanged_ram=true){
        const auto before=ram();const auto states=services.state->cores;auto expected=call(nid,args);expected.set_gpr(2,value);
        check(rt.stop_reason()=="SAS fixture returned" && same_cpu(rt.cpu(),expected),"SAS result preserves complete caller CPU except v0");
        if(unchanged_ram)check(ram()==before,"SAS result must not change RAM");
        if(unchanged_ram || nid!=0x42778a9f)check(services.state->cores==states,"query/error preserves all host core state");
    }
    void refusal(unsigned nid,std::array<unsigned,5> args,const std::string &reason){
        const auto memory=ram();const auto states=services.state->cores;const auto before=call(nid,args);
        check(rt.stop_reason()==reason && same_cpu(rt.cpu(),before) && ram()==memory && services.state->cores==states,"SAS capability refusal preserves full CPU/RAM and host cores");
    }
};
int main(){try{
    const std::array<unsigned,5> valid{core,256,32,0,44100};
    {
        Fixture f;
        struct Bad {unsigned slot,value,error;};
        const Bad cases[]{{0,0,0x80420005},{0,core+1,0x80420005},{0,0x09ffffc0,0x80420005},
            {0,0x04000000,0x80420005},{2,0,0x80420002},{2,33,0x80420002},{2,0xffffffff,0x80420002},
            {1,0,0x80420001},{1,32,0x80420001},{1,92,0x80420001},{1,4096,0x80420001},
            {3,2,0x80420003},{3,0xffffffff,0x80420003},{4,0,0x80420004},{4,48000,0x80420004}};
        for(const auto &bad:cases){auto args=valid;args[bad.slot]=bad.value;f.result(0x42778a9f,args,bad.error);check(f.services.state->cores.empty(),"bad init creates no core");}
        f.refusal(0x42778a9f,valid,"SAS core guest layout unavailable");
        auto grain=valid;grain[1]=96;f.refusal(0x42778a9f,grain,"SAS grain backend unavailable");
        for(auto nid:{0xbd11b7c2u,0xe175ef66u,0x68a46b95u,0x2c8e6ab3u,0x74ae582au,0x07f58c24u})
            f.result(nid,{core,out,0,0,0},0x80420100);
    }
    {
        auto layout=std::make_shared<FixtureLayout>();Fixture f(layout);auto &m=f.rt.memory();
        m.store32(core-4,0xdeadbeef);m.store32(core+ff4::SasGuestCoreLayout::bytes,0xcafebabe);
        auto expected=f.ram();
        for(unsigned i=0;i<ff4::SasGuestCoreLayout::bytes;++i)expected[core-psprecomp::GuestMemory::kPhysicalBase+i]=(i*17+256+44100)&255;
        f.result(0x42778a9f,valid,0,false);check(f.ram()==expected,"fixture init writes exactly 3616 prepared bytes and no canary/outside byte");
        check(layout->calls==1 && f.services.state->cores.size()==1,"one genuinely prepared fixture core");
        f.result(0xbd11b7c2,{core|0x80000000,0,0,0,0},256);
        f.result(0xe175ef66,{core,0,0,0,0},0);f.result(0x68a46b95,{core,0,0,0,0},0xffffffff);
        f.result(0x2c8e6ab3,{core,0,0,0,0},0);f.result(0x74ae582a,{core,31,0,0,0},0);
        f.result(0x74ae582a,{core,32,0,0,0},0x80420010);f.result(0x74ae582a,{core,0xffffffff,0,0,0},0x80420010);
        f.result(0xbd11b7c2,{core+1,0,0,0,0},0x80420005);
        auto &mixer=f.services.state->cores.at(core).mixer;m.store16(src,1000);
        mixer.configure(m,31,src,1,0);mixer.envelope(31,{{ff4::SasEnvelope::Curve::increase,0x40000000},
            {ff4::SasEnvelope::Curve::decrease,1},{ff4::SasEnvelope::Curve::decrease,0},
            {ff4::SasEnvelope::Curve::direct,0},0});mixer.start(31);mixer.render_enveloped(m,{out+1024,64});mixer.pause(31,true);
        f.result(0x68a46b95,{core,0,0,0,0},0x7fffffff);f.result(0x2c8e6ab3,{core,0,0,0,0},0x80000000);
        f.result(0x74ae582a,{core,31,0,0,0},0x40000000-31);
        m.zero(out-4,136);m.store32(out-4,0x11223344);m.store32(out+128,0x55667788);
        expected=f.ram();for(unsigned i=0;i<4;++i)expected[out-psprecomp::GuestMemory::kPhysicalBase+31*4+i]=((0x40000000u-31)>>(8*i))&255;
        f.result(0x07f58c24,{core,out,0,0,0},0,false);check(f.ram()==expected,"all heights writes exactly checked 128-byte little-endian output including voice 31");
        f.result(0x07f58c24,{core,out+1,0,0,0},0x80420014);f.result(0x07f58c24,{core,0x09ffffc0,0,0,0},0x80420014);
        f.refusal(0x07f58c24,{core,core|0x80000000,0,0,0},"SAS envelope output overlaps core storage");
        mixer.stop(31);mixer.envelope(31,{{ff4::SasEnvelope::Curve::increase,0x40000000},
            {ff4::SasEnvelope::Curve::decrease,0x02108422},{ff4::SasEnvelope::Curve::decrease,0},
            {ff4::SasEnvelope::Curve::direct,0},0});
        mixer.pause(31,false);mixer.start(31);mixer.render_enveloped(m,{out+1024,64});
        check(mixer.envelope_status(31).raw_height==-30,"negative decay overshoot is reachable at exact grain boundary");
        f.result(0x74ae582a,{core,31,0,0,0},0xffffffe2);
        f.result(0x07f58c24,{core,out,0,0,0},0,false);check(m.load32(out+31*4)==0xffffffe2,"bulk height query preserves signed raw overshoot too");
        f.services.state->layout.reset();f.refusal(0x42778a9f,valid,"SAS core guest layout unavailable");f.services.state->layout=layout;
        const auto states=f.services.state->cores;layout->failure=1;f.refusal(0x42778a9f,valid,"SAS core layout preparation failed");
        layout->failure=2;f.refusal(0x42778a9f,valid,"SAS core layout preparation failed");layout->failure=0;
        check(f.services.state->cores==states,"failed reinit preserves active decoder/envelope state");
        f.result(0x42778a9f,{core|0x40000000,512,1,1,44100},0,false);
        check(f.services.state->cores.size()==1 && !f.services.state->cores.at(core).mixer.status(31).playing,"alias reinit replaces same core after preparation");
        f.result(0xbd11b7c2,{core,0,0,0,0},512);f.result(0xe175ef66,{core,0,0,0,0},1);
        f.refusal(0x42778a9f,{core+64,256,32,0,44100},"SAS overlapping core storage unsupported");
        for(unsigned i=1;i<4;++i)f.result(0x42778a9f,{core+i*0x2000,256,32,0,44100},0,false);
        f.result(0xbd11b7c2,{core+0x2000,0,0,0,0},256);f.result(0xe175ef66,{core+0x2000,0,0,0,0},0);
        f.result(0xbd11b7c2,{core,0,0,0,0},512);f.result(0xe175ef66,{core,0,0,0,0},1);
        f.refusal(0x42778a9f,{core+4*0x2000,256,32,0,44100},"SAS core capacity exceeded");
        f.refusal(0xa3589d81,{core,out,0,0,0},"Missing HLE import sceSasCore::0xA3589D81");
        bool refused=false;try{f.services.bind(f.rt);}catch(const std::runtime_error &){refused=true;}check(refused,"cannot rebind shared state to another runtime");
    }
    {
        Fixture f;std::weak_ptr<S::State> weak;
        {S temporary;temporary.state->layout=std::make_shared<FixtureLayout>();weak=temporary.state;temporary.bind(f.rt);}
        check(!weak.expired(),"runtime owns service state after facade destruction");
        f.result(0x42778a9f,valid,0,false);f.result(0xbd11b7c2,{core,0,0,0,0},256);
    }
    std::cout<<"SAS core adapter tests passed: PSP argument errors, layout gate, synthetic preparation/reinit, identity, derived queries, exact RAM writes and full CPU/RAM refusal\n";
    std::cout<<"Layout fixtures are synthetic and never installed in the game; valid production initialization remains unavailable\n";
}catch(const std::exception &e){std::cerr<<"SAS CORE TEST FAILURE: "<<e.what()<<'\n';return 1;}}
