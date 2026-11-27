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
    bool accepting=false,enqueue_pending=false;
    unsigned enqueue_requests=0,enqueue_publications=0;
    psprecomp::AllegrexContext enqueue_cpu;
    std::vector<std::uint8_t> enqueue_ram;
    bool dither=false;
    unsigned dithers=0;
    psprecomp::AllegrexContext dither_cpu;
    std::vector<std::uint8_t> dither_ram;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU list start mismatch: ")+why);}
    GuListStartChecks(psprecomp::Runtime &rt,const ThreadServices *owner,std::shared_ptr<GeStateListServices::State> state,std::shared_ptr<GeCallbackServices::State> callbacks={}):expected(rt.cpu()),ram(rt.memory().bytes()),vram(rt.memory().vram_bytes()),threads(owner),ge(std::move(state)),registers(ge->registers),lists(ge->lists){
        (void)callbacks;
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
#ifdef FF4_GE_STALLED_ENQUEUE_PROBE
        require(callbacks && callbacks->slots[0].has_value(),"retained original callback registry");
        accepting=true;enqueue_cpu=expected;enqueue_ram=ram;
        GeStateListServices::bind_stalled_enqueue(rt,ge,std::move(callbacks));
        put(global+0x18,0x35000001);expected.set_gpr(2,0x08ab0000);expected.set_gpr(3,0x35000001);
        expected.set_gpr(4,0x08ab5400);expected.set_gpr(19,0);expected.set_gpr(31,0x08a0ec14);expected.pc=0x08a0f208;
        if(rt.has_function(0x08a0f208)){
            dither=true;dither_cpu=expected;dither_ram=ram;
            std::array<unsigned,16> matrix{};for(unsigned i=0;i<16;++i)matrix[i]=rt.memory().load32(0x08ab5400+4*i);
            auto pack=[&](unsigned row){unsigned bits=0;for(unsigned i=0;i<4;++i)bits|=(matrix[4*row+i]&15)<<(4*i);return bits;};
            for(unsigned row=0;row<4;++row)put(0x08afe340+4*row,((0xe2+row)<<24)|pack(row));
            put(record+8,buffer+16);
            const auto high=(matrix[15]&15)<<12,third=(matrix[14]&15)<<8,second=(matrix[13]&15)<<4;
            expected.set_gpr(2,pack(2)&0xfff0);expected.set_gpr(3,high|third|second);
            expected.set_gpr(4,16);expected.set_gpr(5,16);expected.set_gpr(6,0xe5000000);expected.set_gpr(7,matrix[12]&15);
            expected.set_gpr(8,0xe2000000|pack(0));expected.set_gpr(9,buffer+16);expected.set_gpr(10,buffer+4);expected.set_gpr(11,record);
            expected.set_gpr(12,matrix[12]);expected.set_gpr(13,high|third);expected.set_gpr(14,second);expected.set_gpr(15,matrix[13]&15);
            expected.set_gpr(24,high);expected.set_gpr(25,third);expected.set_gpr(31,0x08a0ec20);expected.pc=0x08a0f334;
        }
#endif
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(dither && pc==0x08a0f208){++dithers;require(dithers==1 && ThreadServices::same_context(cpu,dither_cpu) && rt.memory().bytes()==dither_ram && rt.memory().vram_bytes()==vram,"original dither helper entry CPU/RAM/VRAM");}
        if(accepting && pc==0x08a2f678){++enqueue_requests;
            require(enqueue_requests==1 && ThreadServices::same_context(cpu,enqueue_cpu) && rt.memory().bytes()==enqueue_ram && rt.memory().vram_bytes()==vram,"stalled enqueue entry CPU/RAM/VRAM");enqueue_pending=true;}
        if(pc!=0x08a2f8f8 && pc!=0x08a2f918)return;
        require(!pending && entered<boundaries.size(),"bounded interrupt service sequence");const auto &boundary=boundaries[entered];
        require(pc==boundary.pc && ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram && threads->can_handoff()==boundary.interrupts,"interrupt entry CPU/RAM/VRAM/enabled");
        ++entered;pending=true;
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        if(!pending){auto published=enqueue_cpu;published.set_gpr(2,0x35000001);
            require(accepting && enqueue_pending && ThreadServices::same_context(cpu,published) && rt.memory().bytes()==enqueue_ram && rt.memory().vram_bytes()==vram,"stalled enqueue return CPU/RAM/VRAM");
            verify_ge();++enqueue_publications;enqueue_pending=false;return;}
        const auto &boundary=boundaries[returned];auto published=boundary.cpu;
        if(boundary.pc==0x08a2f8f8)published.set_gpr(2,1);
        require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram && threads->can_handoff()==(boundary.pc==0x08a2f918),"interrupt return CPU/RAM/VRAM/enabled");
        ++returned;pending=false;
    }
    void verify_ge(){
        require(ge->registers==registers && ge->submissions==1+unsigned(accepting) && ge->next_id==0x35000001+unsigned(accepting) && ge->refused==unsigned(!accepting),"GE registers/IDs/refusal counts");
        require(ge->lists.size()==lists.size()+unsigned(accepting) && ge->lists.at(0x35000000)==lists.at(0x35000000),"prior retired list preserved");
        if(accepting){GeStateListServices::List stalled;stalled.start=0x08afe340;stalled.next_pc=0x08afe340;
            stalled.stalled=GeStateListServices::StalledSubmission{0x08afe340,0,0x08ab53f0,32,0x08af66c8};
            require(ge->lists.at(0x35000001)==stalled,"actual initial stall, options and zero executed commands");}
    }
    const char *expected_stop()const{return dither?"No recompiled function registered at 0x08A0F334":accepting?"No recompiled function registered at 0x08A0F208":"GE state list stall/callback/options unsupported";}
    void verify(psprecomp::Runtime &rt){
        require(entered==4 && returned==4 && !pending && threads->can_handoff(),"two balanced original interrupt pairs");
        if(!ThreadServices::same_context(rt.cpu(),expected))for(unsigned r=0;r<32;++r)if(rt.cpu().gpr[r]!=expected.gpr[r])
            std::cerr<<"GU start r"<<std::dec<<r<<" actual="<<std::hex<<rt.cpu().gpr[r]<<" expected="<<expected.gpr[r]<<'\n';
        if(rt.memory().bytes()!=ram){unsigned shown=0;for(unsigned i=0;i<ram.size() && shown<16;++i)if(rt.memory().bytes()[i]!=ram[i]){
            std::cerr<<"GU start RAM "<<std::hex<<(psprecomp::GuestMemory::kPhysicalBase+i)<<" actual="<<unsigned(rt.memory().bytes()[i])<<" expected="<<unsigned(ram[i])<<'\n';++shown;}}
        require(ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"stalled-list boundary complete CPU/RAM/VRAM");
        require(enqueue_requests==unsigned(accepting) && enqueue_publications==unsigned(accepting) && !enqueue_pending,"stalled enqueue counts");verify_ge();
        require(dithers==unsigned(dither),"one original dither helper");
        std::cout<<"Original GU list start published context and cached buffer aliases; two interrupt pairs and exact CPU/RAM/VRAM passed; "<<(dither?"original dither writer emitted four command words; list remains stalled":accepting?"real stalled list retained; reached first default-state helper":"enqueue explicitly unsupported")<<'\n';
    }
};
}
