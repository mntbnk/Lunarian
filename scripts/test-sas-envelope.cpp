#include "sas-envelope.hpp"
#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <array>
#include <iostream>
using E=ff4::SasEnvelope;using C=E::Curve;using P=E::Phase;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
template<class F>static void rejects(F action,const char *why){bool threw=false;try{action();}catch(const std::runtime_error &){threw=true;}check(threw,why);}
static E::Parameters parameters(C curve=C::increase,unsigned rate=1){
    return {{curve,rate},{C::decrease,1},{C::decrease,1},{C::direct,0},0};
}
static E running(E::Parameters p){E e;e.configure(p);e.key_on();return e;}
static void frames(E &e,unsigned count){for(unsigned i=0;i<count;++i)e.advance();}
int main(){try{
    // Selected grain-64 envelope-height checkpoints published by PSP autotests.
    struct Golden {C mode;unsigned rate;std::array<unsigned,3> height;};
    const Golden golden[]{
        {C::increase,1,{0x20,0x60,0xa0}},
        {C::increase,0x1000000,{0x20000000,0x3fffffe0,0x3fffffa0}},
        {C::increase,0x100000,{0x02000000,0x06000000,0x0a000000}},
        {C::bent,1,{0x20,0x60,0xa0}},
        {C::exponential_increase,0,{0x80000,0x180000,0x280000}},
        {C::exponential_increase,1,{0x80000,0x180000,0x280000}},
        {C::exponential_increase,5,{0x80020,0x180060,0x2800a0}},
        {C::exponential_increase,0x10,{0x80061,0x180121,0x2801e1}},
    };
    for(const auto &g:golden){auto e=running(parameters(g.mode,g.rate));for(auto value:g.height){frames(e,64);check(e.height()==value,"published attack grain checkpoint");}}
    {
        auto p=parameters(C::increase,0x1000);p.decay.rate=0x1000;p.sustain.rate=0x1000;
        p.release={C::decrease,0x1000};p.sustain_level=0x12345678;
        auto e=running(p);frames(e,128);check(e.height()==0x60000,"published key-on grain-128 checkpoint");
        frames(e,128*3);check(e.height()==0x1e0000,"published pre-key-off height");
        e.key_off();frames(e,128);check(e.height()==0x160000,"published post-key-off release height");
    }
    {
        auto e=running(parameters(C::bent,0x100000));
        frames(e,64*13);check(e.height()==0x308c0000,"published bent threshold-crossing grain");
        frames(e,64);check(e.height()==0x318c0000,"published bent slower slope");
        frames(e,64*15);check(e.height()==0x3fffffdd,"published bent attack/decay transition");
        frames(e,64);check(e.height()==0x3fffff9d,"published post-bent decay slope");
    }
    {
        auto e=running(parameters(C::increase,0x1000000));
        for(unsigned i=0;i<32;++i){check(e.height()==0,"modeled key-on delay stays zero");e.advance();}
        check(e.status().phase==P::attack && e.height()==0,"32-step transition to attack");
        e.advance();check(e.height()==0x1000000,"first real attack increment");
        rejects([&]{e.key_on();},"double key-on refuses");
        auto updated=parameters(C::increase,0x2000000);const auto state=e.status();e.configure(updated);
        check(e.status()==state,"valid parameter update preserves active phase/history");
        e.advance();check(e.height()==0x3000000,"new rate takes effect without restart");
    }
    {
        auto p=parameters(C::increase,E::maximum);p.decay.rate=E::maximum/4;p.sustain_level=E::maximum/2;
        p.sustain={C::decrease,7};p.release={C::decrease,10};auto e=running(p);frames(e,33);
        check(e.status().phase==P::decay && e.height()==E::maximum,"attack caps at maximum");
        frames(e,2);check(e.status().phase==P::decay && e.height()==E::maximum/2,"decay equality is not yet sustain");
        e.advance();check(e.status().phase==P::sustain && e.height()==E::maximum/4,"strict crossing retains overshoot");
        e.advance();check(e.height()==E::maximum/4-7,"sustain starts from real overshoot");
        const auto before=e.height();e.key_off();check(e.height()==before && e.status().phase==P::release,"key-off preserves current height");
        e.advance();check(e.height()==before-10,"release rate really decreases envelope");
        p.release={C::direct,0};e.configure(p);e.advance();check(e.status().phase==P::off && !e.height(),"direct-zero release finishes");
        e.key_on();frames(e,8);e.key_off();e.advance();check(e.status().phase==P::off,"key-off during delay cancels pending attack");
        e.key_on();frames(e,64);e.end();check(e.status().phase==P::off && e.status().delay==0 && !e.height(),"real source end clears envelope");
    }
    {
        auto p=parameters(C::increase,E::maximum);p.decay={C::exponential_decrease,0x40000000};
        p.sustain_level=0;auto e=running(p);frames(e,33);
        e.advance();check(e.height()==0x30000000,"exponential decay first quarter reduction");
        e.advance();check(e.height()==0x24000000,"exponential decay retains state");
        p.release={C::exponential_decrease,0x40000000};e.configure(p);e.key_off();e.advance();
        check(e.height()==0x1b000000,"exponential release from current state");
        p.release={C::direct,123};e.configure(p);e.advance();check(e.height()==123 && e.status().phase==P::release,"direct nonzero release holds rather than fake finishes");
        e.advance();check(e.height()==123,"direct hold persists");
    }
    {
        auto p=parameters(C::increase,0);auto e=running(p);frames(e,512);
        check(e.status().phase==P::attack && !e.height(),"zero linear attack holds without invented ramp");
        p.attack.rate=E::maximum;p.decay={C::decrease,0x7fffffff};p.sustain_level=0;
        e.configure(p);e.advance();e.advance();
        check(e.status().raw_height==-0x3fffffff && !e.height() && e.status().phase==P::sustain,"negative decay overshoot is preserved internally and muted at output");
        e.advance();check(e.status().phase==P::release && e.status().raw_height==0,"depleted sustain enters release");
        e.advance();check(e.status().phase==P::off,"depleted release really ends");
        p.decay={C::exponential_decrease,0};e.configure(p);e.key_on();frames(e,100);
        check(e.status().phase==P::decay && e.height()==E::maximum,"zero exponential decay remains stationary");
    }
    {
        auto p=parameters(C::increase,E::maximum);p.decay={C::direct,0};p.sustain_level=1;
        p.sustain={C::increase,0x7fffffff};auto e=running(p);frames(e,34);
        check(e.status().phase==P::sustain,"direct decay crosses sustain threshold");
        e.advance();check(e.height()==E::maximum && e.status().raw_height==0x7fffffff,"audible clipping retains internal height");
        e.advance();check(e.status().raw_height==0xfffffffeLL,"internal increasing sustain exceeds signed 32 bits safely");
        p.sustain={C::exponential_increase,0x7fffffff};e.configure(p);e.advance();
        check(e.status().raw_height==0xa0003fffLL,"negative exponential delta uses floor shift without overflow");
        p.sustain={C::increase,0x7fffffff};e.configure(p);
        while(e.status().raw_height<(std::int64_t{1}<<48)-std::int64_t{0x7fffffff}*8)e.advance();
        auto prefix=e;prefix.heights(4);
        check(prefix.status().raw_height>e.status().raw_height,"domain failure occurs after a valid batch prefix");
        const auto before=e;rejects([&]{e.heights(64);},"late batch domain limit refuses");check(e==before,"failed batch preserves raw height/phase/parameters");
    }
    {
        E empty;rejects([&]{empty.advance();},"unconfigured step refuses");rejects([&]{empty.key_on();},"unconfigured key-on refuses");
        auto e=running(parameters());frames(e,64);
        for(unsigned fault=0;fault<7;++fault){auto bad=parameters();
            if(fault==0)bad.attack.curve=C::decrease;
            if(fault==1)bad.decay.curve=C::increase;
            if(fault==2)bad.release.curve=C::bent;
            if(fault==3)bad.sustain.curve=static_cast<C>(6);
            if(fault==4)bad.release.rate=0x80000000;
            if(fault==5)bad.sustain_level=E::maximum+1;
            if(fault==6)bad.sustain.curve=static_cast<C>(-1);
            const auto prior=e;rejects([&]{e.configure(bad);},"invalid parameter refuses");check(e==prior,"invalid parameter preserves all envelope state");
        }
        for(unsigned count:{0u,2049u}){const auto prior=e;rejects([&]{e.heights(count);},"bad batch count refuses");check(e==prior,"bad batch preserves envelope");}
        E off;off.configure(parameters());rejects([&]{off.key_off();},"inactive key-off refuses");
    }
    {
        auto full=running(parameters(C::exponential_increase,5)),split=full;
        const auto all=full.heights(128),first=split.heights(64),last=split.heights(64);
        check(std::equal(first.begin(),first.end(),all.begin()) && std::equal(last.begin(),last.end(),all.begin()+64) && full==split,"envelope batches are grain-independent");
        psprecomp::Runtime runtime;auto &m=runtime.memory();constexpr unsigned src=0x08820000,out=0x08830000;
        m.store16(src,16384);ff4::SasPcmMixer mixer;mixer.configure(m,0,src,1,0);mixer.start(0);
        auto envelope=running(parameters(C::increase,E::maximum/4));auto staged=envelope;
        std::vector<std::uint32_t> heights(32*64,0);const auto voice=staged.heights(64);std::copy(voice.begin(),voice.end(),heights.begin());
        mixer.render(m,{out,64},heights);envelope=staged;
        check(m.load16(out+32*4)==0 && m.load16(out+33*4)==4096 && m.load16(out+36*4)==16384,"real PCM scaled by current-before-step envelope heights");
        const auto saved=envelope;staged=envelope;const auto next=staged.heights(64);std::copy(next.begin(),next.end(),heights.begin());
        rejects([&]{mixer.render(m,{src,64},heights);},"invalid mixer output refuses");
        check(envelope==saved,"caller commits staged envelope only after successful mixer render");
    }
    std::cout<<"SAS envelope tests passed: published attack checkpoints, six curves, phase boundaries, key controls, split batches, bounds/rollback and real PCM gains\n";
}catch(const std::exception &e){std::cerr<<"ENVELOPE TEST FAILURE: "<<e.what()<<'\n';return 1;}}
