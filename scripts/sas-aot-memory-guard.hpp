#pragma once
#include "psprecomp/guest_memory.hpp"
#include <stdexcept>
namespace ff4 {
// Probe-only AOT view. HLE owns opaque core state; a translated direct access
// must stop instead of reading guessed firmware bytes. Not used by normal boot.
class SasAotMemoryGuard {
public:
    static constexpr std::uint32_t begin=0x08b08980,end=0x08b097a0;
    explicit SasAotMemoryGuard(psprecomp::GuestMemory::AotFastView &view):view_(view){}
    std::uint8_t aot_load8(std::uint32_t address)const{check(address,1,false);return view_.aot_load8(address);}
    std::uint16_t aot_load16(std::uint32_t address)const{check(address,2,false);return view_.aot_load16(address);}
    std::uint32_t aot_load32(std::uint32_t address)const{check(address,4,false);return view_.aot_load32(address);}
    void aot_store8(std::uint32_t address,std::uint8_t value){check(address,1,true);view_.aot_store8(address,value);}
    void aot_store16(std::uint32_t address,std::uint16_t value){check(address,2,true);view_.aot_store16(address,value);}
    void aot_store32(std::uint32_t address,std::uint32_t value){check(address,4,true);view_.aot_store32(address,value);}
private:
    psprecomp::GuestMemory::AotFastView &view_;
    static void check(std::uint32_t address,unsigned length,bool write){
        const std::uint64_t first=psprecomp::GuestMemory::canonical(address);
        if(first<end && first+length>begin)
            throw std::runtime_error(write?"Direct AOT write to opaque SAS core":"Direct AOT read from opaque SAS core");
    }
};
}
