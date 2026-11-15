#pragma once
#include "buffered-atrac-track.hpp"
#include "psprecomp/runtime.hpp"
#include <array>
#include <optional>
#include <type_traits>
#include <limits>
namespace ff4 {
// Direct diagnostic adapter, NOT an HLE binding or utility-module provider.
// Successful SetData/DecodeData imports still need scheduling/delay semantics.
class AtracBufferInterface {
public:
    static constexpr std::uint32_t no_id=0x80630003,invalid_codec=0x80630004,bad_id=0x80630005;
    static constexpr std::uint32_t no_data=0x80630010,no_loop=0x80630021,all_decoded=0x80630024;
    enum class Query {next_samples,output_channels,remaining_frames,sound_samples,second_buffer_needed};
    struct Outputs {std::uint32_t pcm,samples,finished,remaining;};
    explicit AtracBufferInterface(psprecomp::GuestMemory &memory):state_(std::make_shared<State>(&memory)){}
    AtracBufferInterface(const AtracBufferInterface &)=delete;
    AtracBufferInterface &operator=(const AtracBufferInterface &)=delete;
    static Outputs output_arguments(const psprecomp::AllegrexContext &cpu){return {cpu.gpr[5],cpu.gpr[6],cpu.gpr[7],cpu.gpr[8]};}
    std::uint32_t acquire(std::uint32_t codec){
        require_idle();
        if(codec!=0x1000&&codec!=0x1001)return invalid_codec;
        if(codec==0x1001)throw std::runtime_error("ATRAC3 decoder unavailable in bounded interface");
        for(unsigned i=0;i<state_->slots.size();++i)if(!state_->slots[i]){state_->slots[i].emplace();return i;}
        return no_id;
    }
    std::uint32_t release(std::uint32_t id){require_idle();if(!find(id))return bad_id;state_->slots[id].reset();return 0;}
    bool allocated(std::uint32_t id)const{return find(id)!=nullptr;}
    unsigned position(std::uint32_t id)const{return ready(id).track->position();}
    int loops_remaining(std::uint32_t id)const{return ready(id).track->loops_remaining();}
    const AtracRiffInfo &info(std::uint32_t id)const{return ready(id).track->info();}
    unsigned next_frames(std::uint32_t id)const{return ready(id).track->next_frames();}
    std::uint32_t load_complete(psprecomp::GuestMemory &memory,std::uint32_t id,std::uint32_t source,std::uint32_t length){
        require_memory(memory);
        auto *slot=find(id);if(!slot)return bad_id;
        if(!length||length>MemoryAtracDecoder::max_input||!ram(memory,source,length))throw std::runtime_error("ATRAC source outside bounded main RAM");
        std::vector<std::uint8_t> bytes(length);memory.copy_out(source,bytes);
        auto candidate=std::make_unique<BufferedAtracTrack>();candidate->open(bytes);
        if(candidate->info().channels!=2)throw std::runtime_error("Bounded ATRAC guest interface requires stereo source");
        slot->track=std::move(candidate);slot->source=source;slot->length=length;return 0;
    }
    std::uint32_t query(psprecomp::GuestMemory &memory,std::uint32_t id,Query query,std::span<const std::uint32_t> outputs){
        require_memory(memory);
        const auto *slot=find(id);if(!slot)return bad_id;if(!slot->track)return no_data;
        std::array<std::uint32_t,3> values{};unsigned count=1;const auto &track=*slot->track;
        switch(query){
            case Query::next_samples:values[0]=track.next_frames();break;
            case Query::output_channels:values[0]=2;break;
            case Query::remaining_frames:values[0]=0xffffffff;break; // Complete resident source.
            case Query::sound_samples:{const auto &info=track.info();count=3;values={info.sample_count-1,info.loop?info.loop->start:0xffffffffu,info.loop?info.loop->end:0xffffffffu};break;}
            case Query::second_buffer_needed:
                if(!outputs.empty())throw std::runtime_error("ATRAC second-buffer query takes no output pointers");
                return 0; // Complete buffer, no streaming/second-buffer state.
            default:throw std::runtime_error("Unknown ATRAC query");
        }
        if(outputs.size()!=count)throw std::runtime_error("ATRAC query output count mismatch");
        std::array<Range,3> ranges{};
        for(unsigned i=0;i<count;++i)ranges[i]={outputs[i],4,4};
        validate(memory,*slot,std::span(ranges).first(count));
        for(unsigned i=0;i<count;++i)memory.store32(outputs[i],values[i]);
        return 0;
    }
    std::uint32_t set_loops(std::uint32_t id,int count){
        require_idle();
        auto *slot=find(id);if(!slot)return bad_id;if(!slot->track)return no_data;
        if(!slot->track->info().loop)return no_loop;
        slot->track->set_loops(count);return 0;
    }
    static std::int16_t sample_s16(float sample){
        if(!std::isfinite(sample))throw std::runtime_error("ATRAC nonfinite output sample");
        // Pinned reference's float conversion policy: scale 32767, truncate,
        // symmetric saturation. Hardware parity is not established.
        const float scaled=std::clamp(sample,-1.0f,1.0f)*32767.0f;
        return static_cast<std::int16_t>(scaled);
    }
    std::uint32_t decode_checked(psprecomp::GuestMemory &memory,std::uint32_t id,Outputs output){
        require_memory(memory);
        auto *slot=find(id);if(!slot)return bad_id;if(!slot->track)return no_data;
        const std::array<Range,4> ranges{{{output.pcm,8192,2},{output.samples,4,4},{output.finished,4,4},{output.remaining,4,4}}};
        validate(memory,*slot,ranges);
        // EABI's fifth DecodeData argument is r8 in the actual FFIV caller.
        // This direct helper uses an explicit struct, never reads a guessed stack slot.
        if(!slot->track->next_frames()){
            memory.store32(output.samples,0);memory.store32(output.finished,1);return all_decoded;
        }
        auto candidate=slot->track->fork();std::array<float,4096> samples{};
        const auto result=candidate.render(samples);std::vector<std::uint8_t> bytes(result.frames*4);
        for(unsigned i=0;i<result.frames*2;++i){const auto word=static_cast<std::uint16_t>(sample_s16(samples[i]));bytes[i*2]=word&255;bytes[i*2+1]=word>>8;}
        // All range, allocation, conversion and render failures occur before
        // publication. Validated main-RAM primitives then publish synchronously.
        memory.copy_in(output.pcm,bytes);memory.store32(output.samples,result.frames);
        memory.store32(output.finished,result.finished?1:0);memory.store32(output.remaining,0xffffffff);
        static_assert(std::is_nothrow_move_assignable_v<BufferedAtracTrack>);
        *slot->track=std::move(candidate);return 0;
    }
private:
    friend class AtracDecodeJob;
    friend class AtracSetDataJob;
    struct Slot {std::unique_ptr<BufferedAtracTrack> track;std::uint32_t source=0,length=0;};
    // Bounded baseline: the two ATRAC3+ slots in the inspected default table.
    // Other codec slots, firmware versions and Reinit are unsupported.
    struct State {
        explicit State(const psprecomp::GuestMemory *owner):memory(owner){}
        const psprecomp::GuestMemory *memory;
        std::array<std::optional<Slot>,2> slots;
        bool pending=false;std::uint64_t serial=0;
    };
    std::shared_ptr<State> state_;
    void require_idle()const{if(state_->pending)throw std::runtime_error("ATRAC diagnostic operation pending");}
    void require_memory(const psprecomp::GuestMemory &memory)const{
        require_idle();if(&memory!=state_->memory)throw std::runtime_error("ATRAC interface belongs to another guest memory");
    }
    struct Range {std::uint32_t address,bytes,alignment;};
    Slot *find(std::uint32_t id){return id<state_->slots.size()&&state_->slots[id]?&*state_->slots[id]:nullptr;}
    const Slot *find(std::uint32_t id)const{return id<state_->slots.size()&&state_->slots[id]?&*state_->slots[id]:nullptr;}
    const Slot &ready(std::uint32_t id)const{const auto *slot=find(id);if(!slot||!slot->track)throw std::runtime_error("ATRAC track unavailable");return *slot;}
    static bool ram(const psprecomp::GuestMemory &memory,std::uint32_t address,unsigned bytes){
        const auto physical=psprecomp::GuestMemory::canonical(address);
        return physical>=psprecomp::GuestMemory::kPhysicalBase&&std::uint64_t(physical)+bytes<=std::uint64_t(psprecomp::GuestMemory::kPhysicalBase)+memory.size();
    }
    static bool overlap(std::uint32_t a,unsigned length,std::uint32_t b,unsigned other){
        const std::uint64_t x=psprecomp::GuestMemory::canonical(a),y=psprecomp::GuestMemory::canonical(b);
        return x+length>y&&y+other>x;
    }
    static void validate(const psprecomp::GuestMemory &memory,const Slot &slot,std::span<const Range> ranges){
        for(unsigned i=0;i<ranges.size();++i){const auto &r=ranges[i];
            if(r.address%r.alignment||!ram(memory,r.address,r.bytes))throw std::runtime_error("ATRAC output range/alignment unsupported");
            if(overlap(r.address,r.bytes,slot.source,slot.length))throw std::runtime_error("ATRAC output/source overlap unsupported");
            for(unsigned j=0;j<i;++j)if(overlap(r.address,r.bytes,ranges[j].address,ranges[j].bytes))throw std::runtime_error("ATRAC output alias/overlap unsupported");
        }
    }
};
}
