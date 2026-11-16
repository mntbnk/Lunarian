#pragma once
#include "psprecomp/runtime.hpp"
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
    struct State {
        std::map<std::uint32_t,std::shared_ptr<UtilityModuleBackend>> backends;
        std::set<std::uint32_t> loaded;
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
        if(!supported(id) || !backend || state->backends.contains(id))throw std::runtime_error("Invalid/duplicate utility backend registration");
        state->backends.emplace(id,std::move(backend));
    }
    void bind(psprecomp::Runtime &rt){
        // Runtime owns state/providers through this capture, even after a
        // temporary service facade leaves scope.
        rt.register_hle("sceUtility",0x2a2b3de0,[shared=state,mode=completion_mode](auto &rt,auto &cpu){
            const auto id=cpu.gpr[4];
            if(shared->attempts>=8192){rt.stop("Utility module attempt capacity exceeded");return;}
            ++shared->attempts;shared->last_module=id;
            if(!supported(id)){rt.stop("Utility module ID unsupported: "+hex(id));return;}
            if(shared->loaded.contains(id)){
                if(mode!=CompletionMode::synchronous_fixture){rt.stop("Utility module load timing unavailable: "+hex(id));return;}
                ++shared->duplicates;cpu.set_gpr(2,already_loaded);return;
            }
            if(id==0x302 && !shared->loaded.contains(0x300)){
                rt.stop("Utility module dependency unavailable: "+hex(0x300));return;
            }
            const auto found=shared->backends.find(id);
            if(found==shared->backends.end()){
                ++shared->unavailable;rt.stop("Utility module backend unavailable: "+hex(id));return;
            }
            if(mode!=CompletionMode::synchronous_fixture){rt.stop("Utility module load timing unavailable: "+hex(id));return;}
            try {
                if(!found->second->initialize()){
                    ++shared->failures;rt.stop("Utility module backend initialization failed: "+hex(id));return;
                }
            }catch(const std::exception &){
                ++shared->failures;rt.stop("Utility module backend initialization threw: "+hex(id));return;
            }catch(...){
                ++shared->failures;rt.stop("Utility module backend initialization threw an unknown exception: "+hex(id));return;
            }
            shared->loaded.insert(id);++shared->loads;cpu.set_gpr(2,0);
        });
    }
};
}
