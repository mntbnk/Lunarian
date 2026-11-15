#pragma once
#include "atrac-riff-info.hpp"
#include "memory-atrac-decoder.hpp"
#include <memory>
namespace ff4 {
// Isolated host playback groundwork. Eager bounded decode, float output;
// not a sceAtrac ABI/provider, PSP memory layout or timing implementation.
class BufferedAtracTrack {
public:
    static constexpr std::size_t max_pcm_bytes=128u*1024u*1024u;
    struct Render {unsigned frames;bool finished,looped;};
    void open(std::span<const std::uint8_t> bytes){
        // Replacement is transactional, including decoder/metadata failures.
        auto candidate=std::make_unique<State>();candidate->info=AtracRiffInfo::parse(bytes);
        const auto &info=candidate->info;
        const auto raw_scalars=info.raw_frames()*info.channels;
        if(raw_scalars>max_pcm_bytes/sizeof(float))throw std::runtime_error("ATRAC complete PCM exceeds host budget");
        auto pcm=std::make_shared<std::vector<float>>();pcm->reserve(static_cast<std::size_t>(raw_scalars));
        MemoryAtracDecoder decoder;decoder.open(bytes);
        while(auto frame=decoder.next_frame()){
            if(frame->rate!=44100||frame->channels!=int(info.channels)||frame->interleaved.size()!=2048*info.channels||
               frame->interleaved.size()>raw_scalars-pcm->size())throw std::runtime_error("ATRAC decoded frame disagrees with metadata");
            pcm->insert(pcm->end(),frame->interleaved.begin(),frame->interleaved.end());
        }
        if(pcm->size()!=raw_scalars)throw std::runtime_error("ATRAC decoded duration disagrees with packet extent");
        candidate->pcm=std::move(pcm);
        state_=std::move(candidate);
    }
    const AtracRiffInfo &info()const{return state().info;}
    unsigned position()const{return state().position;}
    int loops_remaining()const{return state().loops;}
    // Independent playback cursor over immutable PCM; no new decode/cache copy.
    BufferedAtracTrack fork()const{BufferedAtracTrack result;result.state_=std::make_unique<State>(state());return result;}
    void set_loops(int repeats){
        auto &s=state();if(repeats< -1||(!s.info.loop&&repeats!=0))throw std::runtime_error("ATRAC requested loop unsupported");
        if(repeats&&s.info.loop&&s.position>s.info.loop->end)throw std::runtime_error("ATRAC late loop enable unsupported");
        s.loops=repeats;
    }
    unsigned next_frames()const{
        const auto &s=state();if(s.position>=s.info.sample_count)return 0;
        unsigned count=std::min(2048u-(s.info.leading_skip+s.position)%2048,s.info.sample_count-s.position);
        if(s.loops&&s.info.loop&&s.position<=s.info.loop->end)count=std::min(count,s.info.loop->end+1-s.position);
        return count;
    }
    Render render(std::span<float> destination){
        auto &s=state();const auto count=next_frames();const auto scalars=std::size_t(count)*s.info.channels;
        if(destination.size()<scalars)throw std::runtime_error("ATRAC output span too small");
        // All bounds/refusals precede output and cursor publication.
        const auto begin=(std::size_t(s.info.leading_skip)+s.position)*s.info.channels;
        std::copy_n(s.pcm->begin()+begin,scalars,destination.begin());
        s.position+=count;bool looped=false;
        if(count&&s.loops&&s.info.loop&&s.position==s.info.loop->end+1){
            s.position=s.info.loop->start;if(s.loops>0)--s.loops;looped=true;
        }
        return {count,s.position==s.info.sample_count,looped};
    }
private:
    struct State {AtracRiffInfo info;std::shared_ptr<const std::vector<float>> pcm;unsigned position=0;int loops=0;};
    std::unique_ptr<State> state_;
    State &state(){if(!state_)throw std::runtime_error("ATRAC track not open");return *state_;}
    const State &state()const{if(!state_)throw std::runtime_error("ATRAC track not open");return *state_;}
};
}
