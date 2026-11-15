#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <iostream>
using E=ff4::SasEnvelope;using C=E::Curve;using M=ff4::SasPcmMixer;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
template<class F>static void rejects(F action,const char *why){bool threw=false;try{action();}catch(const std::runtime_error &){threw=true;}check(threw,why);}
static E::Parameters base(){return {{C::increase,1},{C::decrease,2},{C::decrease,3},{C::decrease,4},100};}
static std::array<E::Segment,4> segments(E::Parameters p){return {p.attack,p.decay,p.sustain,p.release};}
int main(){try{
    struct Packed {unsigned first,second;E::Parameters expected;};
    const Packed vectors[]{
        {0,0,{{C::increase,0x1c000000},{C::exponential_decrease,0x7fffffff},{C::increase,0x1c000000},{C::decrease,0x10000000},0x04000000}},
        {0xffff,0xdfff,{{C::bent,0},{C::exponential_decrease,0x10000},{C::exponential_decrease,0},{C::exponential_decrease,0},E::maximum}},
        {0x8105,0x412a,{{C::bent,0x18000000},{C::exponential_decrease,0x7fffffff},{C::decrease,0x0e000000},{C::exponential_decrease,0x200000},0x18000000}},
        {0x7c10,0xc040,{{C::increase,1},{C::exponential_decrease,0x40000000},{C::exponential_decrease,0x06000000},{C::decrease,0x10000000},0x04000000}},
    };
    for(const auto &v:vectors){
        check(E::decode_simple(v.first,v.second)==v.expected,"hand-calculated packed envelope vector");
        check(E::decode_simple(v.first|0xffff0000,v.second|0xffff0000)==v.expected,"packed upper words ignored");
        E e;e.simple(v.first,v.second);check(e.parameters()==v.expected,"packed setup creates explicit complete parameters");
    }
    struct Rate {unsigned code,linear,exponential;};
    const Rate rates[]{{0,0x1c000000,0x07000000},{1,0x18000000,0x06000000},{2,0x14000000,0x05000000},
        {3,0x10000000,0x04000000},{4,0x0e000000,0x03800000},{123,1,1},{124,1,1},{125,1,1},{126,1,1},{127,0,0}};
    for(const auto &r:rates){
        check(E::decode_simple(r.code<<8,0).attack.rate==r.linear,"packed linear rate edge");
        check(E::decode_simple(0,0xc000|(r.code<<6)).sustain.rate==r.exponential,"packed exponential rate edge");
    }
    const Rate releases[]{{0,0x10000000,0x7fffffff},{1,0x08000000,0x40000000},{27,2,16},{28,1,8},{29,1,4},{30,E::maximum,2},{31,0,0}};
    for(const auto &r:releases){
        check(E::decode_simple(0,r.code).release==E::Segment{C::decrease,r.linear},"linear release special encodings");
        check(E::decode_simple(0,32|r.code).release==E::Segment{C::exponential_decrease,r.exponential},"exponential release special encodings");
    }
    for(unsigned level=0;level<16;++level)check(E::decode_simple(level,0).sustain_level==(level+1)*0x04000000u,"all packed sustain levels");
    for(unsigned mode=0;mode<4;++mode)check(static_cast<unsigned>(E::decode_simple(0,mode<<14).sustain.curve)==mode,"all packed sustain modes");
    for(unsigned decay=0;decay<16;++decay){
        const auto p=E::decode_simple(decay<<4,0);check(p.decay.rate==(decay?0x80000000u/(1u<<decay):0x7fffffff),"all packed decay encodings");
    }
    // Exercise every low-word combination of each independently packed word.
    for(unsigned word=0;word<=0xffff;++word){
        E e;e.simple(word,0);check(e.status().configured,"all first-word encodings configure");
        const auto prior=e;bool refused=false;
        try{e.simple(0,word);}catch(const std::runtime_error &){refused=true;}
        check(refused==bool(word&0x2000),"all second-word encodings obey reserved bit");
        if(refused)check(e==prior,"every reserved-bit refusal preserves existing envelope");
    }
    for(unsigned mask=0;mask<16;++mask){
        E e;e.configure(base());e.key_on();e.heights(64);const auto state=e.status();
        std::array<unsigned,4> values{10,20,30,40};e.rates(mask|0xabc00000,values);
        const auto changed=segments(e.parameters()),original=segments(base());
        for(unsigned i=0;i<4;++i)check(changed[i].rate==((mask&(1u<<i))?values[i]:original[i].rate),"rate mask updates selected stages only");
        check(e.status()==state && e.parameters().sustain_level==100,"masked rate update preserves live phase/height/level");
        const std::array<unsigned,4> modes{0x80000002,0x80000003,0x80000004,0x80000005};e.modes(mask,modes);
        const auto updated=segments(e.parameters());
        for(unsigned i=0;i<4;++i)check(updated[i].curve==((mask&(1u<<i))?static_cast<C>(i+2):original[i].curve),"mode masks and ignored mode sign bit");
        check(e.status()==state,"mode update preserves live envelope state");
        auto selected_values=values;auto selected_modes=modes;
        for(unsigned i=0;i<4;++i)if(!(mask&(1u<<i))){selected_values[i]=0xffffffff;selected_modes[i]=0xffffffff;}
        const auto prior=e;e.rates(mask,selected_values);e.modes(mask,selected_modes);check(e==prior,"invalid unselected arguments are ignored, including mask zero");
    }
    {
        E e;e.simple(0x8105,0x412a);e.key_on();e.heights(64);const auto before=e;
        rejects([&]{e.rates(9,{123,0,0,0xffffffff});},"late invalid selected rate refuses");check(e==before,"rate update cannot partially commit attack");
        rejects([&]{e.modes(9,{2,0,0,2});},"late invalid selected release mode refuses");check(e==before,"mode update cannot partially commit attack");
        rejects([&]{e.simple(0,0x2000);},"reserved packed bit refuses active update");check(e==before,"bad packed update preserves all live state");
        rejects([&]{e.sustain_level(E::maximum+1);},"out-of-domain sustain refuses");check(e==before,"invalid sustain preserves state");
        const auto state=e.status();e.sustain_level(E::maximum);check(e.status()==state && e.parameters().sustain_level==E::maximum,"valid sustain update preserves phase and height");
        e.simple(0xffff,0xdfff);check(e.status()==state && e.parameters()==vectors[1].expected,"packed update preserves live phase/height");
        E empty;rejects([&]{empty.rates(15,{1,2,3,4});},"masked controls need explicit initial parameters");
        rejects([&]{empty.modes(0,{0,0,0,0});},"unconfigured zero mask does not invent defaults");
    }
    {
        psprecomp::Runtime rt;auto &mem=rt.memory();constexpr unsigned src=0x08820000,vag=0x08821000,out=0x08830000;
        mem.store16(src,32767);M m;m.configure(mem,0,src,1,0);m.envelope_simple(0,0,0);
        m.envelope_rates(0,15,{E::maximum,0,0,E::maximum/4});m.envelope_modes(0,15,{0,1,1,1});m.envelope_sustain(0,0);
        m.start(0);m.render_enveloped(mem,{out,64});
        m.envelope_rates(0,8,{0xffffffff,0xffffffff,0xffffffff,E::maximum/2});m.release(0);m.render_enveloped(mem,{out,64});
        check(mem.load16(out)==32767 && mem.load16(out+4)==16384 && mem.load16(out+8)==0 && m.status(0).ended,"masked release rate changes real rendered PCM and completion");
        for(unsigned b=0;b<2;++b){mem.store8(vag+b*16,0x10);mem.store8(vag+b*16+1,b?3:6);for(unsigned i=2;i<16;++i)mem.store8(vag+b*16+i,0x01);}
        m.configure_vag(mem,31,vag,32,true);m.envelope_simple(31,0,0);m.start(31);m.render_enveloped(mem,{out,64});
        auto control=m;const auto state=m.envelope_status(31);m.envelope_simple(31,0xffff,0xdfff);control.envelope(31,vectors[1].expected);
        check(m.envelope_status(31)==state && m.status(31).cursor==31,"packed live update does not rewind VAG or envelope");
        m.render_enveloped(mem,{out,64});control.render_enveloped(mem,{out+1024,64});
        for(unsigned i=0;i<256;++i)check(mem.load8(out+i)==mem.load8(out+1024+i),"packed control output equals equivalent explicit parameters");
        check(m==control,"packed control preserves complete decoder/envelope state equivalence");
        const auto prior=m;const auto bytes=mem.bytes();const std::vector<std::uint8_t> saved(bytes.begin(),bytes.end());
        rejects([&]{m.envelope_rates(31,9,{123,0,0,0xffffffff});},"late bad voice control refuses");
        rejects([&]{m.envelope_simple(31,0,0x2000);},"reserved live packed voice control refuses");
        check(m==prior && std::equal(saved.begin(),saved.end(),mem.bytes().begin()),"voice control failures preserve full mixer and RAM");
        M manual;manual.configure(mem,0,src,1,0);manual.start(0);const auto old=manual;
        rejects([&]{manual.envelope_simple(0,0,0);},"cannot attach packed envelope halfway through manual playback");check(manual==old,"ownership refusal preserves source");
    }
    std::cout<<"SAS envelope controls passed: packed vectors/all low words, rate/release edges, all masks, selected validation, live PCM/VAG updates and full-state preservation\n";
}catch(const std::exception &e){std::cerr<<"ENVELOPE CONTROL TEST FAILURE: "<<e.what()<<'\n';return 1;}}
