#include "memstick-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    ff4::CallbackServices callbacks;ff4::MemoryStickServices device{callbacks,true,true};psprecomp::Runtime rt;
    Fixture(bool protected_card=false,const char *name="ms0:"){
        device.write_protected=protected_card;device.bind(rt);
        for(unsigned i=0;i<=std::strlen(name);++i)rt.memory().store8(0x08810000+i,name[i]);
        auto &cpu=rt.cpu();cpu.pc=0x08820000;cpu.gpr[31]=0x08820004;cpu.set_gpr(2,0xfeed);
        cpu.set_gpr(4,0x08810000);cpu.set_gpr(5,0x02425824);cpu.set_gpr(8,0x08810100);cpu.set_gpr(9,4);
        cpu.set_fpr_bits(2,0x7fc12345);cpu.vfpu[3]=std::bit_cast<float>(0x7fc54321u);
        rt.memory().store32(0x08810100,0xabcdef01);rt.memory().store32(0x04000000,0x12345678);
    }
    void call(bool refused=false){
        const auto before=rt.cpu();auto expected=before;auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes();
        if(!refused){expected.set_gpr(2,0);const auto offset=psprecomp::GuestMemory::canonical(before.gpr[8])-psprecomp::GuestMemory::kPhysicalBase;
            const auto value=std::uint32_t(*device.write_protected);std::memcpy(ram.data()+offset,&value,4);}
        rt.invoke_import("IoFileMgrForUser",0x54f5fb11,rt.cpu());
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram &&
            rt.memory().vram_bytes()==vram,"write-protection exact CPU/RAM/VRAM");
        check(device.protection_queries==unsigned(!refused) && bool(device.last_protection)==!refused && device.registrations.empty() &&
            !device.capacity_queries && callbacks.objects.empty(),"write-protection publication/isolation");
        if(!refused)check(device.last_protection->output==before.gpr[8] && device.last_protection->value==unsigned(*device.write_protected),"actual configured card switch");
    }
};
int main(){try{
    for(bool protected_card:{false,true})for(const auto name:{"ms0:","fatms0:"}){Fixture f(protected_card,name);f.call();}
    for(auto output:{0x48810100u,0x09fffffcu,0x49fffffcu}){Fixture f;f.rt.cpu().set_gpr(8,output);f.call();}
    {Fixture f;f.device.fat_ready=false;f.call();}
    for(unsigned i=0;i<13;++i){Fixture f;
        if(i==0)f.device.write_protected.reset();
        if(i==1)f.device.inserted=false;
        if(i==2)f.rt.cpu().set_gpr(6,0x08810400);
        if(i==3)f.rt.cpu().set_gpr(7,4);
        if(i==4)f.rt.cpu().set_gpr(9,3);
        if(i==5)f.rt.cpu().set_gpr(9,8);
        if(i==6)f.rt.cpu().set_gpr(8,0);
        if(i==7)f.rt.cpu().set_gpr(8,0x08810101);
        if(i==8)f.rt.cpu().set_gpr(8,0x0a000000);
        if(i==9)f.rt.cpu().set_gpr(8,0x04000000);
        if(i==10)f.rt.cpu().set_gpr(8,0x48810000);
        if(i==11)f.rt.memory().store8(0x08810000,'x');
        if(i==12)f.rt.cpu().set_gpr(4,0x09fffffd);
        f.call(true);
    }
    std::cout<<"Virtual card write protection: both switch values/device names, aliases/RAM end, FAT independence, exact CPU/RAM/VRAM and 13 atomic refusals passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
