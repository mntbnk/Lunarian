#pragma once
#include "psprecomp/runtime.hpp"
#include "thread-services.hpp"
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
namespace ff4 {
// A provider initializes the module's load-time resources/state, not every
// future media operation. Unsupported operations must still stop at their API.
// Successful decoder inventory alone is not a load-time implementation.
struct UtilityModuleBackend {
    virtual ~UtilityModuleBackend()=default;
    virtual bool initialize()=0;
};
struct UtilityModuleServices {
    // Immediate completion is only for synthetic state-contract tests. Normal
    // loading needs an explicit timed wait integrated with the thread scheduler.
    enum class CompletionMode { unavailable,synchronous_fixture };
    explicit UtilityModuleServices(CompletionMode mode=CompletionMode::unavailable):completion_mode(mode){}
    static constexpr std::uint32_t already_loaded=0x80111102;
    // Pinned reference-policy load metadata, not a firmware binary or decoder.
    struct AtracLoadRecord {
        std::uint32_t address;
        std::uint32_t size=0x8000,version=0x105,crc=0,bss_size=0x67c,max_contexts=6,context_size=256;
        bool operator==(const AtracLoadRecord &)const=default;
    };
    static constexpr const char *atrac_owner="UtilityModule/302_av_atrac3plus";
    struct State {
        std::map<std::uint32_t,std::shared_ptr<UtilityModuleBackend>> backends;
        std::set<std::uint32_t> loaded;
        bool avcodec_load_state_enabled=false;
        bool sascore_load_state_enabled=false;
        bool atrac_load_state_enabled=false;
        std::optional<AtracLoadRecord> atrac;
        unsigned attempts=0,loads=0,duplicates=0,unavailable=0,failures=0;
        std::uint32_t last_module=0;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
private:
    CompletionMode completion_mode;
public:
    static bool supported(std::uint32_t id){return id==0x300 || id==0x301 || id==0x302;}
    static std::string hex(std::uint32_t id){
        std::ostringstream out;out << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << id;return out.str();
    }
    void provide(std::uint32_t id,std::shared_ptr<UtilityModuleBackend> backend){
        if(!supported(id) || !backend || state->backends.contains(id) || (id==0x300 && state->avcodec_load_state_enabled) ||
            (id==0x301 && state->sascore_load_state_enabled) || (id==0x302 && state->atrac_load_state_enabled))throw std::runtime_error("Invalid/duplicate utility backend registration");
        state->backends.emplace(id,std::move(backend));
    }
    // Bounded HLE load contract for 0x300: loaded-state/dependency ownership,
    // no guest allocation or load-time decoder action. This does not register
    // any Audiocodec/Videocodec/JPEG/media API. Their unsupported imports stop.
    void enable_avcodec_load_state(){
        if(state->avcodec_load_state_enabled || state->backends.contains(0x300))
            throw std::runtime_error("AVCODEC load-state contract already configured");
        state->avcodec_load_state_enabled=true;
    }
    // Reference HLE SASCORE loading has no guest allocation or load callback.
    // Retain ownership only; this does not initialize a SAS core, bind its APIs,
    // render audio, or supply a fabricated guest-core layout.
    void enable_sascore_load_state(){
        if(state->sascore_load_state_enabled || state->backends.contains(0x301))
            throw std::runtime_error("SASCORE load-state contract already configured");
        state->sascore_load_state_enabled=true;
    }
    // Only bind_timed supplies the shared user-memory allocator needed here.
    // No ATRAC API, codec ID, decoder job or playback is enabled by this contract.
    void enable_atrac_load_state(){
        if(state->atrac_load_state_enabled || state->backends.contains(0x302) || state->loaded.contains(0x302) || state->atrac)
            throw std::runtime_error("ATRAC load-state contract already configured");
        state->atrac_load_state_enabled=true;
    }
    void bind(psprecomp::Runtime &rt){
        bind_handler(rt,nullptr,0);
    }
    // Scheduler must outlive this runtime's handler, as with other thread HLEs.
    // The caller explicitly supplies reference-policy timing; it is not a
    // measured PSP latency and receives no DelayThread overhead adjustment.
    void bind_timed(psprecomp::Runtime &rt,ThreadServices &threads,std::uint64_t duration){
        if(!duration)throw std::runtime_error("Utility module delay must be positive");
        bind_handler(rt,&threads,duration);
    }
private:
    void bind_handler(psprecomp::Runtime &rt,ThreadServices *threads,std::uint64_t duration){
        // Runtime owns state/providers through this capture, even after a
        // temporary service facade leaves scope.
        rt.register_hle("sceUtility",0x2a2b3de0,[shared=state,mode=completion_mode,threads,duration](auto &rt,auto &cpu){
            const auto id=cpu.gpr[4];
            if(shared->attempts>=8192){rt.stop("Utility module attempt capacity exceeded");return;}
            ++shared->attempts;shared->last_module=id;
            if(!supported(id)){rt.stop("Utility module ID unsupported: "+hex(id));return;}
            const auto can_complete=[&]{
                if(threads){
                    if(threads->best_ready()?threads->can_request_timed_result(rt,cpu,duration):threads->can_request_idle_timed_result(rt,cpu,duration))return true;
                    rt.stop("Utility module timed wait unsupported: "+hex(id));return false;
                }
                if(mode==CompletionMode::synchronous_fixture)return true;
                rt.stop("Utility module load timing unavailable: "+hex(id));return false;
            };
            const auto complete=[&](std::uint32_t result){
                if(threads)return threads->best_ready()?threads->request_timed_result(rt,cpu,duration,result):threads->request_idle_timed_result(rt,cpu,duration,result);
                cpu.set_gpr(2,result);return true;
            };
            const auto main_ram=[&](std::uint32_t address,std::uint32_t size){
                return address>=psprecomp::GuestMemory::kPhysicalBase &&
                    std::uint64_t(address)+size<=std::uint64_t(psprecomp::GuestMemory::kPhysicalBase)+rt.memory().bytes().size() &&
                    rt.memory().contains(address,size);
            };
            if(id==0x302 && shared->atrac_load_state_enabled){
                const auto valid_record=[&]{
                    if(!threads || !shared->atrac)return false;
                    const auto &record=*shared->atrac;
                    const auto block=threads->memory.blocks.find(record.address);
                    return record==AtracLoadRecord{record.address} && record.address && !(record.address&255) &&
                        record.address>=threads->memory.begin && std::uint64_t(record.address)+record.size<=threads->memory.end &&
                        block!=threads->memory.blocks.end() && block->second.size==record.size && block->second.owner==atrac_owner &&
                        main_ram(record.address,record.size);
                };
                if(shared->loaded.contains(id)!=shared->atrac.has_value() || (shared->atrac && !valid_record())){
                    rt.stop("ATRAC module load state inconsistent");return;
                }
            }
            if(shared->loaded.contains(id)){
                if(!can_complete() || !complete(already_loaded))return;
                ++shared->duplicates;return;
            }
            if(id==0x302 && !shared->loaded.contains(0x300)){
                rt.stop("Utility module dependency unavailable: "+hex(0x300));return;
            }
            if(id==0x302 && shared->atrac_load_state_enabled){
                if(!threads){rt.stop("ATRAC module shared allocator unavailable");return;}
                if(!can_complete())return;
                // Plan on a copy: exhaustion, bad backing and unsafe scheduling
                // cannot consume guest memory, clear RAM or publish load state.
                auto planned=threads->memory;
                const auto address=planned.allocate(0x8000,256,false,atrac_owner);
                if(!address || !main_ram(*address,0x8000)){
                    rt.stop("ATRAC module allocation unavailable");return;
                }
                auto loaded=shared->loaded;loaded.insert(id);
                if(!complete(0))return;
                threads->memory=std::move(planned);
                shared->atrac=AtracLoadRecord{*address};
                // The reference notification clears six 256-byte contexts,
                // not the entire module reservation or its declared BSS span.
                rt.memory().zero(*address,6*256);
                shared->loaded=std::move(loaded);++shared->loads;return;
            }
            const auto found=shared->backends.find(id);
            const bool load_state_only=(id==0x300 && shared->avcodec_load_state_enabled) || (id==0x301 && shared->sascore_load_state_enabled);
            if(!load_state_only && found==shared->backends.end()){
                ++shared->unavailable;rt.stop("Utility module backend unavailable: "+hex(id));return;
            }
            if(!can_complete())return;
            if(!load_state_only)try {
                if(!found->second->initialize()){
                    ++shared->failures;rt.stop("Utility module backend initialization failed: "+hex(id));return;
                }
            }catch(const std::exception &){
                ++shared->failures;rt.stop("Utility module backend initialization threw: "+hex(id));return;
            }catch(...){
                ++shared->failures;rt.stop("Utility module backend initialization threw an unknown exception: "+hex(id));return;
            }
            if(!complete(0))return;
            shared->loaded.insert(id);++shared->loads;
        });
    }
};
}
