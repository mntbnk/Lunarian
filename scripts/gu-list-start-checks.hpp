#pragma once
#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
struct GuListStartChecks {
    struct Boundary {unsigned pc;psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;bool interrupts;};
    std::vector<Boundary> boundaries;
    psprecomp::AllegrexContext expected;
    std::vector<std::uint8_t> ram,vram;
    const ThreadServices *threads;
    std::shared_ptr<GeStateListServices::State> ge;
    GeStateListServices::Registers registers;
    std::map<std::uint32_t,GeStateListServices::List> lists;
    unsigned entered=0,returned=0;
    bool pending=false;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU list start mismatch: ")+why);}
    GuListStartChecks(psprecomp::Runtime &rt,const ThreadServices *owner,std::shared_ptr<GeStateListServices::State> state):expected(rt.cpu()),ram(rt.memory().bytes()),vram(rt.memory().vram_bytes()),threads(owner),ge(std::move(state)),registers(ge->registers),lists(ge->lists){
        constexpr unsigned global=0x08af6180,record=global+0x4c;
        const auto original=expected;const auto frame=expected.gpr[29]-48;
        require(threads && threads->current_id()==0x109 && threads->can_handoff && threads->can_handoff(),"ordinary enabled worker");
        require(expected.gpr[4]==0 && expected.gpr[5]==0x08afe340 && rt.memory().load32(global)==1 &&
            rt.memory().load32(record+0xf8)==0xffffffff && !rt.memory().load32(global+4),"actual context-zero first start");
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        auto save=[&](unsigned pc,bool enabled){expected.pc=pc;boundaries.push_back({pc,expected,ram,enabled});};
        for(unsigned i=0;i<5;++i)put(frame+4*i,original.gpr[16+i]);
        put(frame+20,original.gpr[31]);put(frame+32,original.fpr_bits(20));
        expected.set_gpr(20,original.gpr[6]);expected.set_gpr(19,0x08af0000);expected.set_gpr(18,original.gpr[5]);
        expected.set_gpr(17,global);expected.set_gpr(16,0);expected.set_gpr(3,1);expected.set_gpr(29,frame);expected.set_gpr(31,0x08a0eae0);
        save(0x08a2f8f8,true);expected.set_gpr(2,1);
        put(record+0xf8,0xffffffff);put(global+0x48,record);put(global+0x0c,0);
        expected.set_gpr(3,0xffffffff);expected.set_gpr(4,1);expected.set_gpr(5,0);expected.set_gpr(6,global);
        expected.set_gpr(9,record);expected.set_gpr(10,0xffffffff);expected.set_gpr(11,record);expected.set_gpr(31,0x08a0eb18);
        save(0x08a2f918,false);
        constexpr unsigned buffer=0x48afe340;
        put(record+0x0c,original.gpr[6]);put(record+8,buffer);put(record+4,buffer);
        expected.set_gpr(8,0xfffffffd);expected.set_gpr(7,0);expected.set_gpr(15,record);expected.set_gpr(16,0x40000000);
        expected.set_gpr(4,buffer);expected.set_gpr(14,0);expected.set_gpr(31,0x08a0eca8);
        save(0x08a2f8f8,true);expected.set_gpr(2,1);
        expected.set_gpr(4,1);expected.set_gpr(6,record);expected.set_gpr(3,buffer);expected.set_gpr(17,0);
        expected.set_gpr(5,buffer+4);expected.set_gpr(16,global);expected.set_gpr(31,0x08a0ecd8);
        save(0x08a2f918,false);
        expected.set_gpr(18,0);expected.set_gpr(25,record);expected.set_gpr(6,0);expected.set_gpr(24,0x08ab0000);
        expected.set_gpr(5,buffer);expected.set_gpr(4,buffer);expected.set_gpr(7,0x08ab53f0);expected.set_gpr(20,0x08af0000);
        expected.set_gpr(31,0x08a0ec70);expected.pc=0x08a2f678;put(0x08af6178,0);
        std::cout<<"Original GU list-start context=0 buffer="<<std::hex<<buffer<<" capacity="<<original.gpr[6]<<"; no buffer contents manufactured\n";
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc!=0x08a2f8f8 && pc!=0x08a2f918)return;
        require(!pending && entered<boundaries.size(),"bounded interrupt service sequence");const auto &boundary=boundaries[entered];
        require(pc==boundary.pc && ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram && threads->can_handoff()==boundary.interrupts,"interrupt entry CPU/RAM/VRAM/enabled");
        ++entered;pending=true;
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        if(!pending){require(cpu.pc==0x08a2f678 && ge->refused==1,"expected unsupported stalled/callback enqueue");return;}
        const auto &boundary=boundaries[returned];auto published=boundary.cpu;
        if(boundary.pc==0x08a2f8f8)published.set_gpr(2,1);
        require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram && threads->can_handoff()==(boundary.pc==0x08a2f918),"interrupt return CPU/RAM/VRAM/enabled");
        ++returned;pending=false;
    }
    const char *expected_stop()const{return "GE state list stall/callback/options unsupported";}
    void verify(psprecomp::Runtime &rt){
        require(entered==4 && returned==4 && !pending && threads->can_handoff(),"two balanced original interrupt pairs");
        require(ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"stalled-list boundary complete CPU/RAM/VRAM");
        require(ge->registers==registers && ge->lists==lists && ge->submissions==1 && ge->next_id==0x35000001 && ge->refused==1,"unsupported enqueue preserved processed GE state and IDs");
        std::cout<<"Original GU list start published context and cached buffer aliases; two interrupt pairs and exact CPU/RAM/VRAM passed; enqueue explicitly unsupported\n";
    }
};
}
