#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <iostream>
using M=ff4::SasPcmMixer;using E=ff4::SasEnvelope;using C=E::Curve;using P=E::Phase;
static constexpr unsigned pcm=0x08820000,vag=0x08821000,out=0x08830000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
template<class F>static void rejects(F action,const char *why){bool threw=false;try{action();}catch(const std::runtime_error &){threw=true;}check(threw,why);}
static E::Parameters flat(){return {{C::increase,E::maximum},{C::decrease,0},{C::decrease,0},{C::decrease,E::maximum/4},0};}
static void block(psprecomp::GuestMemory &m,unsigned at,unsigned header,unsigned flags,unsigned data){
    m.store8(at,header);m.store8(at+1,flags);for(unsigned i=2;i<16;++i)m.store8(at+i,data);
}
static auto ram(const psprecomp::GuestMemory &m){auto bytes=m.bytes();return std::vector<std::uint8_t>(bytes.begin(),bytes.end());}
static auto at(const psprecomp::GuestMemory &m,unsigned frame){return std::bit_cast<std::int16_t>(m.load16(out+frame*4));}
static void same_output(const psprecomp::GuestMemory &m,unsigned a,unsigned b,unsigned bytes){
    for(unsigned i=0;i<bytes;++i)check(m.load8(a+i)==m.load8(b+i),"rendered outputs differ");
}
int main(){try{
    psprecomp::Runtime rt;auto &mem=rt.memory();
    for(unsigned i=0;i<4;++i)mem.store16(pcm+i*2,(i+1)*1000);
    {
        M m;m.configure(mem,0,pcm,4,0);m.envelope(0,flat());m.start(0);
        mem.store32(out-4,0xdeadbeef);mem.store32(out+256,0xcafebabe);
        m.render_enveloped(mem,{out,64});
        for(unsigned i=0;i<64;++i)check(at(mem,i)==(i<=32?0:int((i-32)%4+1)*1000),"PCM start holds source during delay, then current envelope scales real samples");
        check(m.status(0).cursor==0 && m.status(0).playing && m.envelope_status(0).phase==P::decay,"PCM loop and envelope remain active");
        check(mem.load32(out-4)==0xdeadbeef && mem.load32(out+256)==0xcafebabe,"owned render output canaries");
        m.release(0);m.render_enveloped(mem,{out,64});
        const int release[]{1000,1500,1500,1000};
        for(unsigned i=0;i<64;++i)check(at(mem,i)==(i<4?release[i]:0),"release finishes looping source after four real envelope steps");
        check(m.status(0).ended && !m.status(0).playing && m.envelope_status(0).phase==P::off,"release and source share final off state");
        rejects([&]{m.release(0);},"release of ended voice refuses");
        m.start(0);m.render_enveloped(mem,{out,64});check(at(mem,33)==2000,"owned restart resets source and envelope delay");
    }
    {
        M m;m.configure(mem,0,pcm,2);m.envelope(0,flat());m.start(0);m.render_enveloped(mem,{out,64});
        for(unsigned i=0;i<64;++i)check(at(mem,i)==(i==33?2000:0),"finite PCM genuinely ends during attack/decay");
        check(m.status(0).cursor==2 && m.status(0).ended && m.envelope_status(0).phase==P::off && !m.envelope_status(0).raw_height,"PCM EOF clears envelope");
        const auto ended=m;m.render_enveloped(mem,{out,64});check(m==ended,"ended envelope never advances again");
    }
    {
        block(mem,vag,0,0,0x11);block(mem,vag+16,0xff,7,0xff);
        M m;m.configure_vag(mem,0,vag,32);m.envelope(0,flat());m.start(0);m.render_enveloped(mem,{out,64});
        for(unsigned i=0;i<64;++i)check(at(mem,i)==(i>=33 && i<61?4096:0),"VAG start delay, real marker EOF and padding");
        check(m.status(0).cursor==28 && m.status(0).ended && m.envelope_status(0).phase==P::off,"VAG EOF clears source/envelope together");
        m.configure_vag(mem,0,vag,16);m.envelope(0,flat());m.start(0);m.render_enveloped(mem,{out,64});
        check(m.status(0).ended && m.envelope_status(0).phase==P::off,"VAG extent EOF also clears envelope");
    }
    {
        block(mem,vag,0x10,6,0x01);block(mem,vag+16,0x10,3,0);
        M m;m.configure_vag(mem,0,vag,32,true);m.envelope(0,flat());m.start(0);m.pause(0,true);
        const auto waiting=m;m.render_enveloped(mem,{out,64});check(m==waiting,"pause during delay freezes source, decoder and envelope");
        for(unsigned i=0;i<64;++i)check(!at(mem,i),"paused delay contributes silence");
        m.pause(0,false);m.render_enveloped(mem,{out,64});M uninterrupted=m;
        m.pause(0,true);const auto paused=m;m.render_enveloped(mem,{out,64});check(m==paused,"pause freezes partially buffered VAG and envelope");
        m.pause(0,false);m.render_enveloped(mem,{out,64});uninterrupted.render_enveloped(mem,{out+1024,64});
        same_output(mem,out,out+1024,256);check(m==uninterrupted,"resume matches uninterrupted full hidden state");
        m.pause(0,true);m.release(0);const auto releasing=m;m.render_enveloped(mem,{out,64});check(m==releasing,"key-off control while paused does not advance release");
        m.pause(0,false);m.render_enveloped(mem,{out,64});check(m.status(0).ended && m.envelope_status(0).phase==P::off,"unpaused VAG release terminates real loop");
        m.start(0);m.pause(0,true);m.release(0);m.pause(0,false);m.render_enveloped(mem,{out,64});
        check(m.status(0).cursor==1 && m.status(0).ended,"key-off during start delay cancels pending start and releases from zero");
    }
    {
        // Predictor 1 builds history; byte-for-byte hidden-state and PCM
        // comparisons catch a restart that only resets the public cursor.
        block(mem,vag,0x10,6,0x01);block(mem,vag+16,0x10,3,0);
        for(unsigned advanced:{0u,64u,192u}){
            M m;m.configure_vag(mem,0,vag,32,true);auto parameters=flat();
            parameters.release.rate=E::maximum/4096;m.envelope(0,parameters);m.volume(0,{2048,-1024,0,0});
            m.configure(mem,1,pcm,4,0);m.envelope(1,flat());m.pause(1,true);
            m.start(0);const auto fresh=m;
            if(advanced)m.render_enveloped(mem,{out,advanced});
            m.release(0);
            if(advanced){m.render_enveloped(mem,{out,64});check(m.envelope_status(0).raw_height>0,"test must still be releasing");}
            const auto memory=ram(mem);m.restart_released_vag(0);
            check(m==fresh && ram(mem)==memory,"release restart resets decoder history/buffer/loop/envelope while preserving controls/other voices/RAM");
            auto reference=fresh;m.render_enveloped(mem,{out,128});reference.render_enveloped(mem,{out+1024,128});
            same_output(mem,out,out+1024,512);check(m==reference,"release restart must repeat actual predictor PCM and full hidden state");
            check(at(mem,33)!=0,"restart comparison must contain real nonzero audio");
        }
        M m;
        auto refusal=[&](unsigned voice){const auto before=m;const auto memory=ram(mem);
            rejects([&]{m.restart_released_vag(voice);},"unsupported release restart must refuse");
            check(m==before && ram(mem)==memory,"release restart refusal changes no state or RAM");};
        refusal(32);refusal(0);
        m.configure_vag(mem,0,vag,32,true);m.start(0);refusal(0); // Manual envelope ownership.
        m.stop(0);m.envelope(0,flat());refusal(0); // Stopped.
        m.start(0);refusal(0); // Already keyed, not releasing.
        m.release(0);m.pause(0,true);refusal(0); // Paused release.
        m.configure(mem,1,pcm,4,0);m.envelope(1,flat());m.start(1);m.release(1);refusal(1); // PCM.
    }
    {
        block(mem,vag,0x20,6,0x12);block(mem,vag+16,0x20,3,0);
        M full;
        for(unsigned i=0;i<32;++i){
            if(i&1)full.configure_vag(mem,i,vag,32,true);else full.configure(mem,i,pcm,4,1);
            auto p=flat();p.attack.rate=E::maximum/4;p.release.rate=E::maximum/8;full.envelope(i,p);
            full.volume(i,{int(16+i),int(32-i),0,0});full.start(i);
        }
        auto split=full;full.render_enveloped(mem,{out,128});split.render_enveloped(mem,{out+1024,64});split.render_enveloped(mem,{out+1280,64});
        same_output(mem,out,out+1024,512);check(full==split,"32 mixed owned voices have grain-independent output and hidden states");
        for(unsigned i=0;i<32;++i){full.release(i);split.release(i);}
        full.render_enveloped(mem,{out,128});split.render_enveloped(mem,{out+1024,64});split.render_enveloped(mem,{out+1280,64});
        same_output(mem,out,out+1024,512);check(full==split,"32 simultaneous releases remain grain-independent");
        for(unsigned i=0;i<32;++i)check(full.status(i).ended && full.envelope_status(i).phase==P::off,"all voices really release");
    }
    {
        block(mem,vag,0x10,0,0x01);block(mem,vag+16,0x10,0,0);block(mem,vag+32,0xf0,0,0);
        M m;m.configure(mem,0,pcm,4,0);m.configure_vag(mem,31,vag,48);
        auto p=flat();p.attack={C::exponential_increase,5};
        for(unsigned i:{0u,31u}){m.envelope(i,p);m.start(i);}
        m.render_enveloped(mem,{out,64});check(m.status(31).cursor==31,"first VAG grain commits before corrupt third block");
        const auto before=m;const auto memory=ram(mem);
        rejects([&]{m.render_enveloped(mem,{out,64});},"later grain corrupt block refuses");
        check(m==before && ram(mem)==memory,"late voice/block failure preserves every decoder/envelope/parameter and all RAM");
        mem.store8(vag+32,0x10);auto control=before;
        m.render_enveloped(mem,{out,64});control.render_enveloped(mem,{out+1024,64});same_output(mem,out,out+1024,256);
        check(m==control,"repaired retry equals untouched control including hidden envelope/decoder state");
    }
    {
        M m;m.configure(mem,0,pcm,4,0);m.envelope(0,flat());m.start(0);m.render_enveloped(mem,{out,64});
        auto update=flat();update.decay.rate=100;const auto state=m.envelope_status(0);m.envelope(0,update);
        check(m.envelope_status(0)==state,"live owned parameter update preserves current height/phase");
        m.render_enveloped(mem,{out,64});check(m.envelope_status(0).raw_height==E::maximum-6400,"live update changes next grain rate");
        const auto before=m;auto bad=flat();bad.release.rate=0xffffffff;
        rejects([&]{m.envelope(0,bad);},"late invalid release parameter refuses");check(m==before,"bad parameter preserves entire mixer");
        const auto memory=ram(mem);
        rejects([&]{m.render_enveloped(mem,{pcm|0x80000000,64});},"aliased output refuses");
        std::vector<std::uint32_t> explicit_heights(32*64,E::maximum);
        rejects([&]{m.render(mem,{out,64},explicit_heights);},"manual render refuses owned envelope voice");
        check(m==before && ram(mem)==memory,"preflight refusals preserve full mixer/RAM");
        rejects([&]{m.configure(mem,0,pcm,1);},"active source replacement refuses");check(m==before,"source refusal preserves envelope configuration too");
        m.stop(0);check(m.envelope_status(0).phase==P::off,"immediate stop clears owned envelope");
        m.configure(mem,0,pcm,4,0);m.start(0);const auto manual=m;
        rejects([&]{m.envelope(0,flat());},"cannot add ownership halfway through manual voice");
        rejects([&]{m.render_enveloped(mem,{out,64});},"owned render refuses voice without envelope");
        rejects([&]{m.release(0);},"unconfigured release refuses");check(m==manual,"ownership refusals preserve full mixer");
        M empty;rejects([&]{empty.envelope(0,flat());},"envelope needs configured source");
        rejects([&]{m.envelope_status(32);},"bad envelope index refuses");
    }
    {
        M m;m.configure(mem,0,pcm,1,0);m.envelope(0,flat());m.volume(0,{4096,2048,1024,-1024});m.start(0);
        m.render_enveloped(mem,{out,64,M::Layout::raw_four_planes});
        const int expected[]{1000,500,250,-250};
        for(unsigned bus=0;bus<4;++bus)check(std::bit_cast<std::int16_t>(mem.load16(out+(bus*64+33)*2))==expected[bus],"owned render routes dry/send raw planes");
        const auto before=m;const auto memory=ram(mem);rejects([&]{m.render_enveloped(mem,{out,64});},"owned dry render cannot hide missing wet processing");
        check(m==before && ram(mem)==memory,"wet refusal preserves all owned state");
    }
    {
        M m;m.configure(mem,0,pcm,4,0);m.configure(mem,31,pcm,1,0);
        m.envelope(0,flat());auto p=flat();p.decay={C::direct,0};p.sustain_level=1;
        p.sustain={C::increase,0x7fffffff};m.envelope(31,p);m.start(0);m.start(31);
        // Advance actual mixed voices near the explicit envelope domain limit.
        // The next grain fails after a valid prefix, after earlier voice work.
        for(unsigned grain=0;grain<2048;++grain)m.render_enveloped(mem,{out,64});
        const auto gap=(std::int64_t{1}<<48)-m.envelope_status(31).raw_height;
        check(gap>std::int64_t{0x7fffffff}*4 && gap<std::int64_t{0x7fffffff}*64,"envelope failure will occur inside next grain");
        const auto before=m;const auto memory=ram(mem);
        rejects([&]{m.render_enveloped(mem,{out,64});},"late owned envelope arithmetic-domain failure refuses");
        check(m==before && ram(mem)==memory,"late envelope failure rolls back all source/envelope state and RAM");
        auto control=before;p.sustain={C::direct,0};m.envelope(31,p);control.envelope(31,p);
        m.render_enveloped(mem,{out,64});control.render_enveloped(mem,{out+1024,64});
        same_output(mem,out,out+1024,256);check(m==control,"repair after envelope failure equals untouched source/envelope control");
    }
    {
        block(mem,vag,0,6,0x11);block(mem,vag+16,0,3,0x11);
        M m;m.configure_vag(mem,0,vag,32,true);
        E::Parameters p{{C::increase,(E::maximum+29)/30},{C::decrease,E::maximum},{C::direct,0},{C::decrease,0},1};
        m.envelope(0,p);m.start(0);check(m.status(0).keyed,"start sets key state");
        m.render_enveloped(mem,{out,64});
        check(m.status(0).playing && m.status(0).keyed && m.envelope_status(0).phase==P::release,"automatic release must not fake key-off");
        const auto automatic=m;const auto memory=ram(mem);
        rejects([&]{m.restart_released_vag(0);},"keyed automatic release must refuse retrigger");
        check(m==automatic && ram(mem)==memory,"automatic-release refusal preserves full state/RAM");
        m.pause(0,true);m.render_enveloped(mem,{out,64});check(m.status(0).keyed,"pause preserves held key");
        m.pause(0,false);auto completed=m;completed.render_enveloped(mem,{out,64});
        check(!completed.status(0).playing && !completed.status(0).keyed,"automatic completion clears key state");
        m.release(0);check(m.status(0).playing && !m.status(0).keyed,"explicit key-off clears key while release plays");
        m.restart_released_vag(0);check(m.status(0).keyed,"release restart sets held key");
        m.stop(0);check(!m.status(0).playing && !m.status(0).keyed,"immediate backend stop clears key");
        m.start(0);m.configure_vag(mem,1,vag,16);m.envelope(1,flat());m.start(1);
        m.render_enveloped(mem,{out,64});check(m.status(1).ended && !m.status(1).keyed,"source EOF clears key state");
    }
    {
        block(mem,vag,0x10,6,0x01);block(mem,vag+16,0x10,3,0);
        block(mem,vag+64,0x10,6,0xff);block(mem,vag+80,0x10,3,0xff);
        for(unsigned mode:{0u,1u,2u}){
            M m;m.configure_vag(mem,0,vag,32,true);auto p=flat();p.release.rate=E::maximum/4096;
            m.envelope(0,p);m.volume(0,{2048,-1024,0,0});m.start(0);m.render_enveloped(mem,{out,64});
            if(mode==1)m.pause(0,true);
            if(mode==2){m.release(0);m.render_enveloped(mem,{out,64});}
            auto expected_status=m.status(0);expected_status.cursor=0;const auto envelope=m.envelope_status(0);const auto memory=ram(mem);
            m.replace_active_vag(mem,0,vag+64,32,true);
            check(m.status(0)==expected_status && m.envelope_status(0)==envelope && ram(mem)==memory,"replacement must preserve key/pause/envelope and reset only source position");
            check(m.matches_vag_source(0,vag+64,32,true),"replacement source identity not committed");
            if(mode==1){const auto paused=m;m.render_enveloped(mem,{out,64});check(m==paused,"paused replacement must not advance");m.pause(0,false);}
            const auto height=m.envelope_status(0).raw_height;
            const auto q15=(height+0x4000)>>15;const auto sample=(-4096*q15+0x4000)>>15;
            m.render_enveloped(mem,{out,64});check(at(mem,0)==(sample*2048>>12),"replacement must decode the new source immediately at existing envelope/gain");
        }
        M m;auto refuse=[&](unsigned voice,unsigned address,unsigned bytes){const auto before=m;const auto memory=ram(mem);
            rejects([&]{m.replace_active_vag(mem,voice,address,bytes,false);},"unsupported source replacement must refuse");
            check(m==before && ram(mem)==memory,"replacement refusal must preserve full state and RAM");};
        refuse(32,vag,32);refuse(0,vag,32);
        m.configure_vag(mem,0,vag,32,true);m.envelope(0,flat());m.start(0);refuse(0,vag+64,32); // Startup handover.
        m.render_enveloped(mem,{out,64});refuse(0,vag+1,32);refuse(0,0x09fffff0,32);refuse(0,vag,17);refuse(0,vag,0);
        m.configure(mem,1,pcm,4,0);m.envelope(1,flat());m.start(1);refuse(1,vag+64,32); // Type change.
        m.configure_vag(mem,2,vag,32,true);m.start(2);refuse(2,vag+64,32); // Manual envelope ownership.
        // A valid replacement buffer can contain unsupported encoded data.
        // Its later decode failure still cannot partly commit a render.
        m.stop(1);m.stop(2);block(mem,vag+128,0x50,0,0);
        m.replace_active_vag(mem,0,vag+128,16,false);const auto before=m;const auto memory=ram(mem);
        rejects([&]{m.render_enveloped(mem,{out,64});},"bad replacement predictor must refuse decoding");
        check(m==before && ram(mem)==memory,"replacement decode failure must preserve complete state and output");
    }
    std::cout<<"Owned SAS voice tests passed: PCM/VAG EOF, active VAG replacement, distinct key/envelope state, start/pause/release/restart, 32 voices, split grains, real sample gains and full-state/RAM rollback\n";
}catch(const std::exception &e){std::cerr<<"OWNED VOICE TEST FAILURE: "<<e.what()<<'\n';return 1;}}
