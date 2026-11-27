#pragma once
#include "controller-config-checks.hpp"
#include <algorithm>
#include <cstring>
namespace ff4 {
// Independent prediction for the observed default camera path, through its
// first call. No opcode dispatch or framework VFPU execution helpers here.
inline void predict_graphics_vectors(psprecomp::AllegrexContext &cpu,
                                     std::vector<std::uint8_t> &ram,unsigned object){
    auto require=[](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics vector prediction: ")+why);};
    auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
    auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"write range");std::memcpy(ram.data()+at,&bits,4);};
    auto store=[&](unsigned address,float value){word(address,std::bit_cast<unsigned>(value));};
    require(cpu.pc==0x0891b744 && cpu.gpr[4]==object && cpu.gpr[5]==0xffffffff &&
        cpu.vfpu_ctrl[0]==0xe4 && cpu.vfpu_ctrl[1]==0xe4 && cpu.vfpu_ctrl[2]==0,"default entry and clear prefixes");
    for(unsigned lane=0;lane<4;++lane){
        require(load(object+0x50+4*lane)==(lane==2?0xc1200000u:0u),"default eye");
        require(load(object+0x60+4*lane)==0 && load(object+0x80+4*lane)==(lane==1?0x3f800000u:0u),"default target/up");
    }
    require(std::bit_cast<unsigned>(cpu.vfpu[119])==0,"previous original math initialization supplied C710.w");
    const auto sp=cpu.gpr[29]-144;
    word(sp+112,cpu.fpr_bits(20));word(sp+116,cpu.gpr[16]);word(sp+120,cpu.gpr[17]);word(sp+124,cpu.gpr[18]);word(sp+128,cpu.gpr[31]);
    for(const auto offset:{0u,16u})for(unsigned lane=0;lane<4;++lane)store(sp+offset+4*lane,lane==2?10.0f:0.0f);
    // target-eye = (0,0,10), normalized and destination-saturated to (0,0,1).
    for(unsigned lane=0;lane<4;++lane){cpu.vfpu[116+lane]=lane==2?1.0f:0.0f;store(object+0x70+4*lane,cpu.vfpu[116+lane]);}
    // The eye-target/up basis is diagonal (-1,+1,-1,+1). Matrix2 is scratch,
    // matrix3 retains that orientation; matrix1 also receives the negated eye
    // and homogeneous translation. Keep signed zero from the negation.
    for(unsigned lane=0;lane<16;++lane){
        const float axis=lane==0||lane==10?-1.0f:(lane==5||lane==15?1.0f:0.0f);
        cpu.vfpu[16+lane]=axis;cpu.vfpu[32+lane]=axis;cpu.vfpu[48+lane]=axis;
    }
    cpu.vfpu[16]=-0.0f;cpu.vfpu[17]=-0.0f;cpu.vfpu[18]=10.0f;
    cpu.vfpu[20]=0.0f;cpu.vfpu[21]=0.0f;cpu.vfpu[22]=-10.0f;cpu.vfpu[23]=1.0f;
    for(unsigned lane=0;lane<12;++lane)store(object+0x90+4*lane,cpu.vfpu[48+lane]);
    for(unsigned lane=0;lane<4;++lane)store(object+0xc0+4*lane,cpu.vfpu[20+lane]);
    // A second basis uses the pre-existing global vector, not a guessed up
    // direction or a value read back from generated output.
    const float ux=std::bit_cast<float>(load(0x08af9540)),uy=std::bit_cast<float>(load(0x08af9544)),uz=std::bit_cast<float>(load(0x08af9548));
    require(std::isfinite(ux) && std::isfinite(uy) && std::isfinite(uz),"finite global basis input");
    const float rx=uy*1.0f-uz*0.0f,ry=uz*0.0f-ux*1.0f;
    // The cross product's final lane is a four-term dot after the T-prefix
    // rewrite, with the missing input lane zero. Retain its zero sign.
    const float rz=ux*0.0f+uy*(-0.0f)+uz*0.0f+0.0f*0.0f;
    const float length2=((0.0f+rx*rx)+ry*ry)+rz*rz;
    const float inverse=length2==0.0f?0.0f:1.0f/std::sqrt(length2);
    const auto clamp=[](float value){return std::clamp(value,-1.0f,1.0f);};
    const float x=clamp(rx*inverse),y=clamp(ry*inverse),z=clamp(rz*inverse);
    const float basis[16]{x,y,z,0.0f,0.0f*z-1.0f*y,1.0f*x-0.0f*z,
        0.0f*y+0.0f*(-x)+1.0f*0.0f+0.0f*0.0f,0.0f,0.0f,0.0f,1.0f,0.0f,0.0f,0.0f,0.0f,1.0f};
    for(unsigned lane=0;lane<16;++lane){cpu.vfpu[lane]=basis[lane];store(object+0x110+4*lane,basis[lane]);}
    cpu.vfpu[16]=inverse;
    // Pair comparison left z/w CC lanes intact; both tested lengths were 1.
    // The two subsequent scalar EZ comparisons only replace x/ANY/ALL.
    cpu.vfpu_ctrl[3]=(cpu.vfpu_ctrl[3]&~0x33u)|(length2==0.0f?0x31u:0u);
    cpu.set_fpr_bits(12,0x41200000);cpu.set_fpr_bits(20,0);cpu.fcr31&=~(1u<<23);
    cpu.set_gpr(4,object);cpu.set_gpr(5,0x08af9540);cpu.set_gpr(6,object+0x70);cpu.set_gpr(16,object);
    cpu.set_gpr(17,0xffffffff);cpu.set_gpr(18,object+0x90);cpu.set_gpr(29,sp);cpu.set_gpr(31,0x0891b8dc);cpu.pc=0x0891b654;
}
inline void predict_graphics_view_angle(psprecomp::AllegrexContext &cpu,
                                       std::vector<std::uint8_t> &ram,unsigned object){
    auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
        if(at>ram.size()-4)throw std::runtime_error("Graphics view-angle prediction range");std::memcpy(ram.data()+at,&bits,4);};
    const auto sp=cpu.gpr[29]-48;
    word(sp+40,cpu.gpr[16]);word(sp+44,cpu.gpr[31]);
    // Original helper scales the forward vector by ten and removes its Y
    // component. The actual default has squared horizontal length100 >1,
    // so its next dependency receives atan2f(10,0), not a fabricated angle.
    for(const auto offset:{0u,16u})for(unsigned lane=0;lane<4;++lane)word(sp+offset+4*lane,lane==2?0x41200000:0);
    for(unsigned lane=0;lane<4;++lane){cpu.vfpu[lane]=lane==2?10.0f:0.0f;cpu.vfpu[116+lane]=lane==2?10.0f:0.0f;}
    cpu.vfpu[4]=100.0f;
    cpu.set_fpr_bits(12,0x41200000);cpu.set_fpr_bits(13,0);cpu.fcr31&=~(1u<<23);
    cpu.set_gpr(5,0x3f800000);cpu.set_gpr(6,0x41200000);cpu.set_gpr(16,object);
    cpu.set_gpr(29,sp);cpu.set_gpr(31,0x0891b6c0);cpu.pc=0x08a08bbc;
}
}
