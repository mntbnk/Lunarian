#pragma once
#include "psprecomp/guest_memory.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>
namespace ff4 {
// Backend mixing stage only. No PSP import/provider is registered here.
// Envelopes are required input, never invented attack/release behavior.
class SasPcmMixer {
public:
    static constexpr std::size_t voice_count=32;
    static constexpr std::uint32_t envelope_max=0x40000000;
    enum class Layout { stereo_dry,raw_four_planes };
    struct Volumes { std::int32_t left=0x1000,right=0x1000,send_left=0,send_right=0; };
    struct Status {
        std::uint32_t cursor=0;
        bool configured=false,playing=false,paused=false,ended=false;
        bool operator==(const Status &)const=default;
    };
    struct Output {
        std::uint32_t address,frames;
        Layout layout=Layout::stereo_dry;
        bool include_input=false;
        std::uint32_t input_left=0x1000,input_right=0x1000;
    };
    void configure(const psprecomp::GuestMemory &memory,std::size_t index,std::uint32_t address,
                   std::uint32_t samples,std::int32_t loop_start=-1) {
        valid_index(index);
        if(!samples || samples>0x1000000 || (address&1) || !memory.contains(address,std::uint64_t(samples)*2) ||
           loop_start < -1 || (loop_start>=0 && std::uint32_t(loop_start)>=samples))
            throw std::runtime_error("SAS PCM source/loop unsupported");
        if(voices_[index].status.playing)throw std::runtime_error("SAS PCM active source replacement unsupported");
        Voice voice;voice.address=address;voice.samples=samples;voice.loop_start=loop_start;voice.status.configured=true;
        voices_[index]=voice;
    }
    void volume(std::size_t index,Volumes value) {
        valid_index(index);
        for(auto gain:{value.left,value.right,value.send_left,value.send_right})
            if(gain < -0x1000 || gain > 0x1000)throw std::runtime_error("SAS PCM volume unsupported");
        voices_[index].volumes=value;
    }
    void start(std::size_t index) {
        valid_index(index);auto &voice=voices_[index];
        if(!voice.status.configured || voice.status.playing)throw std::runtime_error("SAS PCM start state unsupported");
        voice.status.cursor=0;voice.status.playing=true;voice.status.ended=false;
    }
    void pause(std::size_t index,bool paused){valid_index(index);voices_[index].status.paused=paused;}
    // Immediate backend stop, not PSP KeyOff (which needs a real release envelope).
    void stop(std::size_t index){valid_index(index);voices_[index].status.playing=false;voices_[index].status.ended=true;}
    Status status(std::size_t index)const{valid_index(index);return voices_[index].status;}
    std::array<Status,voice_count> statuses()const{
        std::array<Status,voice_count> result;for(std::size_t i=0;i<voice_count;++i)result[i]=voices_[i].status;return result;
    }
    // Q30 envelopes, voice-major [voice * frames + frame]. Unity source pitch
    // only. Dry output refuses nonzero sends: wet processing cannot be discarded.
    void render(psprecomp::GuestMemory &memory,Output output,std::span<const std::uint32_t> envelopes) {
        if(output.frames<64 || output.frames>2048 || (output.frames&63) ||
           envelopes.size()!=voice_count*output.frames || output.input_left>0x1000 || output.input_right>0x1000)
            throw std::runtime_error("SAS PCM grain/envelope/input volume unsupported");
        if(output.layout!=Layout::stereo_dry && output.layout!=Layout::raw_four_planes)
            throw std::runtime_error("SAS PCM output layout unsupported");
        if(output.include_input && output.layout!=Layout::stereo_dry)
            throw std::runtime_error("SAS PCM input mix requires stereo layout");
        const auto output_bytes=output.frames*(output.layout==Layout::stereo_dry?4u:8u);
        if((output.address&1) || !memory.contains(output.address,output_bytes))
            throw std::runtime_error("SAS PCM output range unsupported");
        for(auto height:envelopes)if(height>envelope_max)throw std::runtime_error("SAS PCM envelope height unsupported");
        for(const auto &voice:voices_)if(voice.status.playing) {
            if(!memory.contains(voice.address,std::uint64_t(voice.samples)*2) ||
               overlaps(voice.address,voice.samples*2,output.address,output_bytes))
                throw std::runtime_error("SAS PCM active source/output range unsupported");
            if(output.layout==Layout::stereo_dry && (voice.volumes.send_left || voice.volumes.send_right))
                throw std::runtime_error("SAS PCM wet effect processing unavailable");
        }
        // Allocate and validate before mutation. Render from staged voice state
        // into private output, then commit both together after all reads succeed.
        auto next=voices_;
        std::array<std::vector<std::int64_t>,4> buses;
        for(auto &bus:buses)bus.resize(output.frames);
        for(std::size_t voice_index=0;voice_index<voice_count;++voice_index) {
            auto &voice=next[voice_index];
            for(std::uint32_t frame=0;frame<output.frames;++frame) {
                if(!voice.status.playing || voice.status.paused)continue;
                const auto sample=std::bit_cast<std::int16_t>(memory.load16(voice.address+voice.status.cursor*2));
                const auto height=envelopes[voice_index*output.frames+frame];
                const std::array gains{voice.volumes.left,voice.volumes.right,voice.volumes.send_left,voice.volumes.send_right};
                for(unsigned bus=0;bus<4;++bus)
                    buses[bus][frame]+=(std::int64_t(sample)*gains[bus]*height)>>42;
                if(++voice.status.cursor==voice.samples) {
                    if(voice.loop_start>=0)voice.status.cursor=voice.loop_start;
                    else {voice.status.playing=false;voice.status.ended=true;}
                }
            }
        }
        std::vector<std::uint8_t> bytes(output_bytes);
        auto put=[&](std::size_t sample,std::int64_t value){
            const auto clipped=static_cast<std::int16_t>(std::clamp<std::int64_t>(value,-32768,32767));
            const auto bits=std::bit_cast<std::uint16_t>(clipped);bytes[sample*2]=bits&255;bytes[sample*2+1]=bits>>8;
        };
        for(std::uint32_t frame=0;frame<output.frames;++frame) {
            if(output.layout==Layout::stereo_dry) {
                for(unsigned side=0;side<2;++side) {
                    auto value=buses[side][frame];
                    if(output.include_input) {
                        const auto input=std::bit_cast<std::int16_t>(memory.load16(output.address+frame*4+side*2));
                        value+=(std::int64_t(input)*(side?output.input_right:output.input_left))>>12;
                    }
                    put(frame*2+side,value);
                }
            } else for(unsigned bus=0;bus<4;++bus)put(bus*output.frames+frame,buses[bus][frame]);
        }
        memory.copy_in(output.address,bytes);voices_=next;
    }
private:
    struct Voice { std::uint32_t address=0,samples=0;std::int32_t loop_start=-1;Volumes volumes;Status status; };
    std::array<Voice,voice_count> voices_{};
    static void valid_index(std::size_t index){if(index>=voice_count)throw std::runtime_error("SAS PCM voice index unsupported");}
    static bool overlaps(std::uint32_t a,std::uint32_t alen,std::uint32_t b,std::uint32_t blen){
        const std::uint64_t ca=psprecomp::GuestMemory::canonical(a),cb=psprecomp::GuestMemory::canonical(b);
        return ca+alen>cb && cb+blen>ca;
    }
};
}
