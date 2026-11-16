#pragma once
#include "thread-services.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
struct MemstickProcessChecks {
    psprecomp::AllegrexContext entry;
    std::vector<std::uint8_t> entry_ram;
    psprecomp::AllegrexContext request_entry,expected_cpu;
    std::vector<std::uint8_t> request_ram,expected_ram;
    std::uint32_t root,device,sync;
    unsigned entries=0,requests=0,locks=0,unlocks=0;
    bool request;
    MemstickProcessChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &ram):
        entry(cpu),entry_ram(ram),root(rt.memory().load32(0x08ac9720)),device(rt.memory().load32(root)),sync(rt.memory().load32(root+32)),
        request(rt.has_function(0x088fe5ac)){
        std::cout<<"MEMSTICK BEFORE root="<<std::hex<<root<<" device="<<device<<" sync="<<sync
                 <<" globals="<<rt.memory().load32(0x08ac9724)<<" flags="<<rt.memory().load32(device+0x104)<<'\n';
        auto &mem=rt.memory();
        if(mem.load32(0x08ac9724)!=0x101 || mem.load8(root+4)!=0 || mem.load8(device+4)!=0 || mem.load8(device+0x106)!=0 ||
           mem.load32(sync)!=2 || mem.load32(sync+8)!=0 || mem.load32(sync+24)!=0 || mem.load32(sync+28)!=0)
            throw std::runtime_error("Unexpected actual memory-stick startup state");
        expected_ram=entry_ram;
        const auto sp=entry.gpr[29];
        auto word=[&](std::uint32_t address,std::uint32_t value){
            const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;
            if(offset>expected_ram.size()-4)throw std::runtime_error("Expected memory-stick write outside RAM");
            std::memcpy(expected_ram.data()+offset,&value,4);
        };
        auto byte=[&](auto address,std::uint8_t value){expected_ram.at(address-psprecomp::GuestMemory::kPhysicalBase)=value;};
        word(sp-28,entry.gpr[16]);word(sp-24,entry.gpr[17]);word(sp-20,entry.gpr[18]);word(sp-16,entry.gpr[19]);word(sp-12,entry.gpr[31]);
        expected_cpu=entry;
        for(const auto [reg,value]:{std::pair{4u,device},{5u,0u},{16u,device},{17u,0x08ad0000u},{18u,0x08ad0000u},
                                   {19u,0x08ad0000u},{29u,sp-32},{31u,0x088febc8u}})expected_cpu.set_gpr(reg,value);
        expected_cpu.pc=0x088fe5ac;request_entry=expected_cpu;
        if(request){
            request_ram=expected_ram;
            word(sp-64,device);word(sp-60,0x08931fb0u);word(sp-56,0x08ad0000u);word(sp-52,0x08ad0000u);
            word(sp-48,0x088febd8u);word(sp-80,0x088fe62cu);word(sp-96,0u);word(sp-92,0x08932018u);
            byte(device+4,1);byte(device+5,0);byte(device+0x108,1);byte(device+0x109,0);byte(0x08ac9725,0);
            word(sync+8,1u);word(sync+24,1u);word(sync+28,0x100u);
            for(const auto [reg,value]:{std::pair{2u,0u},{4u,0x08a6a924u},{5u,0x02425818u},{6u,root+28},{7u,4u},
                                       {8u,0u},{9u,0u},{31u,0x088fec10u}})expected_cpu.set_gpr(reg,value);
            expected_cpu.pc=0x08a2f948;
        }
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,std::uint32_t pc){
        if(pc==0x088feb8c){
            ++entries;
            if(!ThreadServices::same_context(cpu,entry) || !std::equal(entry_ram.begin(),entry_ram.end(),rt.memory().bytes().begin()))
                throw std::runtime_error("Memory-stick processor entry CPU/RAM mismatch");
        }
        if(pc==0x08931f54 && cpu.gpr[4]==sync)++locks;
        if(pc==0x08931fbc && cpu.gpr[4]==sync)++unlocks;
        if(request && pc==0x088fe5ac){
            ++requests;
            if(!ThreadServices::same_context(cpu,request_entry) || !std::equal(request_ram.begin(),request_ram.end(),rt.memory().bytes().begin()))
                throw std::runtime_error("Memory-stick request entry CPU/RAM mismatch");
        }
    }
    void verify(psprecomp::Runtime &rt){
        std::cout<<"MEMSTICK STOP: "<<rt.stop_reason()<<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]
                 <<" locks="<<locks<<" unlocks="<<unlocks<<'\n';
        const auto reason=request?"Unsupported devctl device":"No recompiled function registered at 0x088FE5AC";
        if(entries!=1 || requests!=unsigned(request) || locks!=(request?2u:0u) || unlocks!=unsigned(request) || rt.stop_reason()!=reason)
            throw std::runtime_error("Memory-stick processor path/stop mismatch");
        if(!ThreadServices::same_context(rt.cpu(),expected_cpu))throw std::runtime_error("Memory-stick final full CPU mismatch");
        if(!std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()))throw std::runtime_error("Memory-stick final predicted RAM mismatch");
        if(request){
            if(rt.memory().read_c_string(rt.cpu().gpr[4],16)!="ms0:")throw std::runtime_error("Unexpected devctl device string");
            std::cout<<"Actual memory-stick startup request reached unsupported ms0: devctl02425818 with correct EABI buffers; held mutex/request state and full CPU/RAM preserved\n";
        }
    }
};
}
