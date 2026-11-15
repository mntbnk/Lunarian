#pragma once
#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <map>
#include <memory>
#include <optional>
#if defined(FF4_SAS_GUARDED_PROBE)
#include "sas-aot-memory-guard.hpp"
#endif

namespace ff4 {
struct SasCoreSettings {
    std::uint32_t grain,requested_voices,output_mode,sample_rate;
    bool operator==(const SasCoreSettings &)const=default;
};
// No production layout implementation exists yet. A builder must supply the
// real guest representation; clearing an arbitrary prefix is not initialization.
struct SasGuestCoreLayout {
    static constexpr std::uint32_t bytes=3616;
    virtual ~SasGuestCoreLayout()=default;
    virtual std::array<std::uint8_t,bytes> build(SasCoreSettings)=0;
};
struct SasCoreServices {
    struct VoiceControl {
        std::uint32_t pitch=0x1000;
        SasPcmMixer::Volumes volumes{0x1000,0x1000,0x1000,0x1000};
        SasEnvelope::Parameters envelope{{SasEnvelope::Curve::increase,0},{SasEnvelope::Curve::decrease,0},
            {SasEnvelope::Curve::increase,0},{SasEnvelope::Curve::decrease,0},0x100};
        bool operator==(const VoiceControl &)const=default;
    };
    struct Effects {
        std::int32_t type=-1;std::uint32_t delay=0,feedback=0,left=0,right=0;
        bool dry=true,wet=false;
        bool operator==(const Effects &)const=default;
    };
    struct Core {
        SasCoreSettings settings;SasPcmMixer mixer;
        std::array<VoiceControl,32> controls{};Effects effects{};
        std::array<bool,32> vag_sources{}; // Only sources registered through this adapter own key transitions.
        bool operator==(const Core &)const=default;
    };
    struct State {
        std::map<std::uint32_t,Core> cores;
        std::shared_ptr<SasGuestCoreLayout> layout;
        bool bound=false;
        const psprecomp::Runtime *bound_runtime=nullptr;
        bool render_pending=false; // Exclusive diagnostic lease, not a modeled PSP busy flag.
        std::uint64_t render_serial=0;
#if defined(FF4_SAS_GUARDED_PROBE)
        bool guarded_probe_core=false;
#endif
    };
    std::shared_ptr<State> state=std::make_shared<State>();
#if defined(FF4_SAS_GUARDED_PROBE)
    // Build-only opt-in for the isolated, reviewed, guarded AOT unit. Not
    // available to the normal game build and not a firmware-layout claim.
    void enable_guarded_probe_core(){
        static_assert(SasAotMemoryGuard::end-SasAotMemoryGuard::begin==SasGuestCoreLayout::bytes);
        if(state->bound || state->layout || !state->cores.empty())throw std::runtime_error("Invalid guarded SAS probe setup");
        state->guarded_probe_core=true;
    }
#endif
    static bool ram_range(const psprecomp::GuestMemory &memory,std::uint32_t address,std::uint32_t bytes) {
        const auto physical=psprecomp::GuestMemory::canonical(address);
        return physical>=psprecomp::GuestMemory::kPhysicalBase &&
            std::uint64_t(physical)+bytes<=std::uint64_t(psprecomp::GuestMemory::kPhysicalBase)+memory.size();
    }
    static bool overlaps(std::uint32_t a,std::uint32_t length,std::uint32_t b,std::uint32_t other_length){
        const std::uint64_t x=psprecomp::GuestMemory::canonical(a),y=psprecomp::GuestMemory::canonical(b);
        return x+length>y && y+other_length>x;
    }
    void bind(psprecomp::Runtime &runtime) {
        if(state->bound)throw std::runtime_error("SAS service state already bound to a runtime");
        state->bound=true;
        state->bound_runtime=&runtime;
        runtime.register_hle("sceSasCore",0x42778a9f,[shared=state](auto &rt,auto &cpu){
            if(shared->render_pending){rt.stop("SAS render completion pending");return;}
            const auto address=cpu.gpr[4],physical=psprecomp::GuestMemory::canonical(address);
            const SasCoreSettings settings{cpu.gpr[5],cpu.gpr[6],cpu.gpr[7],cpu.gpr[8]};
            if((address&63) || !ram_range(rt.memory(),address,SasGuestCoreLayout::bytes)){cpu.set_gpr(2,0x80420005);return;}
            if(!settings.requested_voices || settings.requested_voices>32){cpu.set_gpr(2,0x80420002);return;}
            if(settings.grain<64 || settings.grain>2048 || (settings.grain&31)){cpu.set_gpr(2,0x80420001);return;}
            if(settings.output_mode>1){cpu.set_gpr(2,0x80420003);return;}
            if(settings.sample_rate!=44100){cpu.set_gpr(2,0x80420004);return;}
            if(settings.grain&63){rt.stop("SAS grain backend unavailable");return;}
            for(const auto &[base,core]:shared->cores) {
                (void)core;
                if(base!=physical && overlaps(base,SasGuestCoreLayout::bytes,physical,SasGuestCoreLayout::bytes)){
                    rt.stop("SAS overlapping core storage unsupported");return;
                }
            }
            if(!shared->cores.contains(physical) && shared->cores.size()>=4){rt.stop("SAS core capacity exceeded");return;}
            bool opaque=false;
#if defined(FF4_SAS_GUARDED_PROBE)
            opaque=shared->guarded_probe_core;
            if(opaque && physical!=SasAotMemoryGuard::begin){rt.stop("SAS guarded core address unavailable");return;}
#endif
            if(!opaque && !shared->layout){rt.stop("SAS core guest layout unavailable");return;}
            std::array<std::uint8_t,SasGuestCoreLayout::bytes> image;
            try{if(!opaque)image=shared->layout->build(settings);}
            catch(...){rt.stop("SAS core layout preparation failed");return;}
            // Allocate/stage host state before changing guest bytes. Swap is
            // nonthrowing after the checked main-RAM write succeeds.
            auto next=shared->cores;next.insert_or_assign(physical,Core{settings,{}});
            if(!opaque)rt.memory().copy_in(address,image);
            shared->cores.swap(next);cpu.set_gpr(2,0);
        });
        for(const auto nid:{0xbd11b7c2u,0xe175ef66u,0x68a46b95u,0x2c8e6ab3u,0x74ae582au,0x07f58c24u})
            runtime.register_hle("sceSasCore",nid,[shared=state,nid](auto &rt,auto &cpu){
                if(shared->render_pending){rt.stop("SAS render completion pending");return;}
                const auto address=cpu.gpr[4];
                if((address&63) || !ram_range(rt.memory(),address,SasGuestCoreLayout::bytes)){cpu.set_gpr(2,0x80420005);return;}
                const auto found=shared->cores.find(psprecomp::GuestMemory::canonical(address));
                if(found==shared->cores.end()){cpu.set_gpr(2,0x80420100);return;}
                const auto &core=found->second;
                if(nid==0xbd11b7c2){cpu.set_gpr(2,core.settings.grain);return;}
                if(nid==0xe175ef66){cpu.set_gpr(2,core.settings.output_mode);return;}
                if(nid==0x68a46b95 || nid==0x2c8e6ab3){
                    std::uint32_t flags=0;
                    for(unsigned voice=0;voice<32;++voice){
                        const auto status=core.mixer.status(voice);
                        if(nid==0x68a46b95?!status.playing:status.paused)flags|=1u<<voice;
                    }
                    cpu.set_gpr(2,flags);return;
                }
                if(nid==0x74ae582a){
                    if(cpu.gpr[5]>=32){cpu.set_gpr(2,0x80420010);return;}
                    const auto value=query_height(rt,core.mixer,cpu.gpr[5]);if(value)cpu.set_gpr(2,*value);return;
                }
                const auto output=cpu.gpr[5];
                if((output&3) || !ram_range(rt.memory(),output,128)){cpu.set_gpr(2,0x80420014);return;}
                for(const auto &[base,other]:shared->cores){
                    (void)other;
                    if(overlaps(base,SasGuestCoreLayout::bytes,output,128)){rt.stop("SAS envelope output overlaps core storage");return;}
                }
                std::array<std::uint8_t,128> bytes{};
                for(unsigned voice=0;voice<32;++voice){
                    const auto value=query_height(rt,core.mixer,voice);if(!value)return;
                    for(unsigned i=0;i<4;++i)bytes[voice*4+i]=(*value>>(i*8))&255;
                }
                rt.memory().copy_in(output,bytes);cpu.set_gpr(2,0);
            });
        for(const auto nid:{0x440ca7d8u,0xad84d37fu,0xcbcd4f79u,0x019b25ebu,0x9ec3676au,0x5f9529f6u})
            runtime.register_hle("sceSasCore",nid,[shared=state,nid](auto &rt,auto &cpu){
                if(shared->render_pending){rt.stop("SAS render completion pending");return;}
                const auto address=cpu.gpr[4];
                if((address&63) || !ram_range(rt.memory(),address,SasGuestCoreLayout::bytes)){cpu.set_gpr(2,0x80420005);return;}
                const auto found=shared->cores.find(psprecomp::GuestMemory::canonical(address));
                if(found==shared->cores.end()){cpu.set_gpr(2,0x80420100);return;}
                const auto voice=cpu.gpr[5];if(voice>=32){cpu.set_gpr(2,0x80420010);return;}
                if((nid==0x019b25eb || nid==0x9ec3676a) && !(cpu.gpr[6]&15)){cpu.set_gpr(2,0);return;}
                auto next=found->second;auto &control=next.controls[voice];
                if(nid==0x440ca7d8){
                    const SasPcmMixer::Volumes volume{std::bit_cast<std::int32_t>(cpu.gpr[6]),std::bit_cast<std::int32_t>(cpu.gpr[7]),
                        std::bit_cast<std::int32_t>(cpu.gpr[8]),std::bit_cast<std::int32_t>(cpu.gpr[9])};
                    for(auto gain:{volume.left,volume.right,volume.send_left,volume.send_right})
                        if(gain < -4096 || gain > 4096){cpu.set_gpr(2,0x80420018);return;}
                    control.volumes=volume;
                }else if(nid==0xad84d37f){
                    if(cpu.gpr[6]<1 || cpu.gpr[6]>0x4000){cpu.set_gpr(2,0x80420012);return;}
                    if(cpu.gpr[6]!=0x1000){rt.stop("SAS pitch resampling unavailable");return;}
                    control.pitch=cpu.gpr[6];
                }else{
                    SasEnvelope envelope;envelope.configure(control.envelope);
                    if(nid==0x5f9529f6 && cpu.gpr[6]>SasEnvelope::maximum){rt.stop("SAS sustain domain unavailable");return;}
                    try{
                        if(nid==0xcbcd4f79)envelope.simple(cpu.gpr[6],cpu.gpr[7]);
                        if(nid==0x019b25eb)envelope.rates(cpu.gpr[6],{cpu.gpr[7],cpu.gpr[8],cpu.gpr[9],cpu.gpr[10]});
                        if(nid==0x9ec3676a)envelope.modes(cpu.gpr[6],{cpu.gpr[7],cpu.gpr[8],cpu.gpr[9],cpu.gpr[10]});
                        if(nid==0x5f9529f6)envelope.sustain_level(cpu.gpr[6]);
                    }catch(const std::runtime_error &){cpu.set_gpr(2,nid==0x019b25eb?0x80420019:0x80420013);return;}
                    control.envelope=envelope.parameters();
                }
                try{
                    if(next.mixer.status(voice).configured){
                        if(nid==0x440ca7d8)next.mixer.volume(voice,control.volumes);
                        else if(nid!=0xad84d37f)next.mixer.envelope(voice,control.envelope);
                    }
                }catch(const std::runtime_error &){rt.stop("SAS live control backend unavailable");return;}
                found->second=next;cpu.set_gpr(2,0);
            });
        for(const auto nid:{0x99944089u,0x76f01acau,0xa0cf2fa4u,0x787d04d5u})
            runtime.register_hle("sceSasCore",nid,[shared=state,nid](auto &rt,auto &cpu){
                if(shared->render_pending){rt.stop("SAS render completion pending");return;}
                const auto address=cpu.gpr[4];
                if((address&63) || !ram_range(rt.memory(),address,SasGuestCoreLayout::bytes)){cpu.set_gpr(2,0x80420005);return;}
                const auto found=shared->cores.find(psprecomp::GuestMemory::canonical(address));
                if(found==shared->cores.end()){cpu.set_gpr(2,0x80420100);return;}
                auto next=found->second;
                if(nid==0x787d04d5){
                    for(unsigned voice=0;voice<32;++voice)if(cpu.gpr[5]&(1u<<voice))next.mixer.pause(voice,cpu.gpr[6]!=0);
                }else{
                    const auto voice=cpu.gpr[5];if(voice>=32){cpu.set_gpr(2,0x80420010);return;}
                    const auto status=next.mixer.status(voice);
                    if(nid==0x99944089){
                        const auto source=cpu.gpr[6],bytes=cpu.gpr[7],loop=cpu.gpr[8];
                        if(!bytes || (bytes&15)){cpu.set_gpr(2,0x80420014);return;}
                        if(loop>1){cpu.set_gpr(2,0x80420015);return;}
                        if((bytes&0x80000000) || (source&15) || !ram_range(rt.memory(),source,bytes)){
                            rt.stop("SAS VAG source domain unavailable");return;
                        }
                        for(const auto &[base,other]:shared->cores){
                            (void)other;
                            if(overlaps(source,bytes,base,SasGuestCoreLayout::bytes)){rt.stop("SAS source overlaps core storage");return;}
                        }
                        if(next.vag_sources[voice] && next.mixer.matches_vag_source(voice,source,bytes,loop!=0)){
                            cpu.set_gpr(2,0);return;
                        }
                        if(status.playing){
                            if(!next.vag_sources[voice]){rt.stop("SAS active source replacement unavailable");return;}
                            try{next.mixer.replace_active_vag(rt.memory(),voice,source,bytes,loop!=0);}
                            catch(const std::runtime_error &){rt.stop("SAS active VAG replacement backend unavailable");return;}
                        }else{
                            try{
                                next.mixer.configure_vag(rt.memory(),voice,source,bytes,loop!=0);
                                next.mixer.volume(voice,next.controls[voice].volumes);
                                next.mixer.envelope(voice,next.controls[voice].envelope);
                                next.mixer.pause(voice,status.paused);
                            }catch(const std::runtime_error &){rt.stop("SAS VAG source backend unavailable");return;}
                        }
                        next.vag_sources[voice]=true;
                    }else{
                        if(!next.vag_sources[voice]){rt.stop("SAS playback source unavailable");return;}
                        if(status.paused || (nid==0x76f01aca?status.keyed:!status.keyed)){cpu.set_gpr(2,0x80420016);return;}
                        try{
                            if(nid==0x76f01aca){
                                if(status.playing)next.mixer.restart_released_vag(voice);
                                else next.mixer.start(voice);
                            }
                            else next.mixer.release(voice);
                        }catch(const std::runtime_error &){rt.stop("SAS key transition backend unavailable");return;}
                    }
                }
                found->second=next;cpu.set_gpr(2,0);
            });
    }
private:
    static std::optional<std::uint32_t> query_height(psprecomp::Runtime &rt,const SasPcmMixer &mixer,unsigned voice){
        const auto raw=std::min<std::int64_t>(mixer.envelope_status(voice).raw_height,SasEnvelope::maximum);
        if(raw < -0x80000000LL){rt.stop("SAS envelope query raw domain unsupported");return std::nullopt;}
        return static_cast<std::uint32_t>(raw);
    }
};
}
