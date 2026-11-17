#pragma once
#include "controller-config-services.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
namespace ff4 {
// Buffer mechanics only: no HLE binding, host polling, clock advancement or
// thread wakeups. The caller must explicitly supply initialization and samples.
class ControllerSamples {
public:
    struct Input {std::uint32_t buttons;std::uint8_t x,y;};
    struct Sample {
        std::uint32_t timestamp,buttons;std::uint8_t x,y;
        std::array<std::uint8_t,16> bytes() const {
            std::array<std::uint8_t,16> result{};
            for(unsigned i=0;i<4;++i){result[i]=std::uint8_t(timestamp>>(8*i));result[4+i]=std::uint8_t(buttons>>(8*i));}
            result[8]=x;result[9]=y;return result;
        }
    };
    class Transfer {
        friend class ControllerSamples;
        const ControllerSamples *owner_;std::uint64_t revision_;bool peek_;
        std::vector<Sample> samples_;
        Transfer(const ControllerSamples *owner,std::uint64_t revision,bool peek,std::vector<Sample> samples)
            :owner_(owner),revision_(revision),peek_(peek),samples_(std::move(samples)){}
    public:
        std::span<const Sample> samples() const {return samples_;}
        bool needs_wait() const {return !peek_ && samples_.empty();}
    };
    // Explicit reference-style seed: all historical slots are initialized and
    // one unread record exists. It is initialization policy, not observed input.
    ControllerSamples(std::shared_ptr<ControllerConfigServices::State> config,Input initial,std::uint64_t at)
        :config_(std::move(config)),last_time_(at){
        if(!valid_config())throw std::invalid_argument("Unsupported controller sample configuration");
        history_.fill(make_sample(initial,at));
    }
    ControllerSamples(const ControllerSamples &)=delete;
    ControllerSamples &operator=(const ControllerSamples &)=delete;
    ControllerSamples(ControllerSamples &&)=delete;
    ControllerSamples &operator=(ControllerSamples &&)=delete;
    bool append(Input input,std::uint64_t at){
        if(!valid_config() || at<=last_time_ || revision_==std::numeric_limits<std::uint64_t>::max())return false;
        history_[write_]=make_sample(input,at);write_=(write_+1)%64;
        if(write_==read_)read_=(read_+1)%64;
        last_time_=at;++revision_;return true;
    }
    unsigned unread() const {return (write_+64-read_)%64;}
    // One empty-buffer waiter consumes the new record at the sampling event.
    // No allocation or externally visible unread record between append/consume.
    std::optional<Sample> append_for_waiter(Input input,std::uint64_t at){
        if(unread() || !valid_config() || at<=last_time_ || revision_>=std::numeric_limits<std::uint64_t>::max()-1)return {};
        const auto record=make_sample(input,at);history_[write_]=record;write_=(write_+1)%64;read_=write_;
        last_time_=at;revision_+=2;return record;
    }
    std::uint64_t last_sample_time() const {return last_time_;}
    std::optional<Transfer> prepare(unsigned count,bool peek) const {
        // Zero-count behavior is deliberately outside this component's contract.
        if(!count || count>64)return {};
        const auto actual=peek?count:std::min(count,unread());
        std::vector<Sample> records;records.reserve(actual);
        const auto start=(write_+64-actual)%64;
        for(unsigned i=0;i<actual;++i)records.push_back(history_[(start+i)%64]);
        return Transfer(this,revision_,peek,std::move(records));
    }
    // A future HLE must validate the guest destination before committing a read.
    // A new sample or earlier consumption makes an old transfer unusable.
    bool commit(const Transfer &transfer){
        if(transfer.owner_!=this || transfer.revision_!=revision_ || transfer.needs_wait())return false;
        if(transfer.peek_)return true;
        if(revision_==std::numeric_limits<std::uint64_t>::max())return false;
        read_=write_;++revision_;return true;
    }
private:
    bool valid_config() const {return config_ && config_->mode<=1 && config_->cycle==0;}
    Sample make_sample(Input input,std::uint64_t at) const {
        return {std::uint32_t(at),input.buttons,config_->mode?input.x:std::uint8_t(128),config_->mode?input.y:std::uint8_t(128)};
    }
    std::shared_ptr<ControllerConfigServices::State> config_;
    std::array<Sample,64> history_{};
    unsigned write_=1,read_=0;
    std::uint64_t last_time_,revision_=0;
};
}
