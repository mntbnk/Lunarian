#include "locked-iso.hpp"
#include "iso-volume.hpp"
#include "memory-atrac-decoder.hpp"
#include <fstream>
#include <iostream>
#include <set>
#include <span>

static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static unsigned le(std::span<const std::uint8_t> b,unsigned at,unsigned count){
    check(at<=b.size()&&count<=b.size()-at,"Container field outside range");unsigned value=0;
    for(unsigned i=0;i<count;++i)value|=unsigned(b[at+i])<<(8*i);
    return value;
}
struct Info {unsigned tag=0,channels=0,rate=0,align=0;};
static Info info(std::span<const std::uint8_t> bytes){
    Info result;bool format=false,data=false;std::size_t at=12;
    while(at+8<=bytes.size()){
        const auto length=le(bytes,at+4,4);const std::uint64_t end=std::uint64_t(at)+8+length+(length&1);
        check(end<=bytes.size(),"Invalid candidate chunk extent");
        if(!std::memcmp(bytes.data()+at,"fmt ",4)){
            check(!format&&length>=16,"Invalid candidate format");format=true;
            result={le(bytes,at+8,2),le(bytes,at+10,2),le(bytes,at+12,4),le(bytes,at+20,2)};
        }
        if(!std::memcmp(bytes.data()+at,"data",4)){check(!data&&length,"Invalid candidate data");data=true;}
        at=static_cast<std::size_t>(end);
    }
    check(at==bytes.size()&&format&&data,"Incomplete candidate chunks");return result;
}
int main(int argc,char **argv){try{
    check(argc==3,"usage: inspect-archive-audio owned-iso private-output-directory");
    ff4::LockedIso media(std::filesystem::path(argv[1]),"87280dda6ea5901babc6025d208254117d03d4f69f1ccfd847531f1fde8f0e3f",880771072);
    ff4::IsoVolume iso(media.size(),[&](auto at,auto length){return media.read_at(at,length);});
    const std::filesystem::path out=argv[2];std::filesystem::create_directories(out);
    std::cout<<"archive,offset,bytes,format_tag,channels,rate,block_align\n";
    for(const std::string archive:{"PAC0.BIN","PAC1.BIN"}){
        const auto node=iso.find("PSP_GAME/USRDIR/"+archive);unsigned signatures=0,valid=0,rejected=0;std::set<unsigned> decoded_alignments;
        for(std::uint64_t offset=0;offset<node.size;){
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(1024*1024,node.size-offset));
            const auto chunk=iso.read_file(node,offset,count);
            for(std::size_t i=0;i+12<=chunk.size();++i){
                if(std::memcmp(chunk.data()+i,"RIFF",4)||std::memcmp(chunk.data()+i+8,"WAVE",4))continue;
                check(++signatures<=4096,"Archive candidate budget exceeded");
                const auto at=offset+i;const std::uint64_t size=std::uint64_t(le(chunk,i+4,4))+8;
                if(size<12||size>ff4::MemoryAtracDecoder::max_input||size>node.size-at){++rejected;continue;}
                std::vector<std::uint8_t> bytes;bytes.reserve(size);
                for(std::uint64_t read=0;read<size;){const auto n=static_cast<std::size_t>(std::min<std::uint64_t>(1024*1024,size-read));auto part=iso.read_file(node,at+read,n);bytes.insert(bytes.end(),part.begin(),part.end());read+=n;}
                Info metadata;
                try{metadata=info(bytes);}catch(const std::exception &){++rejected;continue;}
                ++valid;std::cout<<archive<<','<<at<<','<<size<<",0x"<<std::hex<<metadata.tag<<std::dec<<','<<metadata.channels<<','<<metadata.rate<<','<<metadata.align<<'\n';
                if(!decoded_alignments.contains(metadata.align)&&(metadata.tag==0xfffe||metadata.tag==0x270)){
                    ff4::MemoryAtracDecoder decoder;
                    try{decoder.open(bytes);}catch(const std::exception &e){std::cerr<<archive<<" offset "<<at<<" decoder unavailable/unsupported: "<<e.what()<<'\n';continue;}
                    std::uint64_t frames=0,samples=0,nonzero=0;
                    while(auto frame=decoder.next_frame()){++frames;samples+=frame->interleaved.size();for(float sample:frame->interleaved)nonzero+=std::abs(sample)>0.000001f;}
                    check(frames&&nonzero,"Archive decode produced no nonzero audio");
                    std::ofstream file(out/(archive+"-align-"+std::to_string(metadata.align)+".at3"),std::ios::binary);
                    check(bool(file),"Private sample creation failed");file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());check(bool(file),"Private sample write failed");decoded_alignments.insert(metadata.align);
                    std::cerr<<archive<<" representative ATRAC3+ decode: offset="<<at<<" align="<<metadata.align<<" frames="<<frames<<" samples="<<samples<<" nonzero="<<nonzero<<'\n';
                }
            }
            if(count<12)break;
            offset+=count-11;
        }
        std::cerr<<archive<<" bytes="<<node.size<<" signatures="<<signatures<<" valid_RIFF="<<valid<<" rejected="<<rejected<<" decoded_layouts="<<decoded_alignments.size()<<'\n';
    }
    std::cerr<<"Signature scan is not archive index/file-name recovery, comprehensive codec coverage, guest playback or PSP module availability\n";
}catch(const std::exception &e){std::cerr<<"ARCHIVE AUDIO AUDIT FAILURE: "<<e.what()<<'\n';return 1;}}
