#pragma once
#include "controller-config-checks.hpp"
#include "manager-checks.hpp"
#include "graphics-buffer-resume-checks.hpp"
#include <cstring>
namespace ff4 {
struct GraphicsOrthographicChecks {
    static constexpr unsigned kBytes=393280,kConsumed=kBytes+16;
    struct Import {psprecomp::AllegrexContext before,after;std::vector<std::uint8_t> pre_ram,post_ram;bool enabled_before,enabled_after;};
    psprecomp::AllegrexContext entry,expected,allocate_cpu,gu_cpu,cursor_cpu;
    std::vector<std::uint8_t> entry_ram,ram,allocate_ram,gu_ram,cursor_ram,vram;
    std::vector<Import> imports;
    std::unique_ptr<GraphicsBufferResumeChecks> buffers;
    std::function<bool()> interrupts_enabled;
    bool active=false,pending=false,cursor=false;unsigned entries=0,allocations=0,gu_entries=0,entered=0,returned=0,cursor_entries=0;
    unsigned manager=0,size=0,buffer=0,aligned=0,old_used=0,old_free=0,old_blocks=0;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Orthographic continuation mismatch: ")+why);}
    GraphicsOrthographicChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &before,const std::vector<std::uint8_t> &image):
        entry(before),expected(before),entry_ram(image),ram(image),vram(rt.memory().vram_bytes()){
        auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
        auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&bits,4);};
        auto begin=[&](unsigned pc,bool enabled){expected.pc=pc;imports.push_back({expected,{},ram,{},enabled,enabled});};
        auto finish=[&](bool enabled){imports.back().after=expected;imports.back().post_ram=ram;imports.back().enabled_after=enabled;};
        const auto object=load(0x08ac9cb4),frame=entry.gpr[29];
        require(entry.pc==0x0891c08c && entry.gpr[4]==0x08a6eb00 && entry.gpr[31]==0x0891c350 && object,"actual published object and original orthographic input");
        const unsigned input[6]{0,0x43f00000,0x43880000,0,0xc77fff00,0x477fff00};
        for(unsigned i=0;i<6;++i)require(load(0x08a6eb00+4*i)==input[i],"original480x272/near/far constants");
        const float ix=1.0f/-480.0f,iy=1.0f/272.0f,iz=1.0f/-131070.0f;
        const float projection[16]{-2.0f*ix,0,0,0,0,-2.0f*iy,0,0,0,0,2.0f*iz,0,480.0f*ix,272.0f*iy,0.0f*iz,1};
        for(unsigned i=0;i<16;++i){word(object+0xd0+4*i,std::bit_cast<unsigned>(projection[i]));expected.vfpu[16+i]=projection[i];}
        expected.vfpu[0]=480;expected.vfpu[1]=ix;expected.vfpu[2]=272;expected.vfpu[3]=iy;expected.vfpu[4]=0;expected.vfpu[5]=iz;expected.vfpu[6]=2;
        expected.set_gpr(5,object+0xd0);
        for(const auto [r,offset]:{std::pair{16u,4u},{17u,8u},{18u,12u},{31u,16u}})expected.set_gpr(r,load(frame+offset));
        require(expected.gpr[31]==0x08907d80,"actual object initializer return");const auto sp=frame+32;expected.set_gpr(29,sp);
        manager=load(0x08aca1d8);size=load(manager+4);old_used=load(manager+8);old_free=load(manager+12);old_blocks=load(manager+16);
        require(load(manager+20)==1 && !load(0x08aca1e0) && !load(0x08af3f08) && !load(0x08af3f0c),"released allocator and original flags");
        word(sp-16,0x08907d88);expected.set_gpr(4,0x08af3f08);expected.set_gpr(5,1);expected.set_gpr(6,0);expected.set_gpr(29,sp-16);expected.set_gpr(31,0x089319f8);
        begin(0x08a2f908,true);expected.set_gpr(2,0);word(0x08af3f08,1);word(0x08af3f0c,0x109);finish(true);word(0x08aca1e0,1);
        expected.set_gpr(2,1);expected.set_gpr(4,kBytes);expected.set_gpr(5,0);expected.set_gpr(6,0);expected.set_gpr(16,1);expected.set_gpr(29,sp);expected.set_gpr(31,0x08907db0);expected.pc=0x089312ec;
        allocate_cpu=expected;allocate_ram=ram;
        for(unsigned r=16;r<=22;++r)word(sp-32+4*(r-16),expected.gpr[r]);word(sp-4,0x08907db0);
        const auto free=load(manager+0x34),tail=load(manager+0x28),old_size=load(free+12);buffer=free+16;aligned=(buffer+63)&0xffffffc0u;
        require(free && tail && !load(free+4) && load(free)==manager+0x30 && old_size>kConsumed && !load(tail+4),"single front split for original command allocation");
        require(!(aligned&63) && aligned>=buffer && aligned+0x60000<=buffer+kBytes,"two command capacities fit after original64-byte alignment");
        const auto rest=free+kConsumed;
        word(manager+0x34,rest);word(manager+0x38,rest);word(rest,manager+0x30);word(rest+4,0);word(rest+8,rest+16);word(rest+12,old_size-kConsumed);
        word(tail+4,free);word(free,tail);word(free+4,0);word(free+8,buffer);word(free+12,kBytes);word(manager+0x28,free);
        word(manager+8,old_used+kBytes);word(manager+12,old_free-kConsumed);word(manager+16,old_blocks+1);word(sp-16,0x08907dc4);
        for(const auto [r,value]:{std::pair{2u,buffer},{4u,0x08af3f08u},{5u,1u},{6u,1u},{7u,tail},{8u,buffer},{9u,0u},{16u,buffer},{29u,sp-16},{31u,0x08931974u}})expected.set_gpr(r,value);
        begin(0x08a2f900,true);expected.set_gpr(2,0);word(0x08af3f08,0);word(0x08af3f0c,0);finish(true);word(0x08aca1e0,0);
        word(0x08ac97f4,buffer);word(0x08ac97e8,0);for(const auto address:{0x08ac97f8u,0x08ac97ecu,0x08ac97f0u})word(address,aligned);
        expected.set_gpr(4,4);expected.set_gpr(5,aligned);expected.set_gpr(6,0x30000);expected.set_gpr(16,0x08ad0000);expected.set_gpr(29,sp);expected.set_gpr(31,0x08907e04);expected.pc=0x08a0ea9c;
        gu_cpu=expected;gu_ram=ram;
        constexpr unsigned global=0x08af6180,record=global+0x4c+4*0xfc;
        const auto previous=load(global+12);require(load(global)==1 && load(global+4)==1 && load(record+0xf8)==0xffffffff && previous==0xffffffff,"actual initialized free context4 and completed prior context");
        const auto gu_frame=sp-48;for(unsigned r=16;r<=20;++r)word(gu_frame+4*(r-16),expected.gpr[r]);word(gu_frame+20,expected.gpr[31]);word(gu_frame+32,expected.fpr_bits(20));
        expected.set_gpr(3,1);expected.set_gpr(16,4);expected.set_gpr(17,global);expected.set_gpr(18,aligned);expected.set_gpr(19,0x08af0000);expected.set_gpr(20,0x30000);
        expected.set_gpr(29,gu_frame);expected.set_gpr(31,0x08a0eae0);
        begin(0x08a2f8f8,true);expected.set_gpr(2,1);finish(false);
        word(record+0xf8,previous);word(global+0x48,record);word(global+12,4);
        for(const auto [r,value]:{std::pair{3u,0xffffffffu},{4u,1u},{5u,4u*0xfcu},{6u,global+4*0xfc},{9u,record},{10u,previous},{11u,global+0x4c},{31u,0x08a0eb18u}})expected.set_gpr(r,value);
        begin(0x08a2f918,false);finish(true);
        word(record+12,0x30000);word(record+4,aligned&0x0fffffff);word(record+8,aligned&0x0fffffff);
        expected.set_gpr(2,0);expected.set_gpr(3,0);expected.set_gpr(4,0);expected.set_gpr(5,4);expected.set_gpr(7,1);expected.set_gpr(8,1);expected.set_gpr(12,record);expected.set_gpr(13,aligned&0x0fffffff);
        for(unsigned r=16;r<=20;++r)expected.set_gpr(r,gu_cpu.gpr[r]);expected.set_gpr(29,sp);expected.set_gpr(31,0x08907e0c);expected.pc=0x08a0f414;
        cursor=rt.has_function(0x08a0f414);
        if(cursor){
            cursor_cpu=expected;cursor_ram=ram;
            // The actual null-output query returns the real current cursor.
            // Original caller writes three words, retaining context cursor
            // until its subsequent setter actually executes.
            expected.set_gpr(2,aligned);expected.set_gpr(4,aligned+12);expected.set_gpr(5,0x9c000000);expected.set_gpr(6,record);
            expected.set_gpr(7,0x08af0000);expected.set_gpr(10,global);expected.set_gpr(31,0x08907e48);expected.pc=0x08a0f450;
            word(aligned,0xd2000003);word(aligned+4,0x9d000200);word(aligned+8,0x9c000000);word(0x08ac97ec,aligned+12);
        }
        if(rt.has_function(0x08a0f450)){require(cursor,"complete buffer-resume profile");buffers=std::make_unique<GraphicsBufferResumeChecks>(rt,expected,ram);}
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x0891c08c){active=true;++entries;require(interrupts_enabled && interrupts_enabled() && ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram,"original orthographic entry full CPU/RAM and enabled worker");}
        if(!active)return;
        if(buffers){buffers->observe(rt,cpu,pc);if(buffers->active)return;}
        if(pc==0x089312ec){++allocations;require(ThreadServices::same_context(cpu,allocate_cpu) && rt.memory().bytes()==allocate_ram,"original393280-byte allocator entry full CPU/RAM");}
        if(pc==0x08a0ea9c){++gu_entries;require(ThreadServices::same_context(cpu,gu_cpu) && rt.memory().bytes()==gu_ram,"original context4 list-start entry full CPU/RAM");}
        if(cursor && pc==0x08a0f414){++cursor_entries;require(ThreadServices::same_context(cpu,cursor_cpu) && rt.memory().bytes()==cursor_ram,"original null-output cursor query entry full CPU/RAM");}
        if(pc!=0x08a2f908 && pc!=0x08a2f900 && pc!=0x08a2f8f8 && pc!=0x08a2f918)return;
        require(!pending && entered<imports.size(),"owned bounded import sequence");const auto &b=imports[entered];
        require(pc==b.before.pc && ThreadServices::same_context(cpu,b.before) && rt.memory().bytes()==b.pre_ram && interrupts_enabled()==b.enabled_before,"real mutex/interrupt entry CPU/RAM/enabled");pending=true;++entered;
    }
    void post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){
        if(buffers && buffers->active){buffers->post_import(rt,cpu);return;}
        require(active && pending && returned<imports.size(),"no unowned or fabricated import result");const auto &b=imports[returned];
        require(ThreadServices::same_context(cpu,b.after) && rt.memory().bytes()==b.post_ram && rt.memory().vram_bytes()==vram && interrupts_enabled()==b.enabled_after,"real mutex/interrupt result full CPU/RAM/VRAM/enabled");pending=false;++returned;
    }
    void verify(psprecomp::Runtime &rt){
        if(buffers){
            require(entries==1 && allocations==1 && gu_entries==1 && cursor_entries==1 && entered==4 && returned==4 && !pending && interrupts_enabled(),"complete prior orthographic/allocation/context sequence");
            const auto heap=inspect_manager(rt,manager,size);require(heap.used==old_used+kBytes && heap.free+kConsumed==old_free && heap.blocks.size()==old_blocks+1 && !rt.memory().load32(0x08aca1e0),"command allocation retained through buffer resume");
            buffers->verify(rt);return;
        }
        if(!ThreadServices::same_context(rt.cpu(),expected)){
            const auto &got=rt.cpu();std::cerr<<"Orthographic stop="<<rt.stop_reason()<<" pc="<<std::hex<<got.pc<<" expected="<<expected.pc<<"\n";
            for(unsigned r=0;r<32;++r){if(got.gpr[r]!=expected.gpr[r])std::cerr<<"gpr"<<std::dec<<r<<std::hex<<" got="<<got.gpr[r]<<" expected="<<expected.gpr[r]<<"\n";if(got.fpr_bits(r)!=expected.fpr_bits(r))std::cerr<<"fpr"<<std::dec<<r<<std::hex<<" got="<<got.fpr_bits(r)<<" expected="<<expected.fpr_bits(r)<<"\n";}
        }
        require(entries==1 && allocations==1 && gu_entries==1 && cursor_entries==unsigned(cursor) && entered==4 && returned==4 && !pending && interrupts_enabled() &&
            rt.stop_reason()==(cursor?"No recompiled function registered at 0x08A0F450":"No recompiled function registered at 0x08A0F414") && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"orthographic return/allocation/context4 full CPU/RAM/VRAM");
        const auto heap=inspect_manager(rt,manager,size);require(heap.used==old_used+kBytes && heap.free+kConsumed==old_free && heap.blocks.size()==old_blocks+1 && !rt.memory().load32(0x08aca1e0),"complete new command allocation partition/accounting and released depth");
        std::cout<<"Original480x272 orthographic setup and object initializer returned; original393280-byte allocation, real manager lock pair,64-byte buffer alignment and context4 start with one real interrupt pair passed; ";
        if(cursor)std::cout<<"real cursor query returned and three original header words were written; cursor setter08A0F450 pending; ";
        else std::cout<<"next08A0F414; ";
        std::cout<<"full CPU/RAM/VRAM, no GE submission or pixels\n";
    }
};
}
