#pragma once
#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <map>
#include <memory>
#include <optional>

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
    struct Core {
        SasCoreSettings settings;SasPcmMixer mixer;
        bool operator==(const Core &)const=default;
    };
    struct State {
        std::map<std::uint32_t,Core> cores;
        std::shared_ptr<SasGuestCoreLayout> layout;
        bool bound=false;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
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
        runtime.register_hle("sceSasCore",0x42778a9f,[shared=state](auto &rt,auto &cpu){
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
            if(!shared->layout){rt.stop("SAS core guest layout unavailable");return;}
            std::array<std::uint8_t,SasGuestCoreLayout::bytes> image;
            try{image=shared->layout->build(settings);}
            catch(...){rt.stop("SAS core layout preparation failed");return;}
            // Allocate/stage host state before changing guest bytes. Swap is
            // nonthrowing after the checked main-RAM write succeeds.
            auto next=shared->cores;next.insert_or_assign(physical,Core{settings,{}});
            rt.memory().copy_in(address,image);shared->cores.swap(next);cpu.set_gpr(2,0);
        });
        for(const auto nid:{0xbd11b7c2u,0xe175ef66u,0x68a46b95u,0x2c8e6ab3u,0x74ae582au,0x07f58c24u})
            runtime.register_hle("sceSasCore",nid,[shared=state,nid](auto &rt,auto &cpu){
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
    }
private:
    static std::optional<std::uint32_t> query_height(psprecomp::Runtime &rt,const SasPcmMixer &mixer,unsigned voice){
        const auto raw=std::min<std::int64_t>(mixer.envelope_status(voice).raw_height,SasEnvelope::maximum);
        if(raw < -0x80000000LL){rt.stop("SAS envelope query raw domain unsupported");return std::nullopt;}
        return static_cast<std::uint32_t>(raw);
    }
};
}
