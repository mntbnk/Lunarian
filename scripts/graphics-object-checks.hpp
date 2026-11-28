#pragma once
#include "controller-config-checks.hpp"
#include "manager-checks.hpp"
#include "graphics-vector-checks.hpp"
#include "graphics-angle-checks.hpp"
#include <cstring>
namespace ff4 {
struct GraphicsObjectChecks {
    psprecomp::AllegrexContext entry,allocate_cpu,lock_cpu,unlock_cpu,expected,constructor_cpu,defaults_cpu,vector_cpu,angle_cpu;
    std::vector<std::uint8_t> entry_ram,ram,lock_ram,locked_ram,unlock_ram,released_ram,constructor_ram,defaults_ram,vector_ram,angle_ram,vram;
    bool active=false,construct=false,defaults=false,vectors=false,angle=false;unsigned entries=0,allocations=0,locks=0,unlocks=0,lock_results=0,unlock_results=0,constructors=0,default_entries=0,vector_entries=0,angle_entries=0;
    unsigned manager=0,size=0,object=0,flags=0,old_used=0,old_free=0,old_blocks=0;
    std::unique_ptr<GraphicsAngleChecks> angle_library;
    GraphicsOrthographicChecks *command_phase() const {return angle_library && angle_library->tangent && angle_library->tangent->storage?angle_library->tangent->storage->commands.get():nullptr;}
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics object mismatch: ")+why);}
    GraphicsObjectChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):entry(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()){
        auto load=[&](unsigned address){unsigned value=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");std::memcpy(&value,ram.data()+at,4);return value;};
        auto word=[&](unsigned address,unsigned value){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&value,4);};
        manager=load(0x08aca1d8);size=load(manager+4);flags=load(manager+20);const auto sp=cpu.gpr[29];
        old_used=load(manager+8);old_free=load(manager+12);old_blocks=load(manager+16);
        require(cpu.pc==0x0891c270 && !load(0x08ac9cb4) && flags==1 && !load(0x08aca1e0) && !load(0x08af3f08) && !load(0x08af3f0c),"actual first object and released manager mutex");
        word(sp-32,0);word(sp-28,cpu.gpr[16]);word(sp-24,cpu.gpr[17]);word(sp-20,cpu.gpr[18]);word(sp-16,cpu.gpr[31]);word(sp-48,0x0891c2c0);
        lock_cpu=cpu;lock_cpu.set_gpr(4,0x08af3f08);lock_cpu.set_gpr(5,1);lock_cpu.set_gpr(6,0);lock_cpu.set_gpr(16,0x08ad0000);
        lock_cpu.set_gpr(29,sp-48);lock_cpu.set_gpr(31,0x089319f8);lock_cpu.pc=0x08a2f908;lock_ram=ram;
        word(0x08af3f08,1);word(0x08af3f0c,0x109);locked_ram=ram;word(0x08aca1e0,1);
        allocate_cpu=cpu;allocate_cpu.set_gpr(2,1);allocate_cpu.set_gpr(4,640);allocate_cpu.set_gpr(5,0);allocate_cpu.set_gpr(6,0);
        allocate_cpu.set_gpr(16,0x08ad0000);allocate_cpu.set_gpr(18,1);allocate_cpu.set_gpr(29,sp-32);allocate_cpu.set_gpr(31,0x0891c2e4);allocate_cpu.pc=0x089312ec;
        for(unsigned r=16;r<=22;++r)word(sp-64+4*(r-16),allocate_cpu.gpr[r]);word(sp-36,0x0891c2e4);word(sp-48,0x0891c2f8);
        const auto free=load(manager+0x34),tail=load(manager+0x28);const auto old_size=load(free+12);
        require(free && tail && !load(free+4) && load(free)==manager+0x30 && old_size>656 && !load(tail+4),"single front-split source");
        object=free+16;const auto rest=free+656;
        word(manager+0x34,rest);word(manager+0x38,rest);word(rest,manager+0x30);word(rest+4,0);word(rest+8,rest+16);word(rest+12,old_size-656);
        word(tail+4,free);word(free,tail);word(free+4,0);word(free+8,object);word(free+12,640);word(manager+0x28,free);
        word(manager+8,load(manager+8)+640);word(manager+12,load(manager+12)-656);word(manager+16,load(manager+16)+1);
        unlock_cpu=cpu;
        for(const auto [reg,value]:{std::pair{2u,object},{4u,0x08af3f08u},{5u,1u},{6u,1u},{7u,tail},{8u,object},{9u,0u},
            {16u,0x08ad0000u},{17u,object},{18u,1u},{29u,sp-48},{31u,0x08931974u}})unlock_cpu.set_gpr(reg,value);unlock_cpu.pc=0x08a2f900;unlock_ram=ram;
        word(0x08af3f08,0);word(0x08af3f0c,0);released_ram=ram;word(0x08aca1e0,0);
        expected=unlock_cpu;expected.set_gpr(2,0);expected.set_gpr(4,object);expected.set_gpr(5,0);expected.set_gpr(29,sp-32);
        expected.set_gpr(31,0x0891c308);expected.pc=0x0891bd5c;constructor_cpu=expected;constructor_ram=ram;
        construct=rt.has_function(0x0891bd5c);defaults=rt.has_function(0x0891bc40);require(!defaults || construct,"complete defaults profile");
        if(construct){
            word(sp-48,0x08ad0000);word(sp-44,0x0891c308);word(sp-64,0x0891bd74);
            for(const auto offset:{0u,4u,8u,16u,20u})word(object+offset,0);
            const auto id=load(0x08aca1c8)+1;word(0x08aca1c8,id);word(object+12,id);word(object+32,0x08af2314);
            expected.set_gpr(2,object);expected.set_gpr(4,object);expected.set_gpr(5,id);expected.set_gpr(16,object);
            expected.set_gpr(29,sp-48);expected.set_gpr(31,0x0891bd88);expected.pc=0x0891bc40;defaults_cpu=expected;defaults_ram=ram;
        }
        if(defaults){
            word(sp-64,0x0891bd88);
            for(const auto offset:{0x50u,0x54u,0x5cu,0x60u,0x64u,0x68u,0x6cu,0x80u,0x88u,0x8cu,0x15cu,0x160u,0x154u,0x168u,0x150u,0x208u,0x20cu})word(object+offset,0);
            for(const auto [offset,value]:{std::pair{0x158u,0x42200000u},{0x58u,0xc1200000u},{0x84u,0x3f800000u},{0x164u,0x477fff00u},
                {0x204u,0x3f800000u},{0x40u,0x40d00000u},{0x44u,0x457a0000u},{0x1f0u,0x3e3d0bd1u},{0x1f4u,0x3dd64097u},{0x1f8u,0x3f800000u},{0x1fcu,0x3f800000u}})word(object+offset,value);
            ram.at(object+0x200-psprecomp::GuestMemory::kPhysicalBase)=0;ram.at(object+0x270-psprecomp::GuestMemory::kPhysicalBase)=0;
            // C720 is encoded30: matrix7, vector2, four contiguous lanes120..123.
            for(unsigned lane=0;lane<4;++lane)word(object+0x70+4*lane,std::bit_cast<unsigned>(entry.vfpu[120+lane]));
            for(const auto offset:{0x90u,0xd0u})for(unsigned row=0;row<4;++row)for(unsigned column=0;column<4;++column)
                word(object+offset+16*row+4*column,row==column?0x3f800000:0);
            for(unsigned row=0;row<4;++row)for(unsigned column=0;column<4;++column)expected.vfpu[4*row+column]=row==column?1.0f:0.0f;
            expected.set_fpr_bits(12,0x3dd64097);expected.set_fpr_bits(13,0x3f800000);expected.set_fpr_bits(14,0x477fff00);
            expected.set_gpr(5,0xffffffff);expected.set_gpr(29,sp-64);expected.set_gpr(31,0x0891bd50);expected.pc=0x0891b744;
        }
        vectors=rt.has_function(0x0891b744);require(!vectors || defaults,"complete vector setup profile");
        if(vectors){vector_cpu=expected;vector_ram=ram;predict_graphics_vectors(expected,ram,object);}
        angle=rt.has_function(0x0891b654);require(!angle || vectors,"complete view-angle profile");
        if(angle){angle_cpu=expected;angle_ram=ram;predict_graphics_view_angle(expected,ram,object);}
        if(rt.has_function(0x08a08bbc)){require(angle,"complete angle-library profile");angle_library=std::make_unique<GraphicsAngleChecks>(rt,expected,ram);}
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x0891c270){active=true;++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram,"original initializer entry full CPU/RAM");inspect_manager(rt,manager,size);}
        if(!active)return;
        if(angle_library)angle_library->observe(rt,cpu,pc);
        if(command_phase() && command_phase()->active)return;
        if(pc==0x089312ec){++allocations;require(ThreadServices::same_context(cpu,allocate_cpu),"original640-byte allocator call full CPU");}
        if(pc==0x08a2f908){++locks;require(ThreadServices::same_context(cpu,lock_cpu) && rt.memory().bytes()==lock_ram,"actual manager lock entry full CPU/RAM");}
        if(pc==0x08a2f900){++unlocks;require(ThreadServices::same_context(cpu,unlock_cpu) && rt.memory().bytes()==unlock_ram,"actual manager unlock entry full CPU/RAM");}
        if(pc==0x0891bd5c){++constructors;require(ThreadServices::same_context(cpu,constructor_cpu) && rt.memory().bytes()==constructor_ram,"original constructor entry full CPU/RAM");}
        if(pc==0x0891bc40){++default_entries;require(ThreadServices::same_context(cpu,defaults_cpu) && rt.memory().bytes()==defaults_ram,"common base completed and defaults entry full CPU/RAM");}
        if(vectors && pc==0x0891b744){++vector_entries;require(ThreadServices::same_context(cpu,vector_cpu) && rt.memory().bytes()==vector_ram,"vector setup entry full CPU/RAM");}
        if(angle && pc==0x0891b654){++angle_entries;require(ThreadServices::same_context(cpu,angle_cpu) && rt.memory().bytes()==angle_ram,"view-angle entry full CPU/RAM");}
        require(rt.memory().vram_bytes()==vram,"no graphics-object pixel writes");
    }
    void post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){
        if(command_phase() && command_phase()->active){command_phase()->post_import(rt,cpu);return;}
        require(active && (cpu.pc==0x08a2f908 || cpu.pc==0x08a2f900),"only owned manager imports accepted");
        const bool lock=cpu.pc==0x08a2f908;auto prediction=lock?lock_cpu:unlock_cpu;prediction.set_gpr(2,0);
        require(ThreadServices::same_context(cpu,prediction) && rt.memory().bytes()==(lock?locked_ram:released_ram) && rt.memory().vram_bytes()==vram,"real mutex result and ownership publication full CPU/RAM/VRAM");
        if(lock)++lock_results;else ++unlock_results;
    }
    void verify(psprecomp::Runtime &rt){
        require(entries==1 && allocations==1 && locks==1 && unlocks==1 && lock_results==1 && unlock_results==1 && constructors==unsigned(construct) &&
            default_entries==unsigned(defaults) && vector_entries==unsigned(vectors) && angle_entries==unsigned(angle) &&
            (angle_library || (rt.stop_reason()==(angle?"No recompiled function registered at 0x08A08BBC":(vectors?"No recompiled function registered at 0x0891B654":(defaults?"No recompiled function registered at 0x0891B744":(construct?"No recompiled function registered at 0x0891BC40":"No recompiled function registered at 0x0891BD5C")))) &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram)),"complete original object phase CPU/RAM/VRAM");
        const auto heap=inspect_manager(rt,manager,size);
        const bool published=angle_library && angle_library->tangent && angle_library->tangent->storage && angle_library->tangent->storage->registered;
        const unsigned extra=command_phase()?GraphicsOrthographicChecks::kBytes:0,consumed=command_phase()?GraphicsOrthographicChecks::kConsumed:0;
        require(heap.used==old_used+640+extra && heap.free+656+consumed==old_free && heap.blocks.size()==old_blocks+1+unsigned(command_phase()!=nullptr) &&
            rt.memory().load32(manager+20)==flags && rt.memory().load32(0x08ac9cb4)==(published?object:0u),"complete heap accounting and exact constructor/publication phase");
        if(angle_library){angle_library->verify(rt);return;}
        std::cout<<"Original graphics initializer allocated640 bytes with a real manager lock pair; ";
        if(construct)std::cout<<"original constructor/common base and unique object ID initialized; ";
        if(defaults)std::cout<<"original scalar defaults and two VFPU identity matrices verified; ";
        if(vectors)std::cout<<"original vector normalization, view and global basis matrices verified; ";
        if(angle)std::cout<<"original view-angle helper reached real atan2 dependency08A08BBC with inputs10/0; ";
        std::cout<<"full CPU/RAM/VRAM passed; object still unpublished, no pixel writes\n";
    }
};
}
