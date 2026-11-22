#pragma once
#include "controller-samples.hpp"
namespace ff4 {
// Only mapped virtual keys received by our focused window are retained.
// A focus transition resets held state; unfocused/closed input is unavailable.
class KeyboardInputState {
public:
    void focus(bool value){focused_=value;keys_.fill(false);}
    void close(){closed_=true;focus(false);}
    bool key(unsigned code,bool down){if(!focused_ || closed_ || !mapped(code))return false;keys_[code]=down;return true;}
    std::optional<ControllerSamples::Input> snapshot(bool foreground) const {
        if(!foreground || !focused_ || closed_)return {};
        std::uint32_t buttons=0;
        for(const auto [key,bit]:button_keys)if(keys_[key])buttons|=bit;
        auto axis=[&](unsigned low,unsigned high){return std::uint8_t(keys_[low]==keys_[high]?128:(keys_[low]?0:255));};
        return ControllerSamples::Input{buttons,axis('J','L'),axis('I','K')};
    }
private:
    static constexpr std::array<std::pair<unsigned,std::uint32_t>,12> button_keys{{
        {0x26,0x10},{0x27,0x20},{0x28,0x40},{0x25,0x80},{'Q',0x100},{'E',0x200},
        {'S',0x1000},{'X',0x2000},{'Z',0x4000},{'A',0x8000},{0x0d,0x8},{0x08,0x1}}};
    static bool mapped(unsigned key){
        for(const auto [code,bit]:button_keys){(void)bit;if(key==code)return true;}
        return key=='I' || key=='J' || key=='K' || key=='L';
    }
    std::array<bool,256> keys_{};bool focused_=false,closed_=false;
};
}
