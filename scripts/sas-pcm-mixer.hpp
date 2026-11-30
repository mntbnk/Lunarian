#pragma once
#include "psprecomp/guest_memory.hpp"
#include "vag-decoder.hpp"
#include "sas-envelope.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>
namespace ff4 {
// Backend mixing stage only. No PSP import/provider is registered here.
// Choose explicit input heights or explicitly configured owned envelopes.
class SasPcmMixer {
public:
    static constexpr std::size_t voice_count=32;
    static constexpr std::uint32_t envelope_max=0x40000000;
    enum class Layout { stereo_dry,raw_four_planes };
    struct Volumes {
        std::int32_t left=0x1000,right=0x1000,send_left=0,send_right=0;
        bool operator==(const Volumes &)const=default;
    };
    struct Status {
        std::uint64_t cursor=0;
        bool configured=false,playing=false,paused=false,ended=false,keyed=false;
        bool operator==(const Status &)const=default;
    };
    struct Output {
        std::uint32_t address,frames;
        Layout layout=Layout::stereo_dry;
        bool include_input=false;
        std::uint32_t input_left=0x1000,input_right=0x1000;
        bool ignore_wet_sends=false;
    };
    void configure(const psprecomp::GuestMemory &memory,std::size_t index,std::uint32_t address,
                   std::uint32_t samples,std::int32_t loop_start=-1) {
        valid_index(index);
        if(!samples || samples>0x1000000 || (address&1) || !ram_range(memory,address,std::uint64_t(samples)*2) ||
           loop_start < -1 || (loop_start>=0 && std::uint32_t(loop_start)>=samples))
            throw std::runtime_error("SAS PCM source/loop unsupported");
        if(voices_[index].status.playing)throw std::runtime_error("SAS PCM active source replacement unsupported");
        Voice voice;voice.address=address;voice.samples=samples;voice.loop_start=loop_start;voice.status.configured=true;
        voices_[index]=voice;
    }
    void configure_vag(const psprecomp::GuestMemory &memory,std::size_t index,std::uint32_t address,
                       std::uint32_t bytes,bool loop=false) {
        valid_index(index);
        if(voices_[index].status.playing)throw std::runtime_error("SAS VAG active source replacement unsupported");
        Voice voice;voice.vag.configure(memory,address,bytes,loop);
        voice.address=address;voice.encoded_bytes=bytes;voice.is_vag=true;voice.vag_loop=loop;voice.status.configured=true;
        voices_[index]=voice;
    }
    bool matches_vag_source(std::size_t index,std::uint32_t address,std::uint32_t bytes,bool loop)const{
        valid_index(index);const auto &voice=voices_[index];
        // Raw pointer identity is intentional: mirrored addresses have not
        // been demonstrated equivalent for source replacement semantics.
        return voice.status.configured && voice.is_vag && voice.address==address && voice.encoded_bytes==bytes && voice.vag_loop==loop;
    }
    // Replace only the decoder/source of an established owned VAG voice.
    // Startup/resampler handover is not modeled; retain that explicit refusal.
    void replace_active_vag(const psprecomp::GuestMemory &memory,std::size_t index,std::uint32_t address,std::uint32_t bytes,bool loop){
        valid_index(index);auto voice=voices_[index];
        if(!voice.is_vag || !voice.status.configured || !voice.status.playing || voice.start_delay || !voice.envelope.status().configured)
            throw std::runtime_error("SAS active VAG replacement state unsupported");
        VagDecoder decoder;decoder.configure(memory,address,bytes,loop);
        voice.vag=decoder;voice.address=address;voice.encoded_bytes=bytes;voice.vag_loop=loop;voice.status.cursor=0;
        voices_[index]=voice;
    }
    void volume(std::size_t index,Volumes value) {
        valid_index(index);
        for(auto gain:{value.left,value.right,value.send_left,value.send_right})
            if(gain < -0x1000 || gain > 0x1000)throw std::runtime_error("SAS PCM volume unsupported");
        voices_[index].volumes=value;
    }
    void start(std::size_t index) {
        valid_index(index);auto voice=voices_[index];
        if(!voice.status.configured || voice.status.playing)throw std::runtime_error("SAS PCM start state unsupported");
        if(voice.envelope.status().configured) {
            voice.envelope.key_on();voice.start_delay=voice.is_vag?33:32;
        }
        voice.status.cursor=0;voice.status.playing=true;voice.status.ended=false;voice.status.keyed=true;
        if(voice.is_vag)voice.vag.restart();
        voices_[index]=voice;
    }
    void envelope(std::size_t index,SasEnvelope::Parameters parameters) {
        valid_index(index);auto &voice=voices_[index];
        if(!voice.status.configured || (voice.status.playing && !voice.envelope.status().configured))
            throw std::runtime_error("SAS owned envelope setup state unsupported");
        voice.envelope.configure(parameters);
    }
    // Narrow key-on transition for an owned VAG that is still releasing.
    // Ordinary start() retains its strict stopped-source contract.
    void restart_released_vag(std::size_t index) {
        valid_index(index);auto voice=voices_[index];
        if(!voice.is_vag || !voice.status.configured || !voice.status.playing || voice.status.paused || voice.status.keyed ||
           !voice.envelope.status().configured || voice.envelope.status().phase!=SasEnvelope::Phase::release)
            throw std::runtime_error("SAS VAG release restart state unsupported");
        voice.envelope.end();voice.envelope.key_on();voice.vag.restart();
        voice.start_delay=33;voice.status.cursor=0;voice.status.ended=false;voice.status.keyed=true;
        voices_[index]=voice;
    }
    void release(std::size_t index) {
        valid_index(index);auto &voice=voices_[index];
        if(!voice.status.playing)throw std::runtime_error("SAS owned envelope release state unsupported");
        voice.envelope.key_off();voice.start_delay=0;voice.status.keyed=false;
    }
    void envelope_rates(std::size_t index,std::uint32_t mask,std::array<std::uint32_t,4> values){
        valid_index(index);voices_[index].envelope.rates(mask,values);
    }
    void envelope_modes(std::size_t index,std::uint32_t mask,std::array<std::uint32_t,4> values){
        valid_index(index);voices_[index].envelope.modes(mask,values);
    }
    void envelope_sustain(std::size_t index,std::uint32_t level){valid_index(index);voices_[index].envelope.sustain_level(level);}
    void envelope_simple(std::size_t index,std::uint32_t first,std::uint32_t second){
        envelope(index,SasEnvelope::decode_simple(first,second));
    }
    SasEnvelope::Status envelope_status(std::size_t index)const{valid_index(index);return voices_[index].envelope.status();}
    void pause(std::size_t index,bool paused){valid_index(index);voices_[index].status.paused=paused;}
    // Immediate backend stop, not PSP KeyOff (which needs a real release envelope).
    void stop(std::size_t index){valid_index(index);finish(voices_[index]);}
    Status status(std::size_t index)const{valid_index(index);return voices_[index].status;}
    std::array<Status,voice_count> statuses()const{
        std::array<Status,voice_count> result;for(std::size_t i=0;i<voice_count;++i)result[i]=voices_[i].status;return result;
    }
    bool operator==(const SasPcmMixer &)const=default;
    // Q30 envelopes, voice-major [voice * frames + frame]. Unity source pitch
    // only. Dry output refuses nonzero sends: wet processing cannot be discarded.
    void render(psprecomp::GuestMemory &memory,Output output,std::span<const std::uint32_t> envelopes) {
        render_impl(memory,output,envelopes,false);
    }
    // Backend unity-pitch start model: PCM holds source for 32 frames, VAG 33.
    // This does not implement the PSP resampler's prefetch/history or ABI.
    void render_enveloped(psprecomp::GuestMemory &memory,Output output) {
        render_impl(memory,output,{},true);
    }
private:
    void render_impl(psprecomp::GuestMemory &memory,Output output,std::span<const std::uint32_t> envelopes,bool owned) {
        if(output.frames<64 || output.frames>2048 || (output.frames&63) ||
           (!owned && envelopes.size()!=voice_count*output.frames) || output.input_left>0x1000 || output.input_right>0x1000)
            throw std::runtime_error("SAS PCM grain/envelope/input volume unsupported");
        if(output.layout!=Layout::stereo_dry && output.layout!=Layout::raw_four_planes)
            throw std::runtime_error("SAS PCM output layout unsupported");
        if(output.include_input && output.layout!=Layout::stereo_dry)
            throw std::runtime_error("SAS PCM input mix requires stereo layout");
        const auto output_bytes=output.frames*(output.layout==Layout::stereo_dry?4u:8u);
        if((output.address&1) || !ram_range(memory,output.address,output_bytes))
            throw std::runtime_error("SAS PCM output range unsupported");
        for(auto height:envelopes)if(height>envelope_max)throw std::runtime_error("SAS PCM envelope height unsupported");
        for(const auto &voice:voices_)if(voice.status.playing) {
            if(voice.envelope.status().configured!=owned)
                throw std::runtime_error("SAS render envelope ownership mismatch");
            const auto source_bytes=voice.is_vag?voice.encoded_bytes:voice.samples*2;
            if(!memory.contains(voice.address,source_bytes) ||
               overlaps(voice.address,source_bytes,output.address,output_bytes))
                throw std::runtime_error("SAS PCM active source/output range unsupported");
            if(output.layout==Layout::stereo_dry && !output.ignore_wet_sends && (voice.volumes.send_left || voice.volumes.send_right))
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
                if(owned && voice.start_delay) {
                    --voice.start_delay;voice.envelope.advance();continue;
                }
                std::int16_t sample;
                if(voice.is_vag) {
                    const auto decoded=voice.vag.next(memory);
                    if(!decoded){finish(voice);continue;}
                    sample=*decoded;
                } else sample=std::bit_cast<std::int16_t>(memory.load16(voice.address+voice.status.cursor*2));
                const auto height=owned?voice.envelope.height():envelopes[voice_index*output.frames+frame];
                // Round Q30 height to Q15, then round the enveloped sample.
                // Signed ties round toward positive infinity. Channel gains
                // follow separately; do not collapse these quantization steps.
                const auto envelope_q15=(std::int64_t(height)+0x4000)>>15;
                const auto enveloped=(std::int64_t(sample)*envelope_q15+0x4000)>>15;
                const std::array gains{voice.volumes.left,voice.volumes.right,voice.volumes.send_left,voice.volumes.send_right};
                for(unsigned bus=0;bus<4;++bus) {
                    const auto scaled=enveloped*gains[bus];
                    // Sends retain Q12 fractions until all voices are summed.
                    buses[bus][frame]+=bus<2?scaled>>12:scaled;
                }
                ++voice.status.cursor;
                if(owned)voice.envelope.advance();
                if(voice.is_vag) {
                    if(voice.vag.ended())finish(voice);
                } else if(voice.status.cursor==voice.samples) {
                    if(voice.loop_start>=0)voice.status.cursor=voice.loop_start;
                    else finish(voice);
                }
                if(owned && voice.envelope.status().phase==SasEnvelope::Phase::off)finish(voice);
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
            } else for(unsigned bus=0;bus<4;++bus)
                put(bus*output.frames+frame,bus<2?buses[bus][frame]:buses[bus][frame]>>12);
        }
        memory.copy_in(output.address,bytes);voices_=next;
    }
    struct Voice {
        std::uint32_t address=0,samples=0,encoded_bytes=0;std::int32_t loop_start=-1;
        bool is_vag=false,vag_loop=false;VagDecoder vag;Volumes volumes;Status status;
        SasEnvelope envelope;std::uint32_t start_delay=0;
        bool operator==(const Voice &)const=default;
    };
    std::array<Voice,voice_count> voices_{};
    static void finish(Voice &voice){
        voice.status.playing=false;voice.status.ended=true;voice.status.keyed=false;voice.start_delay=0;voice.envelope.end();
    }
    static void valid_index(std::size_t index){if(index>=voice_count)throw std::runtime_error("SAS PCM voice index unsupported");}
    // Main RAM only: VRAM has additional mirrors outside this overlap model.
    static bool ram_range(const psprecomp::GuestMemory &memory,std::uint32_t address,std::uint64_t bytes){
        const auto physical=psprecomp::GuestMemory::canonical(address);
        return physical>=psprecomp::GuestMemory::kPhysicalBase &&
            std::uint64_t(physical)+bytes<=std::uint64_t(psprecomp::GuestMemory::kPhysicalBase)+memory.size();
    }
    static bool overlaps(std::uint32_t a,std::uint32_t alen,std::uint32_t b,std::uint32_t blen){
        const std::uint64_t ca=psprecomp::GuestMemory::canonical(a),cb=psprecomp::GuestMemory::canonical(b);
        return ca+alen>cb && cb+blen>ca;
    }
};
}
