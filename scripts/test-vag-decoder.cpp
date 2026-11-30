#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <iostream>
using Mixer=ff4::SasPcmMixer;
static constexpr std::uint32_t src=0x08820000,expanded=0x08822000,out=0x08830000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
template<class F> static void rejects(F action,const char *why){
    bool threw=false;try{action();}catch(const std::runtime_error &){threw=true;}check(threw,why);
}
static void block(psprecomp::GuestMemory &m,std::uint32_t at,unsigned header,unsigned flags,unsigned data=0){
    m.store8(at,header);m.store8(at+1,flags);for(unsigned i=2;i<16;++i)m.store8(at+i,data);
}
static auto envelopes(unsigned frames){return std::vector<std::uint32_t>(32*frames,Mixer::envelope_max);}
static auto snapshot(const psprecomp::GuestMemory &m){const auto b=m.bytes();return std::vector<std::uint8_t>(b.begin(),b.end());}
static auto sample(const psprecomp::GuestMemory &m,unsigned frame){return std::bit_cast<std::int16_t>(m.load16(out+frame*4));}
int main(){try{
    psprecomp::Runtime rt;auto &m=rt.memory();
    // First residuals 3*4096, 2*4096, 3*4096. Selected published PSP
    // sascore/vag predictor results, before its separate key-on/pitch delay.
    const std::array<std::array<int,3>,5> golden{{{12288,8192,12288},{12288,19712,30768},
        {12288,30272,32767},{12288,27008,32767},{12288,31616,32767}}};
    for(unsigned predictor=0;predictor<5;++predictor){
        block(m,src,predictor<<4,0,0x33);m.store8(src+2,0x23);
        ff4::VagDecoder d;d.configure(m,src,16,false);
        for(auto expected:golden[predictor])check(d.next(m)==expected,"published predictor/nibble/saturation values");
    }
    for(unsigned shift=0;shift<16;++shift){
        block(m,src,shift,0,0);m.store8(src+2,0x87);
        ff4::VagDecoder d;d.configure(m,src,16,false);
        check(d.next(m)==(28672>>shift) && d.next(m)==(-32768>>shift),"all shift factors and signed nibbles");
    }
    block(m,src,0x10,0);m.store8(src+2,0x0f);
    ff4::VagDecoder negative;negative.configure(m,src,16,false);
    for(int expected:{-4096,-3840,-3600,-3375,-3165})check(negative.next(m)==expected,"negative predictor uses floor shift, without added rounding bias");
    for(unsigned i=5;i<28;++i)check(negative.next(m).has_value(),"exact 28-sample block extent");
    check(negative.ended(),"finite extent ends after final sample");const auto end=negative;
    for(unsigned i=0;i<4;++i)check(!negative.next(m) && negative==end,"stable genuine EOF");
    negative.restart();check(negative.next(m)==-4096,"restart clears decoder history");
    block(m,src,0x40,0,0x88);negative.configure(m,src,16,false);
    for(unsigned i=0;i<28;++i)check(negative.next(m)==-32768,"negative predictor saturation");
    {
        block(m,src,0,0,0x11);block(m,src+16,0xff,7,0xff);block(m,src+32,0xff,0xff);
        ff4::VagDecoder d;d.configure(m,src,48,true);
        for(unsigned i=0;i<28;++i)check(d.next(m)==4096,"samples before marker");
        check(!d.next(m) && d.ended(),"stop marker contributes no samples and does not read following garbage");
        block(m,src,0,0,0x11);d.configure(m,src,16,true);
        for(unsigned i=0;i<28;++i)check(d.next(m)==4096,"loop-enabled finite source");
        check(!d.next(m),"loop permission alone does not invent loop-end flag");
    }
    {
        // Compare a looping predictor stream against the same encoded blocks
        // physically unrolled. Rewinding must preserve the running history.
        block(m,src,0x10,0);m.store8(src+2,0x0f);
        block(m,src+16,0x10,6);block(m,src+32,0x10,3);
        for(unsigned b=0;b<9;++b){
            const auto from=src+(b?16+((b-1)%2)*16:0);
            for(unsigned i=0;i<16;++i)m.store8(expanded+b*16+i,m.load8(from+i));
            m.store8(expanded+b*16+1,0);
        }
        ff4::VagDecoder loop,flat;loop.configure(m,src,48,true);flat.configure(m,expanded,144,false);
        for(unsigned i=0;i<252;++i)check(loop.next(m)==flat.next(m),"loop start marker and preserved predictor history match unrolled stream");
        check(!loop.ended() && flat.ended(),"loop state differs from finite unrolled extent");
        block(m,src,0,3,0x21);loop.configure(m,src,16,true);
        for(unsigned i=0;i<100;++i)check(loop.next(m)==(i%2?8192:4096),"default loop start is first block");
        loop.configure(m,src,16,false);for(unsigned i=0;i<28;++i)check(loop.next(m).has_value(),"disabled loop still decodes its block");
        check(!loop.next(m),"disabled flag-three loop ends at extent");
        block(m,src,0,3,0x21);block(m,src+16,0xff,0xff,0xff);
        loop.configure(m,src,32,false);for(unsigned i=0;i<28;++i)check(loop.next(m).has_value(),"multi-block flag-three decodes its 28 samples");
        check(loop.ended() && !loop.next(m),"multi-block flag-three with loop==false ends before trailing garbage");
        for(unsigned b=0;b<16;++b)block(m,src+b*16,0,0,0x11);
        block(m,src+16*16,0xff,7,0xff);
        ff4::VagDecoder aligned;aligned.configure(m,src,17*16,false);
        for(unsigned i=0;i<16*28;++i)check(aligned.next(m)==4096,"grain-aligned blocks before flags==7");
        check(aligned.ended() && !aligned.next(m),"grain-aligned flags==7 ends immediately on final sample of preceding block");
    }
    {
        ff4::VagDecoder d;rejects([&]{d.next(m);},"unconfigured decoder rejects");
        block(m,src,0,0);d.configure(m,src,16,false);const auto prior=d;
        for(auto length:{0u,1u,17u,0x2000010u}){
            rejects([&]{d.configure(m,src,length,false);},"invalid encoded length rejects");check(d==prior,"bad configuration preserves decoder");
        }
        rejects([&]{d.configure(m,src+1,16,false);},"unaligned source rejects");
        rejects([&]{d.configure(m,0xfffffff0,32,false);},"invalid guest range rejects");
        rejects([&]{d.configure(m,0x04000000,16,false);},"VRAM is explicitly outside supported source memory");
        check(d==prior,"bad range preserves decoder");
        for(unsigned header:{0x50u,0xf0u}){
            m.store8(src,header);const auto before=d;rejects([&]{d.next(m);},"unsupported predictor rejects");check(d==before,"predictor failure preserves hidden state");
        }
        m.store8(src,0);
        for(unsigned flags:{1u,2u,4u,5u,0x41u,0xffu}){
            m.store8(src+1,flags);const auto before=d;rejects([&]{d.next(m);},"unsupported flags reject");check(d==before,"flag failure preserves hidden state");
        }
        m.store8(src+1,0);check(d.next(m)==0,"decoder can retry repaired live guest block");
    }
    {
        block(m,src,0x10,6,0x01);block(m,src+16,0x10,3,0);
        Mixer full,split;for(auto *mix:{&full,&split}){mix->configure_vag(m,0,src,32,true);mix->start(0);}
        full.render(m,{out,128},envelopes(128));const auto reference=snapshot(m);
        split.render(m,{out,64},envelopes(64));split.render(m,{out+256,64},envelopes(64));
        for(unsigned i=0;i<512;++i)check(m.load8(out+i)==reference[out+i-psprecomp::GuestMemory::kPhysicalBase],"VAG full versus split grain output");
        check(full.statuses()==split.statuses() && full.status(0).cursor==128,"VAG grain-independent source state");
        split.pause(0,true);const auto paused=split.statuses();split.render(m,{out,64},envelopes(64));
        check(split.statuses()==paused,"VAG pause freezes cursor and decoder");
        for(unsigned i=0;i<64;++i)check(sample(m,i)==0,"paused VAG contributes no samples");
        split.pause(0,false);full.render(m,{out+1024,64},envelopes(64));split.render(m,{out,64},envelopes(64));
        for(unsigned i=0;i<256;++i)check(m.load8(out+i)==m.load8(out+1024+i),"VAG resume preserves hidden state");
        split.stop(0);split.start(0);split.render(m,{out,64},envelopes(64));
        for(unsigned i=0;i<256;++i)check(m.load8(out+i)==reference[out+i-psprecomp::GuestMemory::kPhysicalBase],"VAG restart rewinds history and cursor");
    }
    {
        block(m,src,0,0,0x11);block(m,src+16,0xff,7);
        Mixer mix;mix.configure_vag(m,0,src,32);mix.start(0);mix.render(m,{out,64},envelopes(64));
        for(unsigned i=0;i<64;++i)check(sample(m,i)==(i<28?4096:0),"VAG real EOF padding only");
        check(mix.status(0).cursor==28 && mix.status(0).ended && !mix.status(0).playing,"VAG marker sets source end state");
    }
    {
        block(m,src,0x10,0,0x01);block(m,src+16,0x10,0);block(m,src+32,0xf0,0);
        m.store16(expanded,1234);
        Mixer mix,control;
        for(auto *candidate:{&mix,&control}){
            candidate->configure(m,0,expanded,1,0);candidate->configure_vag(m,31,src,48);candidate->start(0);candidate->start(31);
        }
        const auto ram=snapshot(m);const auto statuses=mix.statuses();
        rejects([&]{mix.render(m,{out,64},envelopes(64));},"late corrupt block in last voice must reject whole grain");
        check(snapshot(m)==ram && mix.statuses()==statuses,"late VAG error preserves all RAM and visible voice states");
        m.store8(src+32,0x10);mix.render(m,{out,64},envelopes(64));control.render(m,{out+1024,64},envelopes(64));
        for(unsigned i=0;i<256;++i)check(m.load8(out+i)==m.load8(out+1024+i),"retry after failure preserves earlier PCM and VAG hidden history");
        check(mix.statuses()==control.statuses(),"retry state equals untouched control");
        mix.stop(31);mix.configure_vag(m,31,src|0x40000000,48,true);mix.start(31);
        const auto alias_ram=snapshot(m);const auto alias_states=mix.statuses();
        rejects([&]{mix.render(m,{src,64},envelopes(64));},"aliased encoded source/output must reject");
        check(snapshot(m)==alias_ram && mix.statuses()==alias_states,"encoded alias refusal preserves RAM/state");
        rejects([&]{mix.configure_vag(m,31,src,16);},"active VAG replacement rejects");
        check(mix.statuses()==alias_states,"active replacement preserves prior state");
    }
    std::cout<<"VAG decoder/mixer tests passed: predictors, shifts, signed rounding, loops/history, EOF, grains, pause/restart and transactional failures\n";
    return 0;
}catch(const std::exception &e){std::cerr<<"VAG TEST FAILURE: "<<e.what()<<'\n';return 1;}}
