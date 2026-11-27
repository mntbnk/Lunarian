#pragma once
#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
struct GuBufferChecks {
    struct Boundary {unsigned pc;psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;};
    std::vector<Boundary> boundaries;unsigned entries=0;
    psprecomp::AllegrexContext expected;
    std::vector<std::uint8_t> ram,vram;
    std::shared_ptr<GeStateListServices::State> ge;
    GeStateListServices::Registers registers;
    std::map<std::uint32_t,GeStateListServices::List> lists;
    bool waiting_mode=false;unsigned mode_entries=0;
    psprecomp::AllegrexContext mode_cpu;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU buffers mismatch: ")+why);}
    GuBufferChecks(psprecomp::Runtime &rt,std::shared_ptr<GeStateListServices::State> state):expected(rt.cpu()),ram(rt.memory().bytes()),vram(rt.memory().vram_bytes()),ge(std::move(state)),registers(ge->registers),lists(ge->lists){
        constexpr unsigned global=0x08af6180,record=global+0x4c,buffer=0x48afe340;
        const auto original=expected;const auto outer=original.gpr[29]-16,inner=outer-16;
        require(!rt.memory().load32(0x08af66c4) && !rt.memory().load32(0x08af66c0),"actual absent buffer override handlers");
        require(rt.memory().load32(global+0x34)==0 && rt.memory().load32(global+0x38)==0 && rt.memory().load32(global+0x40)==272,"actual default depth settings");
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        auto save=[&](unsigned pc){expected.pc=pc;boundaries.push_back({pc,expected,ram});};
        put(outer,original.gpr[31]);expected.set_gpr(4,3);expected.set_gpr(5,0);expected.set_gpr(6,512);expected.set_gpr(29,outer);expected.set_gpr(31,0x0891e7fc);
        save(0x08a0f0f0);
        for(unsigned i=0;i<3;++i)put(inner+4*i,original.gpr[16+i]);
        put(inner+12,0x0891e7fc);
        put(0x08afe370,0xd2000003);put(0x08afe374,0x9d000200);put(0x08afe378,0x9c000000);put(record+8,buffer+60);
        for(unsigned i=0;i<5;++i){const auto context=record+i*0xfc;put(context+0x9c,3);put(context+0xa0,480);put(context+0xa4,272);}
        put(global+0x24,3);put(global+0x2c,0);put(global+0x28,512);put(global+0x34,0x88000);put(global+0x38,512);
        expected.set_gpr(2,272);expected.set_gpr(3,0x9c000000);expected.set_gpr(4,480);expected.set_gpr(5,272);expected.set_gpr(6,0x88000);expected.set_gpr(7,512);
        expected.set_gpr(8,0);expected.set_gpr(9,272);expected.set_gpr(10,480);expected.set_gpr(11,0);expected.set_gpr(12,0x88000);expected.set_gpr(13,0x9d000000);
        expected.set_gpr(14,0);expected.set_gpr(15,buffer+48);expected.set_gpr(24,0xd2000003);expected.set_gpr(25,0);expected.hi=0;expected.lo=0x22000;
        expected.set_gpr(31,0x0891e814);save(0x08a0f578);
        put(inner,original.gpr[16]);put(inner+4,0x0891e814);
        expected.set_gpr(16,global);expected.set_gpr(2,480);expected.set_gpr(4,3);expected.set_gpr(3,272);expected.set_gpr(10,0x88000);
        expected.set_gpr(8,512);expected.set_gpr(5,480);expected.set_gpr(6,272);expected.set_gpr(7,0x88000);expected.set_gpr(29,inner);expected.set_gpr(31,0x08a0f5b0);
        save(0x08a0ef4c);
        const auto display=inner-32;
        for(unsigned i=0;i<6;++i)put(display+4*i,expected.gpr[16+i]);
        put(display+24,expected.gpr[31]);
        put(global+0x3c,480);put(global+0x40,272);put(global+0x30,0x88000);put(global+0x24,3);put(global+0x28,512);
        expected.set_gpr(2,0);expected.set_gpr(3,512);expected.set_gpr(4,0);expected.set_gpr(5,480);expected.set_gpr(6,272);
        expected.set_gpr(16,global);expected.set_gpr(17,512);expected.set_gpr(18,480);expected.set_gpr(19,272);expected.set_gpr(20,0x88000);expected.set_gpr(21,3);
        expected.set_gpr(29,display);expected.set_gpr(31,0x08a0efc4);expected.pc=0x08a2f6a0;
#ifdef FF4_DISPLAY_MODE_WAIT_PROBE
        waiting_mode=true;mode_cpu=expected;expected.set_gpr(2,0);expected.pc=expected.gpr[31];
#endif
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(waiting_mode && pc==0x08a2f6a0){++mode_entries;require(mode_entries==1 && ThreadServices::same_context(cpu,mode_cpu) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"display mode entry complete CPU/RAM/VRAM");return;}
        if(pc!=0x08a0f0f0 && pc!=0x08a0f578 && pc!=0x08a0ef4c)return;
        require(entries<boundaries.size(),"bounded configuration entries");const auto &boundary=boundaries[entries++];
        require(pc==boundary.pc && ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram,"configuration entry complete CPU/RAM/VRAM");
    }
    const char *expected_stop()const{return waiting_mode?"Idle delay pending":"Missing HLE import sceDisplay::0x0E20F177";}
    void verify(psprecomp::Runtime &rt){
        if(!ThreadServices::same_context(rt.cpu(),expected))for(unsigned r=0;r<32;++r)if(rt.cpu().gpr[r]!=expected.gpr[r])std::cerr<<"GU buffers r"<<std::dec<<r<<" actual="<<std::hex<<rt.cpu().gpr[r]<<" expected="<<expected.gpr[r]<<'\n';
        require(entries==3 && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"display-mode boundary complete CPU/RAM/VRAM");
        require(mode_entries==unsigned(waiting_mode),"one display-mode wait entry");
        require(ge->registers==registers && ge->lists==lists && ge->submissions==2 && !ge->refused,"GPU remains stalled with prior graphics state preserved");
        std::cout<<"Original draw/display buffer setup emitted three commands and configured five contexts; automatic depth offset=88000; exact CPU/RAM/VRAM passed; "<<(waiting_mode?"display-mode vblank wait staged":"display-mode service unbound")<<'\n';
    }
};
}
