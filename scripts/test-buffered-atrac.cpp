#include "buffered-atrac-track.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
using Bytes=std::vector<std::uint8_t>;
static void put(Bytes &b,unsigned at,unsigned value,unsigned size=4){for(unsigned i=0;i<size;++i)b.at(at+i)=(value>>(i*8))&255;}
static unsigned chunk(Bytes &b,const char *id,unsigned size){unsigned at=b.size();b.resize(at+8+size+(size&1));std::memcpy(b.data()+at,id,4);put(b,at+4,size);return at+8;}
static void finish(Bytes &b){put(b,4,b.size()-8);}
static Bytes fixture(){
    Bytes b(12);std::memcpy(b.data(),"RIFF",4);std::memcpy(b.data()+8,"WAVE",4);
    auto at=chunk(b,"fmt ",52);put(b,at,0xfffe,2);put(b,at+2,2,2);put(b,at+4,44100);put(b,at+12,376,2);put(b,at+16,34,2);
    const std::uint8_t guid[]{0xbf,0xaa,0x23,0xe9,0x58,0xcb,0x71,0x44,0xa1,0x19,0xff,0xfa,0x01,0xe4,0xce,0x62};std::copy_n(guid,16,b.begin()+at+24);
    at=chunk(b,"fact",12);put(b,at,3000);put(b,at+4,0);put(b,at+8,184);
    at=chunk(b,"smpl",60);put(b,at+28,1);put(b,at+44,284);put(b,at+48,2183);
    chunk(b,"JUNK",1);chunk(b,"data",752);finish(b);return b;
}
static void metadata_tests(){
    bool empty_refused=false;try{ff4::AtracRiffInfo{}.raw_frames();}catch(const std::runtime_error &){empty_refused=true;}
    check(empty_refused,"Default metadata must not divide by zero");
    const auto valid=fixture();const auto parsed=ff4::AtracRiffInfo::parse(valid);
    check(parsed.leading_skip==368&&parsed.sample_count==3000&&parsed.raw_frames()==4096&&parsed.loop&&parsed.loop->start==100&&parsed.loop->end==1999,"Synthetic metadata normalization wrong");
    for(unsigned fault=0;fault<14;++fault){auto b=valid;
        switch(fault){
            case 0:b.resize(11);break;
            case 1:put(b,4,0xffffffff);break;
            case 2:put(b,16,0xffffffff);break;
            case 3:b[44]^=1;break; // GUID
            case 4:put(b,24,48000);break;
            case 5:put(b,32,0,2);break;
            case 6:put(b,80,0xffffffff);break; // sample count
            case 7:put(b,84,0xffffffff);break; // encoder offset
            case 8:put(b,128,2);break; // loop count
            case 9:put(b,140,1);break; // non-forward loop
            case 10:put(b,144,183);break; // before loop origin
            case 11:put(b,148,4000);break; // after valid samples
            case 12:b.pop_back();finish(b);break;
            case 13:put(b,88,185);break; // other extended FACT convention
        }
        bool refused=false;try{ff4::AtracRiffInfo::parse(b);}catch(const std::runtime_error &){refused=true;}
        check(refused,"Invalid synthetic metadata accepted");
    }
    auto duplicate=valid;chunk(duplicate,"fact",12);finish(duplicate);bool refused=false;
    try{ff4::AtracRiffInfo::parse(duplicate);}catch(const std::runtime_error &){refused=true;}check(refused,"Duplicate fact accepted");
    ff4::BufferedAtracTrack closed;refused=false;try{closed.next_frames();}catch(const std::runtime_error &){refused=true;}check(refused,"Unopened track accepted");
    std::cout<<"Metadata bounds/GUID/rate/count/loop/duplicate/odd-padding and unopened-state tests passed\n";
}
int main(int argc,char **argv){try{
    check(argc==2,"supply a private ATRAC3+ sample");metadata_tests();
    std::ifstream file(argv[1],std::ios::binary);check(bool(file),"Private input missing");Bytes bytes((std::istreambuf_iterator<char>(file)),{});
    ff4::MemoryAtracDecoder decoder;decoder.open(bytes);std::vector<float> raw;
    while(auto frame=decoder.next_frame())raw.insert(raw.end(),frame->interleaved.begin(),frame->interleaved.end());
    ff4::BufferedAtracTrack track;track.open(bytes);const auto info=track.info();
    std::vector<float> output(4096,-123.0f);const auto cursor=track.position();bool refused=false;
    try{track.render(std::span(output).first(track.next_frames()*info.channels-1));}catch(const std::runtime_error &){refused=true;}
    check(refused&&track.position()==cursor&&std::all_of(output.begin(),output.end(),[](float f){return f==-123.0f;}),"Short output failure mutated destination/cursor");
    auto initial=track.render(output);check(initial.frames>0,"Initial valid render failed");const auto saved_position=track.position();
    for(unsigned failure=0;failure<3;++failure){
        auto invalid=bytes;
        if(failure==0)invalid[0]=0;
        else if(failure==1){std::cout<<"Testing corrupted replacement; decoder rejection is expected\n"<<std::flush;std::fill(invalid.begin()+info.data_offset,invalid.begin()+info.data_offset+info.data_bytes,0xff);}
        else{invalid=fixture();put(invalid,32,1,2);const auto data_at=invalid.size()-752;invalid.resize(data_at+16384);put(invalid,data_at-4,16384);finish(invalid);}
        refused=false;try{track.open(invalid);}catch(const std::runtime_error &){refused=true;}
        check(refused&&track.position()==saved_position&&track.info().sample_count==info.sample_count,"Failed metadata/decode/budget replacement lost old track");
    }
    auto after_failure=track.render(output);
    for(unsigned i=0;i<after_failure.frames*info.channels;++i)check(output[i]==raw[(info.leading_skip+saved_position)*info.channels+i],"Failed replacement changed old PCM");
    auto owned=bytes;track.open(owned);std::fill(owned.begin(),owned.end(),0); // Source lifetime is independent.
    refused=false;try{track.set_loops(-2);}catch(const std::runtime_error &){refused=true;}check(refused&&track.loops_remaining()==0,"Bad loop request mutated state");
    const unsigned repeats=info.loop?1:0;track.set_loops(repeats);
    if(!info.loop){refused=false;try{track.set_loops(1);}catch(const std::runtime_error &){refused=true;}check(refused,"Loopless track accepted repeats");}
    const auto loop_length=info.loop?info.loop->end-info.loop->start+1:0;
    const std::uint64_t expected_frames=std::uint64_t(info.sample_count)+loop_length*repeats;
    std::uint64_t emitted=0;unsigned wraps=0;
    while(true){
        std::fill(output.begin(),output.end(),-123.0f);const auto advertised=track.next_frames();auto result=track.render(output);
        check(result.frames==advertised&&result.frames<=2048,"Render/query sample count mismatch");
        for(unsigned i=0;i<result.frames;++i){
            std::uint64_t index=emitted+i;
            if(info.loop&&index>info.loop->end){const auto after=index-(info.loop->end+1);index=after<loop_length*repeats?info.loop->start+after%loop_length:index-loop_length*repeats;}
            check(index<info.sample_count,"Timeline oracle outside playable samples");
            for(unsigned ch=0;ch<info.channels;++ch)check(output[i*info.channels+ch]==raw[(info.leading_skip+index)*info.channels+ch],"Trimmed/looped PCM differs from independent raw timeline");
        }
        check(std::all_of(output.begin()+result.frames*info.channels,output.end(),[](float f){return f==-123.0f;}),"Render wrote beyond returned samples");
        emitted+=result.frames;wraps+=result.looped;check(emitted<=expected_frames,"Playback did not terminate at declared duration");
        if(result.finished)break;
        check(result.frames>0,"Playback stalled");
    }
    check(emitted==expected_frames&&wraps==repeats&&track.position()==info.sample_count&&track.loops_remaining()==0,"Playback duration/finite loop count wrong");
    check(track.next_frames()==0&&track.render(output).finished,"EOF unstable");
    if(info.loop){
        refused=false;try{track.set_loops(1);}catch(const std::runtime_error &){refused=true;}check(refused&&track.loops_remaining()==0,"Late loop enable did not refuse intact");
        track.open(bytes);track.set_loops(-1);bool wrapped=false;
        for(unsigned n=0;n<info.sample_count/2048+4;++n){auto result=track.render(output);if(result.looped){wrapped=true;break;}}
        check(wrapped&&track.position()==info.loop->start&&track.loops_remaining()==-1,"Infinite loop wrap/count wrong");
        auto result=track.render(output);check(!result.finished&&result.frames>0,"Infinite loop finished after wrap");
        for(unsigned i=0;i<result.frames*info.channels;++i)check(output[i]==raw[(info.leading_skip+info.loop->start)*info.channels+i],"Infinite loop restart PCM mismatch");
    }
    std::cout<<"Private sample: count="<<info.sample_count<<" leading_skip="<<info.leading_skip<<" raw_frames="<<info.raw_frames()<<" first_chunk="<<2048-info.leading_skip%2048<<" loop=";
    if(info.loop)std::cout<<info.loop->start<<':'<<info.loop->end;else std::cout<<"none";
    std::cout<<"; exact trimmed PCM, finite/infinite looping, no-loop/EOF and transactional output/replacement checks passed\n";
    std::cout<<"No PSP ATRAC imports/provider/timing or audio output enabled\n";
}catch(const std::exception &e){std::cerr<<"BUFFERED ATRAC FAILURE: "<<e.what()<<'\n';return 1;}}
