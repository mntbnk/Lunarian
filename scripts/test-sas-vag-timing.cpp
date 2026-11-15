#include "sas-vag-timing.hpp"
#include "psprecomp/runtime.hpp"
#include <iostream>
using T=ff4::SasUnityVagTiming;using S=ff4::SasCoreServices;using E=ff4::SasEnvelope;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(){try{
    psprecomp::Runtime rt;auto &mem=rt.memory();constexpr unsigned source=0x08850000;
    std::array<std::uint8_t,16> vag{};mem.copy_in(source,vag);
    const T::Clock clock{222,222,111};
    auto make=[&](unsigned grain,unsigned voices){
        S::Core c{{grain,32,0,44100},{}};
        const E::Parameters p{{E::Curve::increase,E::maximum},{E::Curve::decrease,0},{E::Curve::increase,0},{E::Curve::decrease,E::maximum/4},1};
        for(unsigned v=0;v<voices;++v){c.mixer.configure_vag(mem,v,source,16,true);c.mixer.envelope(v,p);c.mixer.start(v);c.vag_sources[v]=true;}
        return c;
    };
    struct Point {unsigned grain,voices,us;};
    const std::array<Point,8> points{{{64,0,141},{64,1,174},{64,32,1190},{512,0,360},{512,1,623},{512,8,2460},{512,32,8757},{2048,32,34700}}};
    for(auto p:points)
        check(T::estimate(make(p.grain,p.voices),clock)==p.us,"reference-model anchor mismatch");
    auto c=make(512,1);check(!T::estimate(c),"unknown clock must not silently assume 222MHz");
    for(auto invalid:std::array<T::Clock,5>{{{0,0,0},{333,333,166},{222,333,111},{222,222,112},{333,222,111}}})
        check(!T::estimate(c,invalid) && !T::profile_token(invalid),"unsupported clock tuple must refuse");
    const auto one=T::estimate(c,clock);c.mixer.volume(0,{0,0,0,0});
    check(T::estimate(c,clock)==one,"silent/muted playing voices still cost modeled decoding time");
    c.mixer.release(0);check(T::estimate(c,clock)==one && !c.mixer.status(0).keyed,"release tails must remain counted while playing");
    c.mixer.pause(0,true);check(T::estimate(c,clock)==360,"paused voice must not contribute active cost");
    c.mixer.pause(0,false);c.mixer.stop(0);check(T::estimate(c,clock)==360,"ended source must not contribute active cost");
    c=make(512,1);const auto valid=c;
    c.controls[0].pitch=2048;check(!T::estimate(c,clock),"resampled voices are outside unity timing model");c=valid;
    c.vag_sources[0]=false;check(!T::estimate(c,clock),"unowned active source must refuse timing estimate");c=valid;
    c.effects.wet=true;check(!T::estimate(c,clock),"unsupported effect state must refuse");c=valid;
    for(auto grain:{0u,63u,96u,2112u}){c.settings.grain=grain;check(!T::estimate(c,clock),"unsupported grain must refuse");}c=valid;
    c.settings.sample_rate=48000;check(!T::estimate(c,clock),"unsupported sample rate must refuse");c=valid;
    c.settings.output_mode=2;check(!T::estimate(c,clock),"unsupported output mode must refuse");c=valid;
    c.settings.output_mode=1;check(T::estimate(c,clock)==one,"supported raw bus mode uses the same reference work estimate");
    std::uint64_t last=0;
    for(unsigned voices=0;voices<=32;++voices){const auto us=T::estimate(make(512,voices),clock);check(us && *us>last,"cost must grow with independently active voices");last=*us;}
    std::cout<<"Unity VAG reference-timing tests passed: explicit 222MHz tuple, numerical anchors/range, pause/release/mute work, monotonic voices and unsupported-domain refusals\n";
    std::cout<<"This verifies the stated model, not PSP hardware timing; clock scaling, non-VAG/effects and Media Engine competition remain unsupported\n";
}catch(const std::exception &e){std::cerr<<"SAS VAG TIMING FAILURE: "<<e.what()<<'\n';return 1;}}
