#pragma once
#include "psprecomp/guest_memory.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace ff4 {
// Bounded raw mono VAG blocks, not a VAG file parser or PSP service binding.
// Unsupported headers are errors, never successful end-of-stream.
class VagDecoder {
public:
    void configure(const psprecomp::GuestMemory &memory,std::uint32_t address,
                   std::uint32_t bytes,bool loop) {
        const auto physical=psprecomp::GuestMemory::canonical(address);
        if((address&15) || !bytes || (bytes&15) || bytes>0x2000000 ||
           physical<psprecomp::GuestMemory::kPhysicalBase ||
           std::uint64_t(physical)+bytes>std::uint64_t(psprecomp::GuestMemory::kPhysicalBase)+memory.size())
            throw std::runtime_error("VAG source range/alignment unsupported");
        VagDecoder fresh;fresh.address_=address;fresh.bytes_=bytes;fresh.loop_=loop;
        *this=fresh;
    }
    void restart() {
        const auto address=address_,bytes=bytes_;const bool loop=loop_;
        *this=VagDecoder{};address_=address;bytes_=bytes;loop_=loop;
    }
    std::optional<std::int16_t> next(const psprecomp::GuestMemory &memory) {
        if(!bytes_)throw std::runtime_error("VAG source unconfigured");
        auto staged=*this;
        if(staged.ended_)return std::nullopt;
        if(staged.position_==28)staged.load_block(memory);
        if(staged.ended_){*this=staged;return std::nullopt;}
        const auto value=staged.buffer_[staged.position_++];
        if(staged.position_==28) {
            if(staged.end_after_block_ || (staged.offset_==staged.bytes_ && !staged.pending_loop_))
                staged.ended_=true;
            else if(!staged.pending_loop_ && staged.offset_+16<=staged.bytes_ &&
                    memory.contains(staged.address_,staged.bytes_) &&
                    memory.load8(staged.address_+staged.offset_+1)==7)
                staged.ended_=true;
        }
        *this=staged;return value;
    }
    bool ended()const{return ended_;}
    bool operator==(const VagDecoder &)const=default;
private:
    std::uint32_t address_=0,bytes_=0,offset_=0,loop_offset_=0;
    std::array<std::int16_t,28> buffer_{};
    std::uint32_t position_=28;
    std::int32_t previous_=0,older_=0;
    bool loop_=false,pending_loop_=false,end_after_block_=false,ended_=false;
    void load_block(const psprecomp::GuestMemory &memory) {
        if(pending_loop_){offset_=loop_offset_;pending_loop_=false;}
        if(offset_==bytes_){ended_=true;return;}
        if(offset_>bytes_ || bytes_-offset_<16 || !memory.contains(address_,bytes_))
            throw std::runtime_error("VAG encoded block range unavailable");
        const auto block=address_+offset_;
        const auto header=memory.load8(block),flags=memory.load8(block+1);
        // A stop marker has no samples; its predictor/data are not decoded.
        if(flags==7){ended_=true;return;}
        if(flags!=0 && flags!=3 && flags!=6)
            throw std::runtime_error("VAG block flags unsupported");
        const unsigned predictor=header>>4,shift=header&15;
        if(predictor>=5)throw std::runtime_error("VAG predictor unsupported");
        if(flags==6)loop_offset_=offset_;
        pending_loop_=flags==3 && loop_;
        end_after_block_=flags==3 && !loop_;
        constexpr std::array<std::array<int,2>,5> weights{{{0,0},{60,0},{115,-52},{98,-55},{122,-60}}};
        for(unsigned sample=0;sample<28;++sample) {
            const auto packed=memory.load8(block+2+sample/2);
            const auto nibble=(packed>>((sample&1)*4))&15;
            const int signed_nibble=nibble<8?int(nibble):int(nibble)-16;
            const int residual=(signed_nibble*4096)>>shift;
            const int prediction=(previous_*weights[predictor][0]+older_*weights[predictor][1])>>6;
            const auto decoded=static_cast<std::int16_t>(std::clamp(residual+prediction,-32768,32767));
            buffer_[sample]=decoded;older_=previous_;previous_=decoded;
        }
        offset_+=16;position_=0;
    }
};
}
