#pragma once
#include "psprecomp/runtime.hpp"
#include <memory>
namespace ff4 {
// Read-only address query over the framework's existing PSP EDRAM image.
// No GE callbacks, list execution, synchronization or renderer is installed.
struct GeEdramServices {
    struct State {unsigned queries=0,refused=0;};
    std::shared_ptr<State> state=std::make_shared<State>();
    void bind(psprecomp::Runtime &rt){
        rt.register_hle("sceGe_user",0xe47e40e4,[owned=state](auto &runtime,auto &cpu){
            using Memory=psprecomp::GuestMemory;
            const auto &memory=runtime.memory();
            if(memory.vram_size()!=Memory::kVramSize || !memory.raw_pointer(Memory::kVramPhysicalBase,Memory::kVramSize)){
                ++owned->refused;runtime.stop("EDRAM query requires the existing backed PSP VRAM image");return;
            }
            ++owned->queries;cpu.set_gpr(2,Memory::kVramPhysicalBase);
        });
    }
};
}
