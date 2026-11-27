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
    psprecomp::AllegrexContext prune_cpu;
    std::vector<std::uint8_t> prune_ram;
    unsigned prunes=0;
    psprecomp::AllegrexContext getter_cpu;
    std::vector<std::uint8_t> getter_ram;
    unsigned getters=0,third_sweeps=0,second_sweeps=0;
    std::uint32_t third_container=0,second_container=0;
    bool sweeping;
    psprecomp::AllegrexContext second_get_cpu,unlock_cpu;
    std::vector<std::uint8_t> second_get_ram,unlock_ram;
    unsigned second_getters=0,unlock_wrappers=0,unlock_methods=0,unlock_entries=0,unlocks=0;
    bool completing,pending_unlock=false;
    bool pruning;
    bool clearing;
    bool pending=false;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native collection update mismatch: ")+why);}
    SoundCollectionUpdateChecks(psprecomp::Runtime &rt):expected(rt.cpu()),service_cpu(expected),sweeping(rt.has_function(0x08a2bea0)),completing(rt.has_function(0x08a2beb8)),pruning(rt.has_function(0x08a2c230)),clearing(rt.has_function(0x08a2bed0)){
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
        if(pruning){
            require(clearing,"prune prerequisites");prune_cpu=expected;prune_ram=ram;
            const auto container=expected.gpr[4],sentinel=rt.memory().load32(container+8),prune_frame=expected.gpr[29]-16;
            require(sentinel && !rt.memory().load32(sentinel) && !rt.memory().load32(container+4),"actual empty first collection container");
            for(unsigned i=0;i<3;++i)put(prune_frame+4*i,expected.gpr[16+i]);
            put(prune_frame+12,expected.gpr[31]);
            expected.set_gpr(31,0x08927e64);expected.pc=0x08a2bea0;
        }
        if(sweeping){
            require(pruning && rt.has_function(0x08a2c5b0) && rt.has_function(0x08a2c680),"complete empty sweep prerequisites");
            getter_cpu=expected;getter_ram=ram;
            third_container=rt.memory().load32(object+8);second_container=rt.memory().load32(object+4);
            for(const auto container:{third_container,second_container}){
                const auto sentinel=rt.memory().load32(container+8);
                require(sentinel && !rt.memory().load32(sentinel) && !rt.memory().load32(container+4),"actual empty remaining collection container");
                std::cout<<"Collection sweep container="<<std::hex<<container<<" sentinel="<<sentinel<<'\n';
            }
            const auto sweep_frame=expected.gpr[29]-16;
            put(sweep_frame,expected.gpr[16]);put(sweep_frame+4,expected.gpr[17]);put(sweep_frame+8,0);put(sweep_frame+12,0x08927f70);
            expected.set_gpr(2,0);expected.set_gpr(4,second_container);expected.set_gpr(18,0);expected.set_gpr(19,0xffffffff);
            expected.set_gpr(31,0x08927f78);expected.pc=0x08a2beb8;
        }
        if(completing){
            require(sweeping,"complete collection prerequisites");second_get_cpu=expected;second_get_ram=ram;
            const auto sentinel=rt.memory().load32(second_container+8),unlock_descriptor=0x08aca278u,frame=expected.gpr[29];
            require(sentinel && !rt.memory().load32(sentinel) && rt.memory().load32(unlock_descriptor)==0 &&
                rt.memory().load32(unlock_descriptor+4)==0x08932338,"actual empty second record and direct unlock method");
            put(frame-16,0x089280f0);put(frame-32,object);put(frame-28,0x08932018);
            unlock_cpu=expected;unlock_cpu.set_gpr(4,workarea);unlock_cpu.set_gpr(5,1);unlock_cpu.set_gpr(6,sync);unlock_cpu.set_gpr(7,unlock_descriptor);
            unlock_cpu.set_gpr(16,sync);unlock_cpu.set_gpr(18,0xffffffff);unlock_cpu.set_gpr(20,0);
            unlock_cpu.set_gpr(29,frame-32);unlock_cpu.set_gpr(31,0x0893235c);unlock_cpu.pc=0x08a2f900;unlock_ram=ram;
            put(workarea,0);put(workarea+4,0);put(sync+8,0);
            expected.set_gpr(2,0);expected.set_gpr(4,0);expected.set_gpr(5,1);expected.set_gpr(6,sync);expected.set_gpr(7,unlock_descriptor);
            // Fold only inspected original epilogues. Read from the predicted
            // stack image, including this update's not-yet-executed saves.
            auto get=[&](unsigned address){unsigned value;std::memcpy(&value,ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,4);return value;};
            auto cursor=frame;
            for(unsigned i=0;i<6;++i)expected.set_gpr(16+i,get(cursor+4*i));
            cursor+=32;
            for(unsigned i=0;i<4;++i)expected.set_fpr_bits(20+2*i,get(cursor+28+4*i));
            for(unsigned i=0;i<8;++i)expected.set_gpr(16+i,get(cursor+44+4*i));
            expected.set_gpr(30,get(cursor+76));cursor+=96;
            const auto worker=expected.gpr[16];
            const auto input_offset=worker+2-psprecomp::GuestMemory::kPhysicalBase;
            require((ram.at(input_offset)|(unsigned(ram.at(input_offset+1))<<8))==0,"actual neutral worker update tail");
            expected.set_gpr(16,get(cursor));expected.set_gpr(17,get(cursor+4));cursor+=16;
            expected.set_gpr(16,get(cursor));cursor+=16;
            expected.set_gpr(2,expected.gpr[16]);expected.set_gpr(16,get(cursor));cursor+=16;
            require(expected.gpr[16]==worker && get(0x08ac9cd8)==0,"unpublished original worker object");
            expected.set_gpr(4,worker);expected.set_gpr(5,0x08ad0000);put(0x08ac9cd8,worker);
            expected.set_gpr(16,get(cursor+4));expected.set_gpr(17,get(cursor+8));cursor+=16;
            expected.set_gpr(29,cursor);expected.set_gpr(31,0x089329b0);expected.pc=0x0891ead0;
        }
    }
    bool observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(completing && pc==0x08a2beb8){++second_getters;require(second_getters==1 && ThreadServices::same_context(cpu,second_get_cpu) &&
            std::equal(second_get_ram.begin(),second_get_ram.end(),rt.memory().bytes().begin()),"retained second record getter CPU/RAM");}
        if(completing && pc==0x08931fbc){++unlock_wrappers;require(cpu.gpr[4]==sync && cpu.gpr[31]==0x089280f0,"original collection unlock wrapper");}
        if(completing && pc==0x08932338){++unlock_methods;require(cpu.gpr[4]==sync && cpu.gpr[31]==0x08932018,"original collection unlock method");}
        if(completing && pc==0x08a2f900 && cpu.gpr[4]==workarea){
            ++unlock_entries;require(!pending && unlock_entries==1 && ThreadServices::same_context(cpu,unlock_cpu) &&
                std::equal(unlock_ram.begin(),unlock_ram.end(),rt.memory().bytes().begin()),"unlock entry complete CPU/RAM");
            service_cpu=unlock_cpu;service_cpu.set_gpr(2,0);service_ram=unlock_ram;
            const auto at=workarea-psprecomp::GuestMemory::kPhysicalBase;std::fill(service_ram.begin()+at,service_ram.begin()+at+8,0);
            pending=true;pending_unlock=true;return true;
        }
        if(sweeping && pc==0x08a2bea0){++getters;require(getters==1 && ThreadServices::same_context(cpu,getter_cpu) &&
            std::equal(getter_ram.begin(),getter_ram.end(),rt.memory().bytes().begin()),"retained first record getter CPU/RAM");}
        if(sweeping && pc==0x08a2c5b0){++third_sweeps;require(getters==1 && third_sweeps==1 && !second_sweeps &&
            cpu.gpr[4]==third_container && cpu.gpr[31]==0x08927f68,"original third-container empty sweep");}
        if(sweeping && pc==0x08a2c680){++second_sweeps;require(third_sweeps==1 && second_sweeps==1 &&
            cpu.gpr[4]==second_container && cpu.gpr[31]==0x08927f70,"original second-container empty sweep");}
        if(pruning && pc==0x08a2c230){++prunes;require(prunes==1 && ThreadServices::same_context(cpu,prune_cpu) &&
            std::equal(prune_ram.begin(),prune_ram.end(),rt.memory().bytes().begin()),"retained first-container prune entry CPU/RAM");}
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
        if(pending_unlock){++unlocks;pending_unlock=false;}else ++services;
        pending=false;
    }
    void verify(psprecomp::Runtime &rt){
        require(wrappers==1 && methods==1 && service_entries==1 && services==1 && !pending,"one original collection lock");
        require(ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"locked collection continuation complete CPU/RAM");
        if(completing){require(clears==1 && prunes==1 && getters==1 && third_sweeps==1 && second_sweeps==1 && second_getters==1 &&
            unlock_wrappers==1 && unlock_methods==1 && unlock_entries==1 && unlocks==1,"complete original collection and unlock calls");
            std::cout<<"Original collection released its mutex; controller initializer published its object and reached the next helper; complete CPU/RAM passed\n";}
        else if(sweeping){require(clears==1 && prunes==1 && getters==1 && third_sweeps==1 && second_sweeps==1,"complete empty sweep calls");
            std::cout<<"Original empty collection pruning and remaining sweeps reached second record getter; complete CPU/RAM passed; collection lock remains held\n";}
        else if(pruning){require(clears==1 && prunes==1,"one empty clear and prune");
            std::cout<<"Original first-container prune followed its empty sentinel and reached record getter; complete CPU/RAM passed; collection lock remains held\n";}
        else if(clearing){require(clears==1,"one original empty container clear");
            std::cout<<"Original empty collection clear returned under its real mutex; complete CPU/RAM passed at next container operation; lock remains held\n";}
        else std::cout<<"Original collection acquired its real lightweight mutex and reached container clear; complete CPU/RAM passed; lock remains held\n";
    }
};
}
