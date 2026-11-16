#pragma once
#include "thread-services.hpp"
#include <cstring>
#include <functional>
#include <iostream>
namespace ff4 {
inline std::function<void(psprecomp::Runtime &,psprecomp::AllegrexContext &,std::uint32_t)> scan_observer;
inline void observe_scan_dispatch(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::int32_t){if(scan_observer)scan_observer(rt,cpu,pc);}
inline void observe_scan_chain(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc,std::uint32_t){if(scan_observer)scan_observer(rt,cpu,pc);}
struct ScanObservationScope {
    ~ScanObservationScope(){psprecomp::set_runtime_pre_dispatch_hook(nullptr);psprecomp::set_runtime_pre_chained_call_hook(nullptr);scan_observer={};}
};
struct StorageScanChecks {
    psprecomp::AllegrexContext entry,expected;
    std::vector<std::uint8_t> entry_ram,ram;
    std::string path;
    unsigned entries=0,builders=0;
    StorageScanChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        entry(cpu),expected(cpu),entry_ram(before),ram(before){
        const auto object=entry.gpr[4],s=entry.gpr[29]-0x1d0;
        const auto file=rt.memory().load32(0x08ac9728);
        if(!file)throw std::runtime_error("First storage scan filename is null");
        const auto filename=rt.memory().read_c_string(file,256);
        path=rt.memory().read_c_string(rt.memory().load32(0x08ac97a0),256)+
             rt.memory().read_c_string(rt.memory().load32(0x08ac9d24),256)+
             rt.memory().read_c_string(0x08a6b020,256)+filename;
        if(path.size()+1>256)throw std::runtime_error("Native storage scan path exceeds reviewed stack buffer");
        auto byte=[&](std::uint32_t address,std::uint8_t value){ram.at(address-psprecomp::GuestMemory::kPhysicalBase)=value;};
        auto word=[&](std::uint32_t address,std::uint32_t value){
            const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;
            if(offset>ram.size()-4)throw std::runtime_error("Expected scan write outside RAM");std::memcpy(ram.data()+offset,&value,4);
        };
        for(unsigned r=16;r<=23;++r)word(s+0x19c+4*(r-16),entry.gpr[r]);
        word(s+0x1bc,entry.gpr[30]);word(s+0x1c0,entry.gpr[31]);
        byte(object+0x109,0);byte(object+0x10a,0);for(unsigned i=0;i<16;++i)byte(object+0x119+i,0);
        byte(s+0x190,0);word(s+0x194,object+0x119);byte(s+0x198,0);
        word(s-16,0);word(s-12,object);word(s-8,0);word(s-4,0x088fe8c8);
        for(unsigned i=0;i<path.size();++i)byte(s+i,static_cast<std::uint8_t>(path[i]));byte(s+path.size(),0);
        for(const auto [reg,value]:{std::pair{2u,s},{4u,s},{5u,s+0x108},{6u,file+static_cast<std::uint32_t>(filename.size())+1},
                                   {7u,s+static_cast<std::uint32_t>(path.size())+1},{8u,0u},{9u,0u},
                                   {16u,0u},{17u,object},{18u,0u},{21u,1u},{22u,0u},{23u,0xfffff800u},
                                   {29u,s},{30u,0x08ac9728u},{31u,0x088fe8d4u}})expected.set_gpr(reg,value);
        expected.pc=0x08a2f990;
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x088fe844){
            ++entries;if(!ThreadServices::same_context(cpu,entry) || !std::equal(entry_ram.begin(),entry_ram.end(),rt.memory().bytes().begin()))
                throw std::runtime_error("Native storage scan entry CPU/RAM mismatch");
        }
        if(pc==0x08902310)++builders;
    }
    void verify(psprecomp::Runtime &rt){
        std::cout<<"STORAGE SCAN STOP: "<<rt.stop_reason()<<" path="<<rt.memory().read_c_string(rt.cpu().gpr[4],256)
                 <<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
        if(entries!=1 || builders!=1 || rt.stop_reason()!="Missing HLE import IoFileMgrForUser::sceIoGetstat")throw std::runtime_error("Storage scan path/stop mismatch");
        if(rt.memory().read_c_string(rt.cpu().gpr[4],256)!=path || !ThreadServices::same_context(rt.cpu(),expected))throw std::runtime_error("Native storage path/CPU mismatch");
        if(!std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()))throw std::runtime_error("Native storage scan predicted RAM mismatch");
        std::cout<<"Recompiled scan/path/copy/append bodies produced the real first path; exact CPU/RAM and untouched metadata output passed\n";
    }
};
}
