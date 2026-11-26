#pragma once
#include "thread-services.hpp"
#include <cstring>
namespace ff4 {
struct SoundCollectionUpdateChecks {
    psprecomp::AllegrexContext expected,service_cpu;
    std::vector<std::uint8_t> ram,service_ram;
    std::uint32_t object,sync,workarea;
    unsigned wrappers=0,methods=0,service_entries=0,services=0;
    psprecomp::AllegrexContext clear_cpu;
    std::vector<std::uint8_t> clear_ram;
    unsigned clears=0;
    bool clearing;
    bool pending=false;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native collection update mismatch: ")+why);}
    SoundCollectionUpdateChecks(psprecomp::Runtime &rt):expected(rt.cpu()),service_cpu(expected),clearing(rt.has_function(0x08a2bed0)){
        const auto bytes=rt.memory().bytes();ram.assign(bytes.begin(),bytes.end());object=expected.gpr[4];sync=rt.memory().load32(object+12);
        workarea=rt.memory().load32(sync+20);
        const auto type=rt.memory().load32(sync),descriptor=0x08aca240+8*type;
        std::cout<<"Collection sync="<<std::hex<<sync<<" workarea="<<workarea<<" type="<<type<<" method="<<rt.memory().load32(descriptor+4)<<'\n';
        require(type==2 && rt.memory().load32(descriptor)==0 && rt.memory().load32(descriptor+4)==0x089323dc,"actual direct lightweight-mutex method");
        require(workarea==sync+24 && rt.memory().load32(workarea+16)==0x2005 && !rt.memory().load32(workarea) &&
            !rt.memory().load32(workarea+4) && !rt.memory().load32(sync+8),"actual idle collection mutex");
        const auto frame=expected.gpr[29]-32;
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        for(unsigned i=0;i<6;++i)put(frame+4*i,expected.gpr[16+i]);
        put(frame+24,expected.gpr[31]);
        put(frame-16,0x08927e4c);put(frame-32,object);put(frame-28,0x08931fb0);
        service_cpu.set_gpr(4,workarea);service_cpu.set_gpr(5,1);service_cpu.set_gpr(6,0);service_cpu.set_gpr(7,descriptor);
        service_cpu.set_gpr(16,sync);service_cpu.set_gpr(29,frame-32);service_cpu.set_gpr(31,0x08932400);service_cpu.pc=0x08a2f908;
        service_ram=ram;
        put(workarea,1);put(workarea+4,0x109);put(sync+8,1);
        expected.set_gpr(2,0);expected.set_gpr(4,rt.memory().load32(object+8));expected.set_gpr(5,1);expected.set_gpr(6,0);expected.set_gpr(7,descriptor);
        expected.set_gpr(16,object);expected.set_gpr(29,frame);expected.set_gpr(31,0x08927e54);expected.pc=0x08a2bed0;
        if(clearing){
            clear_cpu=expected;clear_ram=ram;
            const auto container=expected.gpr[4],sentinel=rt.memory().load32(container+8),clear_frame=expected.gpr[29]-16;
            require(sentinel && !rt.memory().load32(sentinel) && !rt.memory().load32(container+4),"actual empty third collection container");
            std::cout<<"Collection clear container="<<std::hex<<container<<" sentinel="<<sentinel<<'\n';
            for(unsigned i=0;i<3;++i)put(clear_frame+4*i,expected.gpr[16+i]);
            put(clear_frame+12,expected.gpr[31]);put(sentinel,0);put(container+4,0);
            expected.set_gpr(4,rt.memory().load32(object));expected.set_gpr(31,0x08927e5c);expected.pc=0x08a2c230;
        }
    }
    bool observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(clearing && pc==0x08a2bed0){++clears;require(clears==1 && ThreadServices::same_context(cpu,clear_cpu) &&
            std::equal(clear_ram.begin(),clear_ram.end(),rt.memory().bytes().begin()),"retained container-clear entry CPU/RAM");}
        if(pc==0x08931f54){++wrappers;require(cpu.gpr[4]==sync && cpu.gpr[31]==0x08927e4c,"original collection sync caller");}
        if(pc==0x089323dc){++methods;require(cpu.gpr[4]==sync && cpu.gpr[31]==0x08931fb0,"original indirect method call");}
        if(pc!=0x08a2f908 || cpu.gpr[4]!=workarea)return false;
        ++service_entries;require(!pending && service_entries==1 && ThreadServices::same_context(cpu,service_cpu) &&
            std::equal(service_ram.begin(),service_ram.end(),rt.memory().bytes().begin()),"collection lock entry complete CPU/RAM");
        const auto at=workarea-psprecomp::GuestMemory::kPhysicalBase;
        const std::uint32_t level=1,owner=0x109;std::memcpy(service_ram.data()+at,&level,4);std::memcpy(service_ram.data()+at+4,&owner,4);
        service_cpu.set_gpr(2,0);pending=true;return true;
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        require(pending && ThreadServices::same_context(cpu,service_cpu) && std::equal(service_ram.begin(),service_ram.end(),rt.memory().bytes().begin()),"collection lock publication complete CPU/RAM");
        ++services;pending=false;
    }
    void verify(psprecomp::Runtime &rt){
        require(wrappers==1 && methods==1 && service_entries==1 && services==1 && !pending,"one original collection lock");
        require(ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"locked collection continuation complete CPU/RAM");
        if(clearing){require(clears==1,"one original empty container clear");
            std::cout<<"Original empty collection clear returned under its real mutex; complete CPU/RAM passed at next container operation; lock remains held\n";}
        else std::cout<<"Original collection acquired its real lightweight mutex and reached container clear; complete CPU/RAM passed; lock remains held\n";
    }
};
}
