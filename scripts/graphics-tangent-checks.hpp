#pragma once
#include "controller-config-checks.hpp"
#include "graphics-matrix-store-checks.hpp"
#include <cstring>
namespace ff4 {
struct GraphicsTangentChecks {
    psprecomp::AllegrexContext entry,core_entry,expected;
    std::vector<std::uint8_t> entry_ram,core_ram,ram,vram;
    unsigned entries=0,cores=0;
    std::unique_ptr<GraphicsMatrixStoreChecks> storage;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics tangent mismatch: ")+why);}
    GraphicsTangentChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &before,const std::vector<std::uint8_t> &image):
        entry(before),expected(before),entry_ram(image),ram(image),vram(rt.memory().vram_bytes()){
        auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
        auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&bits,4);};
        const auto bits=[](float f){return std::bit_cast<unsigned>(f);};const auto value=[](unsigned b){return std::bit_cast<float>(b);};
        const auto sp=entry.gpr[29],object=entry.gpr[16];
        require(entry.pc==0x08a08b28 && entry.fpr_bits(12)==0x3eb2b8c3 && entry.gpr[31]==0x0891bacc && rt.has_function(0x08a0ba24),"actual20-degree input and original tangent core");
        word(sp-8,entry.fpr_bits(12));word(sp-4,entry.gpr[31]);
        expected.set_gpr(4,1);expected.set_gpr(5,0x7f800000);expected.set_gpr(29,sp-16);expected.set_gpr(31,0x08a08b80);expected.set_fpr_bits(13,0);expected.pc=0x08a0ba24;
        core_entry=expected;core_ram=ram;
        word(sp-48,entry.fpr_bits(12));word(sp-28,0x08a08b80);
        float coefficient[13]{};for(unsigned i=0;i<13;++i){coefficient[i]=value(load(0x08ab4eb4+4*i));require(std::isfinite(coefficient[i]),"original finite polynomial coefficients");}
        // Independent odd/even polynomial groups from the inspected core,
        // retaining binary32 rounding at every multiply and add. No host tan.
        const float x=entry.fpr[12],square=x*x,fourth=square*square,cube=x*square;
        float odd=coefficient[11]*fourth;odd=coefficient[9]+odd;odd=fourth*odd;odd=coefficient[7]+odd;odd=fourth*odd;
        odd=coefficient[5]+odd;odd=fourth*odd;odd=coefficient[3]+odd;odd=fourth*odd;odd=coefficient[1]+odd;
        float even=coefficient[12]*fourth;even=coefficient[10]+even;even=fourth*even;even=coefficient[8]+even;even=fourth*even;
        even=coefficient[6]+even;even=fourth*even;even=coefficient[4]+even;even=fourth*even;even=coefficient[2]+even;even=square*even;
        const float sum=odd+even,scaled=cube*sum,remainder=0.0f+scaled,high=coefficient[0]*cube,low=square*remainder;
        const float correction=(0.0f+low)+high,tangent=correction+x;
        for(const auto [r,v]:{std::pair{0u,tangent},{1u,coefficient[5]},{2u,coefficient[8]},{3u,coefficient[6]},{4u,coefficient[3]},
            {5u,coefficient[4]},{6u,coefficient[2]},{12u,x},{13u,correction},{14u,low},{15u,remainder},{16u,even},{17u,high},{18u,cube},{19u,coefficient[1]}})expected.set_fpr_bits(r,bits(v));
        expected.set_gpr(4,0xbf800000);expected.set_gpr(5,1);expected.set_gpr(6,1);expected.set_gpr(7,bits(x));expected.set_gpr(8,0x08ab0000);expected.set_gpr(9,0x08ab4eb4);
        expected.set_gpr(29,sp);expected.set_gpr(31,0x0891bacc);expected.pc=0x0891bacc;
        // Original caller computes the symmetric frustum limits, using the
        // original near/aspect constants and actual zero offsets.
        require(load(object+0x40)==0x40d00000 && load(object+0x44)==0x457a0000 && load(object+0x204)==0x3f800000 &&
            !load(object+0x15c) && !load(object+0x160) && !load(object+0x208) && !load(object+0x20c),"actual near/far/scales and zero offsets");
        float height=6.5f*tangent;height=height*1.0f;const float width=height*value(0x3fe1e1e2);
        const float doubled=height*2.0f,offset_y=(0.0f*doubled)*value(0x3b70f0f1),offset_x=((0.0f*doubled)*value(0x3fe1e1e2))*value(0x3b088889);
        const float left=(-width-offset_x)+0.0f,right=(width-offset_x)+0.0f,bottom=(offset_y-height)-0.0f,top=(height+offset_y)-0.0f;
        word(object+0x30,bits(right));word(object+0x34,bits(left));word(object+0x38,bits(top));word(object+0x3c,bits(bottom));
        for(const auto [r,v]:{std::pair{12u,top},{13u,bottom},{14u,offset_y},{15u,width},{16u,0.0f},{17u,0.0f},{18u,left}})expected.set_fpr_bits(r,bits(v));
        // The next matrix is cleared, then C000 and S010/S011/S012/S013
        // hold the frustum bounds, near, far, twice-near and near*far.
        for(unsigned lane=16;lane<32;++lane)expected.vfpu[lane]=0;
        expected.vfpu[0]=right;expected.vfpu[1]=left;expected.vfpu[2]=top;expected.vfpu[3]=bottom;
        expected.vfpu[4]=6.5f;expected.vfpu[5]=4000.0f;expected.vfpu[6]=13.0f;expected.vfpu[7]=26000.0f;
        expected.set_gpr(4,object+0xd0);expected.set_gpr(5,object+0x30);
        // With pair/quad VBFY1 lowering, the original code computes the
        // perspective matrix and combines it with the existing view.
        const float span_x=(-left)+right,span_y=(-bottom)+top;
        const float inverse_x=1.0f/span_x,inverse_y=1.0f/span_y,inverse_depth=1.0f/(-4000.0f+6.5f);
        const float projection[16]{13.0f*inverse_x,0,0,0,0,13.0f*inverse_y,0,0,
            (right+left)*inverse_x,(top+bottom)*inverse_y,(6.5f+4000.0f)*inverse_depth,-1,
            0,0,(26000.0f+26000.0f)*inverse_depth,0};
        const float view[16]{-1,0,0,0,0,1,0,0,0,0,-1,0,0,0,-10,1};
        for(unsigned lane=0;lane<16;++lane){word(object+0xd0+4*lane,bits(projection[lane]));expected.vfpu[16+lane]=projection[lane];expected.vfpu[32+lane]=view[lane];}
        for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row){
            float dot=0;for(unsigned component=0;component<4;++component)dot+=projection[4*component+row]*view[4*column+component];
            expected.vfpu[4*column+row]=dot;word(sp+32+16*column+4*row,bits(dot));
        }
        expected.set_gpr(4,sp+32);expected.set_gpr(5,object+0x1f0);expected.set_gpr(31,0x0891bc24);expected.pc=0x08a17ff8;
        if(rt.has_function(0x08a17ff8))storage=std::make_unique<GraphicsMatrixStoreChecks>(rt,expected,ram);
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(storage)storage->observe(rt,cpu,pc);
        if(pc==0x08a08b28){++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram,"original tangent wrapper entry full CPU/RAM");}
        if(pc==0x08a0ba24){++cores;require(ThreadServices::same_context(cpu,core_entry) && rt.memory().bytes()==core_ram,"original tangent core entry full CPU/RAM");}
    }
    void verify(psprecomp::Runtime &rt){
        if(storage){require(entries==1 && cores==1,"complete prior tangent sequence");storage->verify(rt);return;}
        if(!ThreadServices::same_context(rt.cpu(),expected)){
            const auto &got=rt.cpu();std::cerr<<"Tangent stop="<<rt.stop_reason()<<" pc="<<std::hex<<got.pc<<" expected="<<expected.pc<<"\n";
            for(unsigned r=0;r<32;++r){if(got.gpr[r]!=expected.gpr[r])std::cerr<<"gpr"<<std::dec<<r<<std::hex<<" got="<<got.gpr[r]<<" expected="<<expected.gpr[r]<<"\n";
                if(got.fpr_bits(r)!=expected.fpr_bits(r))std::cerr<<"fpr"<<std::dec<<r<<std::hex<<" got="<<got.fpr_bits(r)<<" expected="<<expected.fpr_bits(r)<<"\n";}
        }
        require(entries==1 && cores==1 && rt.stop_reason()=="No recompiled function registered at 0x08A17FF8" &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"original tangent return, butterfly perspective matrix and combined view full CPU/RAM/VRAM");
        std::cout<<"Original tangent polynomial returned; both original VBFY1 operations built the perspective matrix and combined view; next original matrix helper08A17FF8; full CPU/RAM/VRAM passed\n";
    }
};
}
