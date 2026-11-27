#pragma once
#include "psprecomp/runtime.hpp"
#include <map>
#include <memory>
namespace ff4 {
// Creation only. Wait/set/clear/poll/delete and callback-driven signaling are
// intentionally unbound until their state and scheduling contracts exist.
struct EventFlagCreationServices {
    struct Object {std::string name;std::uint32_t attributes,initial_pattern,current_pattern;unsigned waiting=0;bool operator==(const Object &)const=default;};
    struct State {std::map<std::uint32_t,Object> objects;std::uint32_t next_id=0x6000;unsigned creates=0,refused=0;};
    std::shared_ptr<State> state=std::make_shared<State>();
    void bind(psprecomp::Runtime &rt){
        rt.register_hle("ThreadManForUser",0x55c20a00,[owned=state](auto &runtime,auto &cpu){
            auto refuse=[&](const char *why){++owned->refused;runtime.stop(why);};
            const auto name=cpu.gpr[4],attributes=cpu.gpr[5],pattern=cpu.gpr[6];
            if((attributes!=0 && attributes!=0x200) || cpu.gpr[7]){refuse("Unsupported event-flag creation attributes/options");return;}
            if(!name){refuse("Unsupported event-flag name address");return;}
            std::string text;
            for(unsigned i=0;i<31;++i){const auto address=std::uint64_t(name)+i;
                if(address>0xffffffff || !runtime.memory().contains(static_cast<std::uint32_t>(address))){refuse("Unsupported event-flag name range");return;}
                const auto value=runtime.memory().load8(static_cast<std::uint32_t>(address));if(!value)break;text.push_back(static_cast<char>(value));
            }
            const auto id=owned->next_id;
            if(id<0x6000 || id>=0x7000 || owned->objects.contains(id)){refuse("Diagnostic event-flag ID capacity/state unsupported");return;}
            owned->objects.emplace(id,Object{text,attributes,pattern,pattern,0});++owned->next_id;++owned->creates;cpu.set_gpr(2,id);
        });
    }
};
}
