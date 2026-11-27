#include "event-flag-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static void write_name(psprecomp::GuestMemory &memory,unsigned address,const char *text){for(unsigned i=0;;++i){memory.store8(address+i,text[i]);if(!text[i])break;}}
struct Fixture {
    psprecomp::Runtime rt;ff4::EventFlagCreationServices service;
    Fixture(){service.bind(rt);for(unsigned i=1;i<32;++i)rt.cpu().set_gpr(i,0x12340000+i);rt.cpu().set_fpr_bits(9,0x7fc01234);rt.cpu().vfpu[31]=std::bit_cast<float>(0x7fc05678u);rt.memory().store32(0x04000000,0x12345678);}
    void call(unsigned name,unsigned attr,unsigned pattern,unsigned options,bool refused=false){
        auto &cpu=rt.cpu();cpu.set_gpr(4,name);cpu.set_gpr(5,attr);cpu.set_gpr(6,pattern);cpu.set_gpr(7,options);auto expected=cpu;
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto objects=service.state->objects;
        const auto next=service.state->next_id,creates=service.state->creates;
        if(!refused)expected.set_gpr(2,next);
        rt.invoke_import("ThreadManForUser",0x55c20a00,cpu);
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(cpu,expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"event creation exact CPU/RAM/VRAM");
        if(refused)check(service.state->objects==objects && service.state->next_id==next && service.state->creates==creates,"refused creation changed objects/UID");
    }
};
int main(){try{
    constexpr unsigned name=0x08801000;
    Fixture f;write_name(f.rt.memory(),name,"SceGuSignal");f.call(name,0x200,1,0);
    check(f.service.state->objects.at(0x6000)==ff4::EventFlagCreationServices::Object{"SceGuSignal",0x200,1,1,0},"retained named flag attributes/pattern/waiters");
    f.call(name|0x40000000,0,0xffffffff,0);
    check(f.service.state->objects.at(0x6001).current_pattern==0xffffffff && f.service.state->creates==2,"distinct UID and full pattern retained");
    Fixture long_name;for(unsigned i=0;i<32;++i)long_name.rt.memory().store8(name+i,'A');long_name.call(name,0,0,0);
    check(long_name.service.state->objects.at(0x6000).name==std::string(31,'A'),"kernel name truncation");
    for(const auto args:{std::array<unsigned,4>{0,0,1,0},{0xffffffff,0,1,0},{name,0x100,1,0},{name,0x200,1,name}}){Fixture invalid;invalid.call(args[0],args[1],args[2],args[3],true);}
    Fixture edge;const auto last=psprecomp::GuestMemory::kPhysicalBase+edge.rt.memory().size()-1;edge.rt.memory().store8(last,'A');edge.call(last,0,0,0,true);
    Fixture capacity;write_name(capacity.rt.memory(),name,"flag");capacity.service.state->next_id=0x7000;capacity.call(name,0,1,0,true);
    psprecomp::Runtime lifetime;std::shared_ptr<ff4::EventFlagCreationServices::State> retained;
    {ff4::EventFlagCreationServices service;retained=service.state;service.bind(lifetime);}
    write_name(lifetime.memory(),name,"live");lifetime.cpu().set_gpr(4,name);lifetime.invoke_import("ThreadManForUser",0x55c20a00,lifetime.cpu());
    check(!lifetime.stopped() && retained->objects.at(0x6000).name=="live","binding lifetime");
    auto before=f.rt.cpu();const auto objects=f.service.state->objects;f.rt.invoke_import("ThreadManForUser",0x402fcf22,f.rt.cpu());
    check(f.rt.stopped() && f.rt.stop_reason().starts_with("Missing HLE import ThreadManForUser::") && ff4::ThreadServices::same_context(f.rt.cpu(),before) && f.service.state->objects==objects,"wait remains unbound with flags preserved");
    std::cout<<"Event flag creation: retained objects/UIDs, name limits/alias, patterns, full CPU/RAM/VRAM, atomic refusals, lifetime and unbound wait passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
