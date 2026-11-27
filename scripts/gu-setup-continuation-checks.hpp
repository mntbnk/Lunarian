#pragma once
#include "thread-services.hpp"
#include <bit>
#include <cstring>
#include <iostream>
namespace ff4 {
struct GuSetupContinuationChecks {
    struct Boundary {unsigned pc;psprecomp::AllegrexContext cpu;std::size_t writes;};
    struct Write {unsigned offset,value;};
    psprecomp::AllegrexContext expected;
    std::vector<std::uint8_t> ram,vram,observed_ram;
    std::vector<Write> journal;std::size_t applied=0;
    std::vector<Boundary> boundaries;unsigned entries=0;
    bool viewport=false,near_far=false,scissor=false,raster=false,texture=false,finish=false;
    static constexpr unsigned global=0x08af6180,context=global+0x4c;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GU setup continuation mismatch: ")+why);}
    unsigned load(unsigned address)const{const auto offset=psprecomp::GuestMemory::canonical(address)-psprecomp::GuestMemory::kPhysicalBase;
        require(offset<=ram.size()-4,"predicted read range");unsigned value;std::memcpy(&value,ram.data()+offset,4);return value;}
    void word(unsigned address,unsigned value){const auto offset=psprecomp::GuestMemory::canonical(address)-psprecomp::GuestMemory::kPhysicalBase;
        require(offset<=ram.size()-4,"predicted write range");std::memcpy(ram.data()+offset,&value,4);journal.push_back({offset,value});}
    void regs(std::initializer_list<std::pair<unsigned,unsigned>> values){for(auto [reg,value]:values)expected.set_gpr(reg,value);}
    void save(unsigned pc){expected.pc=pc;boundaries.push_back({pc,expected,journal.size()});}
    void apply(std::size_t count){require(applied<=count && count<=journal.size(),"ordered prediction journal");
        while(applied<count){const auto &write=journal[applied++];std::memcpy(observed_ram.data()+write.offset,&write.value,4);}}
    const char *expected_stop()const{
        if(finish)return "Missing HLE import sceGe_user::0xE0D68148";
        if(texture)return "No recompiled function registered at 0x08A0F3F8";
        if(raster)return "No recompiled function registered at 0x08A0F89C";
        if(scissor)return "No recompiled function registered at 0x08A0F980";
        if(near_far)return "No recompiled function registered at 0x08A0F944";
        return viewport?"No recompiled function registered at 0x08A0F7B8":"No recompiled function registered at 0x08A0F714";
    }
    void enable_simple(psprecomp::Runtime &rt,unsigned state,unsigned opcode,unsigned target){
        require(expected.gpr[4]==state && rt.memory().load32(0x08ab5484+4*state)==target,"actual simple-enable argument/table route");
        save(0x08a0f640);const auto entry=expected;const auto sp=entry.gpr[29],flags=load(global+0x44),output=load(context+8);
        word(sp-16,entry.gpr[16]);word(sp-12,entry.gpr[17]);word(sp-8,entry.gpr[31]);
        regs({{2,0x08af0000},{4,context},{5,state},{6,1},{16,global},{17,state},{29,sp-16},{31,0x08a0f670}});save(0x08a0f9d8);
        word(output,opcode|1);word(context+8,output+4);word(global+0x44,flags|(1u<<state));expected=entry;
        regs({{2,opcode},{3,1u<<state},{4,flags|(1u<<state)},{5,flags},{6,output+4},{7,state*4},{8,context},{9,opcode|1}});expected.pc=entry.gpr[31];
    }
    GuSetupContinuationChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        expected(cpu),ram(before),vram(rt.memory().vram_bytes()),observed_ram(before){
        require(cpu.pc==0x08a0f640 && cpu.gpr[4]==2 && cpu.gpr[31]==0x0891e83c && load(context+8)==0x48afe390 &&
            rt.memory().load32(0x08ab548c)==0x08a0fa28,"actual state2 enable and original table target");
        save(0x08a0f640);const auto entry=expected;const auto sp=expected.gpr[29];
        const auto flags=load(global+0x44),sx=load(context+0xac),sy=load(context+0xb0),ex=load(context+0xb4),ey=load(context+0xb8);
        word(sp-16,entry.gpr[16]);word(sp-12,entry.gpr[17]);word(sp-8,entry.gpr[31]);
        regs({{2,0x08af0000},{4,context},{5,2},{6,1},{16,global},{17,2},{29,sp-16},{31,0x08a0f670}});
        save(0x08a0f9d8);
        const auto command=load(context+8),start=(sy<<10)|sx,end=(ey<<10)|ex;
        word(context+0xa8,1);word(command,0xd4000000|start);word(command+4,0xd5000000|end);
        word(command+8,0x15000000);word(command+12,0x16000000|end);word(context+8,command+16);word(global+0x44,flags|4);
        expected=entry;
        regs({{2,0x08ab5484},{3,4},{4,2048},{5,2048},{6,480},{7,272},{8,0x15000000},{10,0xd4000000|start},{11,ey<<10},
            {12,command+4},{13,0x16000000|end},{14,0xd5000000|end},{15,command+16},{24,0xd5000000},{25,0x16000000},{31,0x0891e850}});
        expected.pc=0x08a0f714;
        viewport=rt.has_function(0x08a0f714);
        if(viewport){
            save(0x08a0f714);
            require(rt.memory().load32(0x08ab5444)==0x3f000000 && rt.memory().load32(0x08ab5448)==0xbf000000,"actual viewport half-scale constants");
            const auto output=load(context+8);
            for(auto [fpr,value]:{std::pair{0u,0x45000000u},{1u,0xbf000000u},{2u,2048u},{3u,0x43700000u},{4u,0x45000000u},
                {5u,2048u},{6u,0xc3080000u},{7u,0x43880000u},{8u,0x3f000000u},{9u,0x43f00000u},{10u,272u},{11u,480u}})expected.set_fpr_bits(fpr,value);
            word(output,0x42437000);word(output+4,0x43c30800);word(output+8,0x45450000);word(output+12,0x46450000);word(context+8,output+16);
            regs({{2,output+16},{3,0x46000000},{4,0xffff},{5,0},{6,0x45000000},{7,0x450000},{8,0x450000},{9,output+4},
                {10,0x46450000},{11,0x45450000},{12,0x43c30800},{13,context},{14,0xc30800},{15,output},{24,0xc3080000},
                {25,0x42437000},{31,0x0891e85c}});expected.pc=0x08a0f7b8;
        }
        near_far=rt.has_function(0x08a0f7b8);
        if(near_far){
            require(viewport && rt.has_function(0x08a0fbe4) && rt.memory().load32(0x08ab5454)==0x3f000000 &&
                rt.memory().load32(0x08ab5494)==0x08a0facc,"actual near/far prerequisites, half constant and state4 target");
            save(0x08a0f7b8);const auto depth_entry=expected;
            word(sp-16,0x0891e85c);regs({{2,0x08af0000},{4,context},{5,65535},{6,0},{7,65535},{29,sp-16},{31,0x08a0f7d8}});
            save(0x08a0fbe4);
            const auto output=load(context+8),offset=load(context+0xe0);
            const float midpoint=65535.0f*0.5f,scale=midpoint-65535.0f,center=midpoint+static_cast<float>(std::bit_cast<std::int32_t>(offset));
            const auto scale_bits=std::bit_cast<unsigned>(scale),center_bits=std::bit_cast<unsigned>(center);
            word(context+0xd8,65535);word(context+0xdc,0);
            word(output,0x44000000|(scale_bits>>8));word(output+4,0x47000000|(center_bits>>8));word(output+8,0xd6000000);word(output+12,0xd700ffff);
            word(context+8,output+16);expected=depth_entry;
            for(auto [fpr,value]:{std::pair{0u,scale_bits},{1u,offset},{2u,0x3f000000u},{3u,std::bit_cast<unsigned>(midpoint)},
                {4u,std::bit_cast<unsigned>(65535.0f)},{5u,std::bit_cast<unsigned>(65535.0f)},{6u,center_bits},
                {7u,std::bit_cast<unsigned>(static_cast<float>(std::bit_cast<std::int32_t>(offset)))}})expected.set_fpr_bits(fpr,value);
            regs({{2,output+16},{3,0x44000000},{4,4},{5,0x44000000|(scale_bits>>8)},{6,0xd6000000},{7,scale_bits},{8,context},
                {9,output+4},{10,0xd700ffff},{11,0xd6000000},{12,0x47000000|(center_bits>>8)},{13,center_bits>>8},
                {14,center_bits},{15,output},{24,0xd7000000},{25,scale_bits>>8},{31,0x0891e864}});
            save(0x08a0f698);const auto disable_entry=expected;const auto actual_flags=load(global+0x44);
            word(sp-16,expected.gpr[16]);word(sp-12,expected.gpr[17]);word(sp-8,expected.gpr[31]);
            regs({{2,0x08af0000},{4,context},{5,4},{6,0},{7,context},{16,global},{17,4},{29,sp-16},{31,0x08a0f6c8}});
            save(0x08a0f9d8);const auto disable_output=load(context+8);
            word(disable_output,0x21000000);word(context+8,disable_output+4);word(global+0x44,actual_flags&~16u);
            expected=disable_entry;regs({{2,0x21000000},{3,0xffffffef},{4,0},{5,0},{6,480},{7,272},{8,context},{9,0x21000000},{31,0x0891e878}});
            expected.pc=0x08a0f944;
        }
        scissor=rt.has_function(0x08a0f944);
        if(scissor){
            require(near_far && rt.has_function(0x08a0fdbc) && load(context+0xa8)==1 && rt.memory().load32(0x08ab54a4)==0x08a0fafc,
                "actual scissor-enabled context, helper and state8 table target");
            save(0x08a0f944);const auto scissor_entry=expected;
            word(sp-16,0x0891e878);regs({{2,0},{3,0},{4,context},{5,0},{6,0},{7,480},{8,272},{10,480},{29,sp-16},{31,0x08a0f974}});
            save(0x08a0fdbc);const auto output=load(context+8),end=(271u<<10)|479u;
            word(context+0xac,0);word(context+0xb0,0);word(context+0xb4,479);word(context+0xb8,271);
            word(output,0xd4000000);word(output+4,0xd5000000|end);word(output+8,0x15000000);word(output+12,0x16000000|end);word(context+8,output+16);
            expected=scissor_entry;
            regs({{2,272},{3,0xd5000000},{4,8},{5,output+4},{6,0x15000000},{7,output+16},{8,output},{9,271},{10,context},
                {11,0x16000000|end},{12,0xd4000000},{13,1},{14,479},{15,end},{24,480},{25,0},{31,0x0891e880}});
            save(0x08a0f640);const auto enable_entry=expected;const auto actual_flags=load(global+0x44);
            word(sp-16,expected.gpr[16]);word(sp-12,expected.gpr[17]);word(sp-8,expected.gpr[31]);
            regs({{2,0x08af0000},{4,context},{5,8},{6,1},{16,global},{17,8},{29,sp-16},{31,0x08a0f670}});
            save(0x08a0f9d8);const auto enable_output=load(context+8);
            word(enable_output,0x1c000001);word(context+8,enable_output+4);word(global+0x44,actual_flags|0x100);
            expected=enable_entry;regs({{2,0x1c000000},{3,0x100},{4,0},{5,2},{6,3},{7,0},{8,0},{9,0x1c000001},{31,0x0891e898}});
            expected.pc=0x08a0f980;
        }
        raster=rt.has_function(0x08a0f980);
        if(raster){
            require(scissor && rt.has_function(0x08a0f920) && rt.has_function(0x08a0f848) && rt.has_function(0x08a0fe3c),"complete original blend/depth/shade-model profile");
            save(0x08a0f980);auto output=load(context+8);
            word(output,0xdf000032);word(output+4,0xe0000000);word(output+8,0xe1000000);word(context+8,output+12);
            regs({{2,0xe1000000},{3,output+12},{4,7},{5,0xe1000000},{6,0xdf000032},{7,0},{8,0},{9,0xe0000000},{10,0xe0000000},
                {11,context},{12,output},{13,0x32},{14,0xdf000000},{15,0x30},{24,0},{25,0x30},{31,0x0891e8a0}});
            save(0x08a0f920);output=load(context+8);word(output,0xde000007);word(context+8,output+4);
            regs({{2,0xde000007},{3,output+4},{4,1},{5,output},{6,context},{7,0xde000000},{8,0x08af0000},{31,0x0891e8a8}});
            enable_simple(rt,1,0x23000000,0x08a0fa1c);
            regs({{4,1},{31,0x0891e8b0}});save(0x08a0f848);
            word(sp-16,0x0891e8b0);regs({{3,0x08af0000},{4,context},{5,1},{29,sp-16},{31,0x08a0f864}});save(0x08a0fe3c);
            output=load(context+8);word(output,0x50000001);word(context+8,output+4);
            regs({{2,output},{3,output+4},{4,2},{5,0xc1000000},{29,sp},{31,0x0891e8c0}});expected.set_fpr_bits(12,0xc1000000);expected.pc=0x08a0f89c;
        }
        texture=rt.has_function(0x08a0f89c);
        if(texture){
            require(raster && rt.has_function(0x08a0f8f4) && rt.has_function(0x08a0f704) && rt.has_function(0x08a0f6f4) &&
                rt.has_function(0x08a0f870) && rt.has_function(0x08a0f820) && rt.has_function(0x08a0fc8c) &&
                rt.memory().load32(0x08ab544c)==0x41800000,"complete texture/face defaults profile and actual bias scale");
            save(0x08a0f89c);auto output=load(context+8);
            word(output,0xc8800002);word(context+8,output+4);
            expected.set_fpr_bits(0,0xffffff80);expected.set_fpr_bits(1,0xc3000000);expected.set_fpr_bits(2,0x41800000);
            regs({{2,output+4},{3,0x800000},{4,0x3fcccccd},{5,0x800002},{6,0xc8000000},{7,0x80},{8,output},{9,context},
                {10,0xffffff80},{11,127},{12,1},{13,0xffffff80},{14,0xffffff80},{15,0x08af0000},{31,0x0891e8d0}});
            expected.set_fpr_bits(12,0x3fcccccd);save(0x08a0f8f4);
            output=load(context+8);word(output,0xd03fcccc);word(context+8,output+4);
            regs({{2,output+4},{3,0x08af0000},{4,0},{5,output},{6,context},{7,0x3fcccc},{8,0xd0000000},{9,0x3fcccccd},{31,0x0891e8d8}});
            save(0x08a0f704);word(context+0xd4,0);regs({{3,0x08af0000},{4,0},{5,context},{31,0x0891e8e0}});
            save(0x08a0f6f4);word(context+0xd0,0);regs({{3,0x08af0000},{4,1},{5,1},{31,0x0891e8ec}});
            save(0x08a0f870);output=load(context+8);word(output,0xc6000101);word(context+8,output+4);
            regs({{2,output+4},{3,0xc6000101},{4,0},{6,output},{7,context},{8,0x101},{9,0x100},{10,0x08af0000},{31,0x0891e8f4}});
            save(0x08a0f820);word(sp-16,0x0891e8f4);regs({{3,0x08af0000},{4,context},{5,0},{29,sp-16},{31,0x08a0f83c}});
            save(0x08a0fc8c);output=load(context+8);word(output,0x9b000001);word(context+8,output+4);
            regs({{2,output},{3,output+4},{4,5},{29,sp},{31,0x0891e8fc}});
            enable_simple(rt,5,0x1d000000,0x08a0fad8);
            require(load(sp)==0x0891ea5c,"original initializer saved caller return");
            regs({{29,sp+16},{31,0x0891ea64}});expected.pc=0x08a0f3f8;
        }
        finish=rt.has_function(0x08a0f3f8);
        if(finish){
            require(texture && rt.has_function(0x08a0ed04) && rt.has_function(0x08a10028) && load(global+0x0c)==0 &&
                load(context+0x10)==0 && load(global+0x18)==0x35000001 && rt.memory().load32(0x08ab545c)==0x08a0ed64,
                "actual mode0 finish, original helper and active list ID");
            save(0x08a0f3f8);const auto outer_sp=expected.gpr[29];
            word(outer_sp-16,expected.gpr[31]);regs({{4,0},{29,outer_sp-16},{31,0x08a0f408}});save(0x08a0ed04);
            word(outer_sp-32,expected.gpr[16]);word(outer_sp-28,expected.gpr[17]);word(outer_sp-24,0x08a0f408);
            const auto output=load(context+8);word(output,0x0f000000);word(output+4,0x0c000000);word(context+8,output+8);
            regs({{2,0x80000000},{3,0},{4,1},{5,global},{6,0x08a0ed64},{7,0},{8,0x08ab545c},{9,0},
                {10,0x08ab545c},{11,0x08ab0000},{12,output+4},{13,0x0c000000},{14,context},{15,output+8},
                {16,0x08af0000},{17,output},{24,0x0f000000},{25,0x0f000000},{29,outer_sp-32},{31,0x08a0ed94}});
            save(0x08a10028);word(outer_sp-48,0x08a0ed94);
            regs({{2,0},{3,context},{4,0x35000001},{5,output+8},{29,outer_sp-48},{31,0x08a10070}});
            save(0x08a2f690);
        }
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc!=0x08a0f640 && pc!=0x08a0f714 && pc!=0x08a0f7b8 && pc!=0x08a0fbe4 && pc!=0x08a0f944 && pc!=0x08a0fdbc &&
            pc!=0x08a0f980 && pc!=0x08a0f920 && pc!=0x08a0f848 && pc!=0x08a0fe3c &&
            pc!=0x08a0f89c && pc!=0x08a0f8f4 && pc!=0x08a0f704 && pc!=0x08a0f6f4 && pc!=0x08a0f870 && pc!=0x08a0f820 && pc!=0x08a0fc8c &&
            pc!=0x08a0f3f8 && pc!=0x08a0ed04 && pc!=0x08a10028 && pc!=0x08a2f690 &&
            !(pc==0x08a0f698 && cpu.gpr[4]==4) && !(pc==0x08a0f9d8 &&
            (cpu.gpr[31]==0x08a0f670 || (cpu.gpr[31]==0x08a0f6c8 && cpu.gpr[5]==4))))return;
        require(entries<boundaries.size(),"bounded setup entries");const auto &boundary=boundaries[entries++];
        apply(boundary.writes);
        require(pc==boundary.pc && ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==observed_ram &&
            rt.memory().vram_bytes()==vram,"original setup entry CPU/RAM/VRAM");
    }
    void verify(psprecomp::Runtime &rt){
        apply(journal.size());require(observed_ram==ram,"complete predicted journal matches independent final RAM");
        require(entries==boundaries.size() && rt.stop_reason()==expected_stop() && ThreadServices::same_context(rt.cpu(),expected) &&
            rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"complete setup return CPU/RAM/VRAM");
        if(finish)std::cout<<"Original mode0 list finish emitted FINISH/END; pointer="<<std::hex<<load(context+8)<<"; actual stall-update request ID35000001 reached at08A2F690; "<<std::dec<<entries<<" native boundaries and complete CPU/RAM/VRAM passed; GPU unchanged\n";
        else if(texture)std::cout<<"Original graphics defaults initializer completed through viewport/depth/scissor, blend, shade, texture bias/filter, front face and state5; "<<std::dec<<entries<<" exact native boundaries; list pointer="<<std::hex<<load(context+8)<<"; next original list-finish helper08A0F3F8 reached; complete CPU/RAM/VRAM passed\n";
        else std::cout<<"Original state2 enable emitted actual context clipping words and set its GU flag; "<<(raster?"viewport, depth range, scissor, blend, depth compare, state1 and shade model passed; next original LOD-bias helper08A0F89C reached":(scissor?"viewport, near/far, state4 disable, scissor and state8 enable passed; next original blend helper08A0F980 reached":(near_far?"viewport and near/far depth-range writers plus state4 disable passed; next original scissor helper08A0F944 reached":(viewport?"viewport emitted four checked float24 words; next original near/far depth-range helper08A0F7B8 reached":"next original viewport helper08A0F714 reached"))))<<"; complete CPU/RAM/VRAM passed\n";
    }
};
}
