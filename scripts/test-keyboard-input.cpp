#include "keyboard-input-state.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
int main(){try{
    ff4::KeyboardInputState keys;check(!keys.snapshot(true),"unfocused source returned input");keys.key('Z',true);
    keys.focus(true);auto p=keys.snapshot(true);check(p && !p->buttons && p->x==128 && p->y==128,"focus reset");
    for(const auto [code,bit]:std::array<std::pair<unsigned,unsigned>,12>{{{0x26,0x10},{0x27,0x20},{0x28,0x40},{0x25,0x80},{'Q',0x100},{'E',0x200},{'S',0x1000},{'X',0x2000},{'Z',0x4000},{'A',0x8000},{0x0d,8},{8,1}}}){
        keys.key(code,true);keys.key(code,true);check(keys.snapshot(true)->buttons==bit,"key down/repeat mapping");keys.key(code,false);check(!keys.snapshot(true)->buttons,"key release");
    }
    keys.key('Z',true);keys.key(0x26,true);keys.key('J',true);keys.key('K',true);p=keys.snapshot(true);
    check(p->buttons==0x4010 && p->x==0 && p->y==255,"simultaneous digital/analog input");
    keys.key('L',true);keys.key('I',true);p=keys.snapshot(true);check(p->x==128 && p->y==128,"opposing analog keys");
    check(!keys.snapshot(false),"background source returned input");keys.focus(false);keys.key('Z',true);keys.focus(true);
    check(!keys.snapshot(true)->buttons && keys.snapshot(true)->x==128,"stale key survived focus transition");
    keys.key(1000,true);keys.key('B',true);check(!keys.snapshot(true)->buttons,"unmapped key retained");
    keys.close();keys.focus(true);keys.key('Z',true);check(!keys.snapshot(true),"closed source returned input");
    std::cout<<"Keyboard mapping, chords, analog/opposites, repeat/release, focus loss/regain, unknown keys and close refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
