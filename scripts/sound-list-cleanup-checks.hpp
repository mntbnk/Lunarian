#pragma once
#include "thread-services.hpp"
#include <cstring>
namespace ff4 {
struct SoundListCleanupChecks {
    psprecomp::AllegrexContext entry,free_cpu;
    std::vector<std::uint8_t> ram;
    unsigned clears=0,frees=0;
    std::uint32_t list,node;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native list cleanup mismatch: ")+why);}
    SoundListCleanupChecks(psprecomp::Runtime &rt):entry(rt.cpu()),free_cpu(entry){
        const auto bytes=rt.memory().bytes();ram.assign(bytes.begin(),bytes.end());list=entry.gpr[4];node=rt.memory().load32(list+8);
        require(entry.gpr[5]==2 && list==entry.gpr[29] && node && !rt.memory().load32(list+12) && !rt.memory().load32(node),"actual empty stack list and flag2");
        require(!rt.memory().load32(0x08aca1e0) && !rt.memory().load32(0x08af3f08) && !rt.memory().load32(0x08af3f0c),"released manager input state");
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        const auto frame=list-16;
        for(unsigned i=0;i<3;++i)put(frame+4*i,entry.gpr[16+i]);
        put(frame+12,entry.gpr[31]);
        put(frame-16,0x08a2902c);put(frame-12,list);put(frame-8,entry.gpr[18]);put(frame-4,0x08a28fe4);
        put(list+4,0);put(node,0);put(0x08aca1e0,1);put(0x08af3f08,1);put(0x08af3f0c,0x109);
        free_cpu.set_gpr(2,0);free_cpu.set_gpr(4,node);free_cpu.set_gpr(5,0);free_cpu.set_gpr(6,0);
        free_cpu.set_gpr(16,2);free_cpu.set_gpr(17,list);free_cpu.set_gpr(18,node);
        free_cpu.set_gpr(29,frame);free_cpu.set_gpr(31,0x08a2903c);free_cpu.pc=0x08931530;
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x08a28f14){++clears;require(clears==1 && cpu.gpr[4]==list && cpu.gpr[31]==0x08a28fe4,"original empty clear call");}
        if(pc==0x08931530){++frees;require(clears==1 && frees==1 && ThreadServices::same_context(cpu,free_cpu) &&
            std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"exact pre-free CPU/RAM and sentinel request");}
    }
    void verify_return(psprecomp::Runtime &rt,std::uint32_t container){
        require(clears==1 && frees==1,"one sentinel release");auto abi=entry;const auto &cpu=rt.cpu();
        for(unsigned r=1;r<=15;++r)abi.set_gpr(r,cpu.gpr[r]);
        for(unsigned r:{24u,25u})abi.set_gpr(r,cpu.gpr[r]);
        abi.hi=cpu.hi;abi.lo=cpu.lo;
        for(unsigned i=0;i<8;++i)abi.set_gpr(16+i,rt.memory().load32(list+32+4*i));
        abi.set_gpr(30,rt.memory().load32(list+64));
        abi.set_fpr_bits(20,rt.memory().load32(list+24));abi.set_fpr_bits(22,rt.memory().load32(list+28));
        abi.set_gpr(19,0);abi.set_gpr(21,container);abi.set_gpr(22,0x08ad0000);
        abi.set_gpr(29,list+80);abi.set_gpr(31,0x08927014);abi.pc=0x08a2b480;
        require(ThreadServices::same_context(cpu,abi) && cpu.gpr[2]==0 && cpu.gpr[4]==container,"cleanup/reconciliation epilogues and next update ABI");
        std::cout<<"Original cleanup freed its sentinel and returned through reconciliation; preserved CPU/FPU/VFPU and next arguments passed\n";
    }
};
}
