#pragma once
#include "psprecomp/guest_memory.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>
namespace ff4 {
// Isolated frame-driven diagnostic model. No HLE binding, clock, DMA event,
// scheduler or device output. Memory must outlive the channel; no concurrent use.
class Output2Channel {
public:
    static constexpr unsigned frames=512,max_volume=0xfffff;
    static constexpr std::uint32_t invalid_size=0x80000104,already_reserved=0x80268002;
    static constexpr std::uint32_t not_reserved=0x80260008,busy=0x80260002,invalid_volume=0x8026000b;
    struct Caller {unsigned id;std::uint64_t generation;bool dispatch=true,interrupt=false;bool operator==(const Caller &)const=default;};
    struct Reply {std::uint32_t result;std::uint64_t wait_ticket=0;};
    struct Receipt {Caller caller;std::uint64_t ticket;std::uint32_t result;bool ready=false;bool operator==(const Receipt &)const=default;};
    struct View {bool reserved;unsigned queued,played,volume;bool completion;std::optional<Receipt> wait;std::array<std::uint32_t,2> buffers;std::uint64_t serial;bool operator==(const View &)const=default;};
    explicit Output2Channel(psprecomp::GuestMemory &memory):memory_(memory){}
    Output2Channel(const Output2Channel &)=delete;Output2Channel &operator=(const Output2Channel &)=delete;
    View view()const{return {state_.reserved,state_.count,state_.played,state_.volume,state_.completion,state_.wait,state_.addresses,state_.serial};}
    std::uint32_t reserve(std::uint32_t requested){
        require_idle();
        requested&=0x7fffffff;
        if(requested<17||requested>4111)return invalid_size;
        if(state_.reserved)return already_reserved;
        if(requested!=frames)throw std::runtime_error("Output2 diagnostic supports only 512-frame reservation");
        state_.reserved=true;return 0;
    }
    std::uint32_t release_idle(){
        require_idle();
        if(!state_.reserved)return not_reserved;
        if(state_.count||state_.wait)throw std::runtime_error("Output2 active release/wakeup unsupported");
        const auto serial=state_.serial;state_=State{};state_.serial=serial;return 0;
    }
    Reply submit(unsigned volume,std::uint32_t address,Caller caller){
        require_idle();
        if(volume>max_volume)return {invalid_volume};
        if(!state_.reserved)return {not_reserved};
        if(state_.count==2)return {busy};
        // Unlike the reference's side effects before context errors, unsupported
        // execution contexts are refused transactionally in this unbound model.
        if(!caller.id||caller.id>0x7fffffff||!caller.generation||!caller.dispatch||caller.interrupt)
            throw std::runtime_error("Output2 diagnostic caller context unavailable");
        if(state_.wait)throw std::runtime_error("Output2 multiple callers/unacknowledged wait unsupported");
        if(address)validate(address);
        auto next=state_;
        std::uint32_t result=address?frames:0;
        if(address){
            if(!next.count){next.completion=true;next.played=0;}
            next.addresses[next.count++]=address;next.volume=volume;
        }else if(!next.count)return {0};
        std::uint64_t ticket=0;
        if(next.completion)next.completion=false;
        else{
            if(next.serial==UINT64_MAX)throw std::runtime_error("Output2 wait serial exhausted");
            ticket=++next.serial;next.wait=Receipt{caller,ticket,result,false};
        }
        state_=next;return {result,ticket};
    }
    // Returns stereo 32-bit accumulator samples for frames actually consumed.
    // No empty-queue silence, clipping, rate conversion or device writes.
    std::vector<std::int32_t> consume(unsigned requested){
        require_idle();
        if(!state_.reserved)throw std::runtime_error("Output2 consumption requires reservation");
        if(!requested||requested>2*frames)throw std::runtime_error("Output2 diagnostic consumption bound exceeded");
        auto next=state_;std::vector<std::int32_t> output;output.reserve(requested*2);
        for(unsigned n=0;n<requested&&next.count;++n){
            const auto address=next.addresses[0]+next.played*4;
            for(unsigned channel=0;channel<2;++channel){
                const auto sample=std::bit_cast<std::int16_t>(memory_.load16(address+channel*2));
                const std::int64_t product=std::int64_t(sample)*next.volume;
                output.push_back(static_cast<std::int32_t>(product>=0?product/32768:-((-product+32767)/32768)));
            }
            if(++next.played==frames){
                next.addresses[0]=next.addresses[1];next.addresses[1]=0;--next.count;next.played=0;
                if(next.wait&&!next.wait->ready)next.wait->ready=true;
                else next.completion=true;
            }
        }
        state_=next;return output;
    }
    std::uint32_t take_completion(Caller caller,std::uint64_t ticket){
        require_idle();
        if(!state_.wait||!state_.wait->ready||state_.wait->caller!=caller||state_.wait->ticket!=ticket)
            throw std::runtime_error("Output2 diagnostic completion unavailable");
        const auto result=state_.wait->result;state_.wait.reset();return result;
    }
private:
    friend class Output2Idle;
    friend class Output2Timeline;
    friend class Output2TimedIdle;
    struct State {
        bool reserved=false;std::array<std::uint32_t,2> addresses{};
        unsigned count=0,played=0,volume=0;bool completion=false;
        std::uint64_t serial=0;std::optional<Receipt> wait;
        bool operator==(const State &)const=default;
    } state_;
    bool leased_=false;
    psprecomp::GuestMemory &memory_;
    void require_idle()const{if(leased_)throw std::runtime_error("Output2 exclusive event pending");}
    void validate(std::uint32_t address)const{
        const auto physical=psprecomp::GuestMemory::canonical(address);
        if((address&1)||physical<psprecomp::GuestMemory::kPhysicalBase||
           std::uint64_t(physical)+frames*4>std::uint64_t(psprecomp::GuestMemory::kPhysicalBase)+memory_.size())
            throw std::runtime_error("Output2 source outside aligned bounded main RAM");
    }
};
}
