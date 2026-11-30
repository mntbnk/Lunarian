#include "ge-callback-services.hpp"
#include "thread-services.hpp"
#include <bit>
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::GeCallbackServices service;
    static constexpr unsigned address=0x08801000;
    Fixture(){
        service.bind(rt);for(unsigned i=1;i<32;++i)rt.cpu().set_gpr(i,0x12400000+i);
        rt.cpu().set_fpr_bits(7,0x7fc12345);rt.cpu().vfpu[18]=std::bit_cast<float>(0x7fc54321u);
        rt.memory().store32(0x04000000,0xabcdef12);
        descriptor({0x08802000,0xdeadbeef,0x08803000,0xffffffff});
    }
    void descriptor(ff4::GeCallbackServices::Descriptor value){
        rt.memory().store32(address,value.signal);rt.memory().store32(address+4,value.signal_argument);
        rt.memory().store32(address+8,value.finish);rt.memory().store32(address+12,value.finish_argument);
    }
    void call(unsigned pointer,unsigned expected_id,bool refused=false){
        rt.cpu().set_gpr(4,pointer);auto expected=rt.cpu();if(!refused)expected.set_gpr(2,expected_id);
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto slots=service.state->slots;
        const auto count=service.state->registrations;
        rt.invoke_import("sceGe_user",0xa4fc06a4,rt.cpu());
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"registration exact CPU/RAM/VRAM");
        if(refused)check(service.state->slots==slots && service.state->registrations==count,"refused registration altered slots");
    }
};
int main(){try{
    Fixture f;f.call(Fixture::address,0);
    check(f.service.state->slots[0]==ff4::GeCallbackServices::Descriptor{0x08802000,0xdeadbeef,0x08803000,0xffffffff,f.rt.cpu().gpr[28]},"four retained descriptor words and $gp");
    f.descriptor({0,0,0,0});f.call(Fixture::address|0x40000000,1);
    check(f.service.state->slots[0]->signal_argument==0xdeadbeef && f.service.state->slots[1]==ff4::GeCallbackServices::Descriptor{0,0,0,0,f.rt.cpu().gpr[28]},"snapshot independent of guest edits and null handlers");
    for(unsigned i=2;i<16;++i)f.call(Fixture::address,i);
    f.call(Fixture::address,0,true);check(f.service.state->refused==1,"capacity refused");
    for(const auto pointer:{0u,0xffffffffu,Fixture::address+1,0x09fffffcu}){Fixture invalid;invalid.call(pointer,0,true);}
    for(const auto function:{0xffffffffu,0x08802001u}){Fixture invalid;invalid.descriptor({function,0,0,0});invalid.call(Fixture::address,0,true);}
    Fixture unbound;const auto before=unbound.rt.cpu();const auto ram=unbound.rt.memory().bytes(),vram=unbound.rt.memory().vram_bytes();
    unbound.rt.invoke_import("sceGe_user",0xab49e76a,unbound.rt.cpu());
    check(unbound.rt.stopped() && unbound.rt.stop_reason().starts_with("Missing HLE import sceGe_user::") && ff4::ThreadServices::same_context(before,unbound.rt.cpu()) && unbound.rt.memory().bytes()==ram && unbound.rt.memory().vram_bytes()==vram && unbound.service.state->registrations==0,"enqueue stays unbound");
    psprecomp::Runtime lifetime;std::shared_ptr<ff4::GeCallbackServices::State> retained;
    {ff4::GeCallbackServices service;retained=service.state;service.bind(lifetime);}
    lifetime.cpu().set_gpr(4,Fixture::address);lifetime.invoke_import("sceGe_user",0xa4fc06a4,lifetime.cpu());
    check(!lifetime.stopped() && lifetime.cpu().gpr[2]==0 && retained->slots[0].has_value(),"retained handler lifetime");
    std::cout<<"GE callback registration: descriptor snapshots/aliases/null handlers, 16 distinct slots, atomic refusals, full CPU/RAM/VRAM, lifetime and unbound enqueue passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
