#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
namespace ff4 {
// Deliberately narrow complete-buffer ATRAC3+ metadata. No firmware error codes.
struct AtracRiffInfo {
    struct Loop {std::uint32_t start,end;}; // Inclusive playable positions.
    std::uint32_t channels=0,block_align=0,data_offset=0,data_bytes=0;
    std::uint32_t sample_count=0,encoder_offset=0,loop_offset=0,leading_skip=0;
    std::optional<Loop> loop;
    std::uint64_t raw_frames()const{
        if(!block_align)throw std::runtime_error("ATRAC metadata has no encoded frame size");
        return std::uint64_t(data_bytes/block_align)*2048;
    }
    static AtracRiffInfo parse(std::span<const std::uint8_t> b){
        auto need=[](bool value,const char *why){if(!value)throw std::runtime_error(why);};
        auto read=[&](std::size_t at,unsigned bytes)->std::uint32_t{
            need(at<=b.size()&&bytes<=b.size()-at,"ATRAC metadata field outside input");std::uint32_t value=0;
            for(unsigned i=0;i<bytes;++i)value|=std::uint32_t(b[at+i])<<(8*i);
            return value;
        };
        need(b.size()>=12&&b.size()<=32u*1024u*1024u,"ATRAC metadata input size unsupported");
        need(!std::memcmp(b.data(),"RIFF",4)&&!std::memcmp(b.data()+8,"WAVE",4)&&std::uint64_t(read(4,4))+8==b.size(),"ATRAC metadata requires complete RIFF/WAVE");
        AtracRiffInfo result;bool format=false,fact=false,data=false,smpl=false;
        std::optional<Loop> raw_loop;
        for(std::size_t at=12;at<b.size();){
            need(b.size()-at>=8,"ATRAC metadata incomplete chunk header");const auto length=read(at+4,4);
            const std::uint64_t next=std::uint64_t(at)+8+length+(length&1);
            need(next<=b.size(),"ATRAC metadata chunk outside input");const auto body=at+8;
            if(!std::memcmp(b.data()+at,"fmt ",4)){
                need(!format&&length==52,"ATRAC metadata format layout unsupported");format=true;
                constexpr std::array<std::uint8_t,16> guid{0xbf,0xaa,0x23,0xe9,0x58,0xcb,0x71,0x44,0xa1,0x19,0xff,0xfa,0x01,0xe4,0xce,0x62};
                need(read(body,2)==0xfffe&&read(body+16,2)==34&&!std::memcmp(b.data()+body+24,guid.data(),guid.size()),"ATRAC metadata codec unsupported");
                result.channels=read(body+2,2);result.block_align=read(body+12,2);
                need((result.channels==1||result.channels==2)&&read(body+4,4)==44100&&result.block_align>0,"ATRAC metadata channel/rate/block unsupported");
            }else if(!std::memcmp(b.data()+at,"fact",4)){
                need(!fact&&length==12,"ATRAC metadata fact layout unsupported");fact=true;
                result.sample_count=read(body,4);result.encoder_offset=read(body+4,4);result.loop_offset=read(body+8,4);
            }else if(!std::memcmp(b.data()+at,"smpl",4)){
                need(!smpl&&length>=36,"ATRAC metadata sample-loop layout unsupported");smpl=true;
                const auto count=read(body+28,4);
                need(count<=1&&std::uint64_t(36)+std::uint64_t(count)*24<=length,"ATRAC metadata multiple/truncated loops unsupported");
                if(count){
                    need(read(body+40,4)==0&&read(body+52,4)==0,"ATRAC metadata non-forward/fractional loop unsupported");
                    raw_loop=Loop{read(body+44,4),read(body+48,4)};
                }
            }else if(!std::memcmp(b.data()+at,"data",4)){
                need(!data&&length>0,"ATRAC metadata invalid data chunk");data=true;
                result.data_offset=static_cast<std::uint32_t>(body);result.data_bytes=length;
            }
            at=static_cast<std::size_t>(next);
        }
        need(format&&fact&&data,"ATRAC metadata missing required chunk");
        need(result.data_bytes%result.block_align==0,"ATRAC metadata partial encoded packet unsupported");
        // Both reviewed PPSSPP metadata paths agree for this observed FACT
        // relation. Other extended-offset conventions need separate evidence.
        need(std::uint64_t(result.encoder_offset)+0xb8==result.loop_offset,"ATRAC extended fact offsets unsupported");
        const auto skip=std::uint64_t(result.encoder_offset)+0x170;
        need(result.sample_count>0&&result.sample_count<=std::numeric_limits<std::int32_t>::max()&&skip<=std::numeric_limits<std::int32_t>::max()&&skip+result.sample_count<=result.raw_frames(),"ATRAC metadata playable range outside encoded frames");
        result.leading_skip=static_cast<std::uint32_t>(skip);
        if(raw_loop){
            need(raw_loop->start>=result.loop_offset&&raw_loop->end>=result.loop_offset,"ATRAC metadata loop precedes playable origin");
            Loop loop{raw_loop->start-result.loop_offset,raw_loop->end-result.loop_offset};
            need(loop.start<loop.end&&loop.end<result.sample_count,"ATRAC metadata loop outside playable range");result.loop=loop;
        }
        return result;
    }
};
}
