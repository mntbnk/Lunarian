#include "memory-atrac-decoder.hpp"
#include "psprecomp/runtime.hpp"
#include <fstream>
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Summary {
    std::uint64_t frames=0,samples=0,nonzero=0,hash=1469598103934665603ull;
    bool operator==(const Summary &)const=default;
};
static Summary decode(ff4::MemoryAtracDecoder &decoder){
    Summary result;
    while(auto frame=decoder.next_frame()){
        check(frame->rate==44100 && frame->channels==2,"private sample must produce stereo 44100 PCM");
        ++result.frames;result.samples+=frame->interleaved.size();
        for(float sample:frame->interleaved){
            if(std::abs(sample)>0.000001f)++result.nonzero;
            const auto bits=std::bit_cast<std::uint32_t>(sample);
            for(unsigned n=0;n<4;++n){result.hash^=(bits>>(8*n))&255;result.hash*=1099511628211ull;}
        }
    }
    check(result.frames && result.samples && result.nonzero && !decoder.next_frame(),"real PCM and stable explicit EOF required");
    return result;
}
int main(int argc,char **argv){
    try {
        check(argc==2,"supply private SND0.AT3 path");
        std::ifstream file(argv[1],std::ios::binary|std::ios::ate);check(bool(file),"private sample open failed");
        const auto length=file.tellg();check(length>0 && length<=ff4::MemoryAtracDecoder::max_input,"private sample size invalid");
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));file.seekg(0);file.read(reinterpret_cast<char *>(bytes.data()),bytes.size());
        check(file.gcount()==static_cast<std::streamsize>(bytes.size()),"private sample read failed");
        psprecomp::Runtime rt;constexpr auto source=0x08820000u;rt.memory().copy_in(source,bytes);
        ff4::MemoryAtracDecoder decoder;decoder.open(rt.memory(),source,bytes.size());const auto first=decode(decoder);
        std::vector<std::uint8_t> after(bytes.size());rt.memory().copy_out(source,after);check(after==bytes,"decoder changed guest source");
        auto temporary=bytes;decoder.open(temporary);std::fill(temporary.begin(),temporary.end(),0);
        check(decode(decoder)==first,"memory-owned source and fresh decode must be deterministic");
        auto rejected=[&](std::span<const std::uint8_t> input){
            bool failed=false;try{decoder.open(input);}catch(const std::runtime_error &){failed=true;}
            check(failed,"malformed input must fail, not become successful EOF");
            failed=false;try{decoder.next_frame();}catch(const std::runtime_error &){failed=true;}
            check(failed,"failed open must not retain old decoder state");
        };
        rejected({});rejected(std::span(bytes).first(12));rejected(std::span(bytes).first(bytes.size()-1));
        auto corrupt=bytes;corrupt[4]^=1;rejected(corrupt);
        bool bad_range=false;try{decoder.open(rt.memory(),0xfffffff0u,bytes.size());}catch(const std::runtime_error &){bad_range=true;}
        check(bad_range,"invalid guest range must reject");
        // Keep a valid container but make every encoded packet invalid.
        corrupt=bytes;
        std::size_t offset=12;
        while(offset+8<=corrupt.size()){
            const auto size=std::uint32_t(corrupt[offset+4])|(std::uint32_t(corrupt[offset+5])<<8)|
                (std::uint32_t(corrupt[offset+6])<<16)|(std::uint32_t(corrupt[offset+7])<<24);
            if(!std::memcmp(corrupt.data()+offset,"data",4)){std::fill(corrupt.begin()+offset+8,corrupt.begin()+offset+8+size,0xff);break;}
            offset+=8+size+(size&1);
        }
        std::cout << "Testing corrupted packets; decoder rejection is expected\n" << std::flush;
        bool bad_packet=false;try{decoder.open(corrupt);decode(decoder);}catch(const std::runtime_error &){bad_packet=true;}
        check(bad_packet,"invalid encoded data must not become successful empty output");
        decoder.open(bytes);check(decode(decoder)==first,"decoder must recover after explicit errors");
        std::cout << "Private memory-only ATRAC3+ decode: frames=" << first.frames << " scalar_samples=" << first.samples
                  << " nonzero=" << first.nonzero << " PCM_hash=" << std::hex << first.hash << '\n';
        std::cout << "Guest-source preservation, owned input, deterministic reopen, explicit EOF and malformed/range/packet failure checks passed\n";
        std::cout << "No PSP ATRAC import, module availability or audio playback is implied\n";return 0;
    }catch(const std::exception &error){std::cerr << error.what() << '\n';return 1;}
}
