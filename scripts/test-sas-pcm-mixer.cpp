#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
using Mixer=ff4::SasPcmMixer;
static constexpr std::uint32_t source=0x08820000,second=0x08821000,out=0x08830000;
static void put(psprecomp::GuestMemory &memory,std::uint32_t address,std::span<const std::int16_t> samples){
    for(std::size_t i=0;i<samples.size();++i)memory.store16(address+i*2,std::bit_cast<std::uint16_t>(samples[i]));
}
static std::int16_t at(const psprecomp::GuestMemory &memory,std::uint32_t address){return std::bit_cast<std::int16_t>(memory.load16(address));}
static auto envelope(unsigned frames){return std::vector<std::uint32_t>(Mixer::voice_count*frames,Mixer::envelope_max);}
static auto bytes(const psprecomp::GuestMemory &memory){const auto b=memory.bytes();return std::vector<std::uint8_t>(b.begin(),b.end());}
int main(){
    try {
        psprecomp::Runtime rt;auto &memory=rt.memory();
        const std::array<std::int16_t,4> a{4096,-8192,16384,-32768},b{1024,2048,-4096,8192};
        put(memory,source,a);put(memory,second,b);
        {
            Mixer mix;mix.configure(memory,0,source,4);mix.configure(memory,1,second,4);
            mix.volume(0,{4096,2048,0,0});mix.start(0);mix.start(1);
            memory.store32(out-4,0xdeadbeef);memory.store32(out+256,0xcafebabe);
            mix.render(memory,{out,64},envelope(64));
            const std::array<std::int16_t,8> expected{5120,3072,-6144,-2048,12288,4096,-24576,-8192};
            for(unsigned i=0;i<128;++i)check(at(memory,out+i*2)==(i<8?expected[i]:0),"exact two-voice stereo values/end padding");
            check(memory.load32(out-4)==0xdeadbeef && memory.load32(out+256)==0xcafebabe,"output canaries preserved");
            check(mix.status(0).cursor==4 && mix.status(0).ended && !mix.status(0).playing && mix.status(1).ended,"finite sources end at real sample boundary");
            for(unsigned i=0;i<4;++i)check(at(memory,source+i*2)==a[i] && at(memory,second+i*2)==b[i],"source preservation");
        }
        {
            Mixer mix;mix.configure(memory,0,source,4,1);mix.start(0);mix.render(memory,{out,64},envelope(64));
            for(unsigned i=0;i<64;++i)check(at(memory,out+i*4)==a[i?1+(i-1)%3:0],"PCM loop starts at actual requested sample");
            check(mix.status(0).cursor==1 && mix.status(0).playing && !mix.status(0).ended,"loop cursor and end state");
            mix.pause(0,true);const auto paused=mix.statuses();mix.render(memory,{out,64},envelope(64));
            check(mix.statuses()==paused,"pause freezes voice cursor/state");
            for(unsigned i=0;i<128;++i)check(at(memory,out+i*2)==0,"paused voice contributes no output");
            mix.pause(0,false);mix.render(memory,{out,64},envelope(64));check(at(memory,out)==a[1],"resume continues rather than restarts");
            mix.stop(0);mix.start(0);mix.render(memory,{out,64},envelope(64));check(at(memory,out)==a[0],"explicit restart rewinds source");
        }
        {
            Mixer full,split;
            for(auto *mix:{&full,&split}){
                mix->configure(memory,0,source,4,1);mix->configure(memory,1,second,4,0);
                mix->volume(1,{512,1024,0,0});mix->start(0);mix->start(1);
            }
            auto all=envelope(128),first=envelope(64),last=envelope(64);
            for(unsigned i=0;i<128;++i){all[i]=(i%4)*(Mixer::envelope_max/4);all[128+i]=std::uint64_t(i)*Mixer::envelope_max/127;}
            for(unsigned voice=0;voice<32;++voice)for(unsigned i=0;i<64;++i){
                first[voice*64+i]=all[voice*128+i];last[voice*64+i]=all[voice*128+64+i];
            }
            full.render(memory,{out,128},all);
            split.render(memory,{out+1024,64},first);split.render(memory,{out+1280,64},last);
            for(unsigned i=0;i<512;++i)check(memory.load8(out+i)==memory.load8(out+1024+i),"one grain versus split grains must agree");
            check(full.statuses()==split.statuses(),"grain-independent cursor state");
            split.pause(0,true);check(!full.status(0).paused,"mixer instances isolate state");
        }
        {
            Mixer mix;mix.configure(memory,0,source,4);mix.volume(0,{4096,-4096,2048,1024});mix.start(0);
            mix.render(memory,{out,64,Mixer::Layout::raw_four_planes},envelope(64));
            for(unsigned bus=0;bus<4;++bus)for(unsigned frame=0;frame<64;++frame){
                const std::array gain{4096,-4096,2048,1024};
                const auto value=frame<4?(std::int64_t(a[frame])*gain[bus])>>12:0;
                check(at(memory,out+(bus*64+frame)*2)==std::clamp<std::int64_t>(value,-32768,32767),"raw dry-L/R/send-L/R plane order and signed gain");
            }
        }
        {
            Mixer mix;const std::array<std::int16_t,2> tiny{-1,1};put(memory,second,tiny);
            mix.configure(memory,0,second,2);mix.volume(0,{2048,4096,0,0});mix.start(0);
            auto e=envelope(64);e[1]=Mixer::envelope_max/2;mix.render(memory,{out,64},e);
            check(at(memory,out)==-1 && at(memory,out+2)==-1 && at(memory,out+4)==0 && at(memory,out+6)==1,"separate rounded envelope sample and signed channel scaling");
            mix.stop(0);mix.start(0);auto muted=envelope(64);std::fill(muted.begin(),muted.end(),0);
            mix.render(memory,{out,64},muted);check(mix.status(0).ended,"zero envelope mutes without freezing source");
            for(unsigned i=0;i<128;++i)check(at(memory,out+i*2)==0,"zero envelope has no invented attack ramp");
        }
        {
            Mixer mix;const std::array<std::int16_t,1> peak{32767};put(memory,second,peak);
            for(unsigned i=0;i<32;++i){mix.configure(memory,i,second,1,0);mix.start(i);}
            mix.render(memory,{out,64},envelope(64));for(unsigned i=0;i<128;++i)check(at(memory,out+i*2)==32767,"32-voice accumulation saturates without overflow");
            for(unsigned i=0;i<32;++i)mix.volume(i,{-4096,-4096,0,0});
            mix.render(memory,{out,64},envelope(64));for(unsigned i=0;i<128;++i)check(at(memory,out+i*2)==-32768,"negative saturation");
        }
        {
            Mixer mix;mix.configure(memory,0,source,4);mix.start(0);
            for(unsigned i=0;i<64;++i){memory.store16(out+i*4,1000);memory.store16(out+i*4+2,std::bit_cast<std::uint16_t>(std::int16_t(-2000)));}
            mix.render(memory,{out,64,Mixer::Layout::stereo_dry,true,2048,4096},envelope(64));
            check(at(memory,out)==4596 && at(memory,out+2)==2096 && at(memory,out+4*4)==500 &&
                  at(memory,out+4*4+2)==-2000,"existing stereo input is scaled and added");
        }
        for(unsigned fault=0;fault<12;++fault){
            Mixer mix;mix.configure(memory,0,source,4,1);mix.start(0);
            auto output=Mixer::Output{out,64};auto e=envelope(64);
            if(fault==0)output.frames=63;
            if(fault==1)output.frames=2112;
            if(fault==2)e.pop_back();
            if(fault==3)e.back()=Mixer::envelope_max+1;
            if(fault==4)output.address=0xfffffff0;
            if(fault==5){mix.configure(memory,31,second,1,0);mix.start(31);output.address=second|0x80000000;}
            if(fault==6){output.layout=Mixer::Layout::raw_four_planes;output.include_input=true;}
            if(fault==7)output.input_left=4097;
            if(fault==8){mix.configure(memory,31,second,1,0);mix.volume(31,{4096,4096,1,0});mix.start(31);}
            if(fault==9)output.layout=static_cast<Mixer::Layout>(99);
            if(fault==10)output.address=out+1;
            if(fault==11)output.address=0x04200000;
            const auto before=bytes(memory);const auto state=mix.statuses();bool refused=false;
            try{mix.render(memory,output,e);}catch(const std::runtime_error &){refused=true;}
            check(refused && bytes(memory)==before && mix.statuses()==state,"invalid render must preserve all RAM and voice positions");
        }
        {
            Mixer mix;mix.configure(memory,0,source,4);
            for(unsigned fault=0;fault<6;++fault){
                const auto state=mix.statuses();bool refused=false;
                try{
                    if(fault==0)mix.configure(memory,32,source,4);
                    if(fault==1)mix.configure(memory,0,source,0);
                    if(fault==2)mix.configure(memory,0,source,4,4);
                    if(fault==3)mix.configure(memory,0,source,4,-2);
                    if(fault==4)mix.volume(0,{123,456,789,4097});
                    if(fault==5)mix.configure(memory,0,0x04000000,4);
                }catch(const std::runtime_error &){refused=true;}
                check(refused && mix.statuses()==state,"invalid control call preserves state");
            }
            mix.start(0);const auto state=mix.statuses();bool refused=false;
            try{mix.configure(memory,0,second,1);}catch(const std::runtime_error &){refused=true;}
            check(refused && mix.statuses()==state,"active source replacement refuses without cursor reset");
            mix.render(memory,{out,64},envelope(64));check(at(memory,out)==a[0],"invalid source/volume changes must not corrupt prior configuration");
        }
        std::cout << "SAS PCM backend: exact stereo/raw buses, 32-voice saturation, envelope gains, loop/pause/restart, split-grain and instance isolation passed\n";
        std::cout << "Twelve full-RAM/cursor render refusals and control/source preservation passed\n";
        std::cout << "PCM tests use explicit heights; owned envelopes/VAG have separate tests. No PSP SAS import/provider, reverb or game audio output\n";
    }catch(const std::exception &error){std::cerr << error.what() << '\n';return 1;}
}
