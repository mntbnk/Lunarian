#pragma once
#include "controller-config-checks.hpp"
#include <cstring>
namespace ff4 {
// Prediction only: original guest bodies perform all writes at runtime.
inline void predict_graphics_projection_input(psprecomp::AllegrexContext &cpu,
                                              std::vector<std::uint8_t> &ram,unsigned object){
    auto require=[](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics projection input: ")+why);};
    auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
    auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"write range");std::memcpy(ram.data()+at,&bits,4);};
    const auto value=[](unsigned bits){return std::bit_cast<float>(bits);};
    require(cpu.pc==0x0891b8dc && cpu.gpr[16]==object && cpu.gpr[17]==0xffffffff && cpu.fpr_bits(20)==0 &&
        load(0x08af3a80)==0 && load(0x08af3a84)==0,"actual returned camera and first global initialization");
    ram.at(object+0x200-psprecomp::GuestMemory::kPhysicalBase)=0;ram.at(object+0x270-psprecomp::GuestMemory::kPhysicalBase)=0;
    word(0x08af3a80,1);const unsigned scale[4]{0x3f47ae14,0x3f47ae14,0x400ccccd,0};
    for(unsigned lane=0;lane<4;++lane)word(0x08af3a90+4*lane,scale[lane]);
    // Re-orthogonalizing the actual diagonal view gives the same axes, while
    // its homogeneous translation is retained. Check the independent input.
    const float view[16]{-1,0,0,0,0,1,0,0,0,0,-1,0,0,0,-10,1};
    for(unsigned lane=0;lane<16;++lane)require(load(object+0x90+4*lane)==std::bit_cast<unsigned>(view[lane]),"original view columns");
    word(0x08af3a84,1);
    const unsigned transform_bits[16]{0x3f441b76,0xbefc1c61,0xbed38bce,0,0,0x3f248db0,0xbf441b76,0,
        0x3f248db0,0x3f163a19,0x3efc1c61,0,0,0,0,0x3f800000};
    float transform[16]{};for(unsigned lane=0;lane<16;++lane){transform[lane]=value(transform_bits[lane]);word(0x08af3aa0+4*lane,transform_bits[lane]);}
    // Product of the stored transform and the camera view. The instruction
    // selects the transposed source register view, cancelling its dot-product
    // row/column reversal. Each
    // column is a transformed homogeneous vector; round each float addition.
    float product[16]{};
    for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row){
        float dot=0;for(unsigned component=0;component<4;++component)dot+=transform[4*component+row]*view[4*column+component];
        product[4*column+row]=dot;
    }
    for(unsigned lane=0;lane<16;++lane){
        cpu.vfpu[lane]=product[lane];cpu.vfpu[16+lane]=transform[lane];cpu.vfpu[32+lane]=view[lane];
        word(object+0x1b0+4*lane,std::bit_cast<unsigned>(product[lane]));
    }
    // A2 was reassigned to the global scale record before this quad load.
    for(unsigned lane=0;lane<4;++lane){cpu.vfpu[lane]=value(scale[lane]);word(object+0x1e0+4*lane,scale[lane]);}
    require(load(object+0x158)==0x42200000,"default40-degree field of view");
    const float half_degrees=40.0f*0.5f;
    const float half_times_pi=half_degrees*value(0x40490fdb);
    const float radians=half_times_pi*value(0x3bb60b61);
    cpu.set_fpr_bits(12,std::bit_cast<unsigned>(radians));cpu.set_fpr_bits(13,0x3bb60b61);cpu.set_fpr_bits(14,0x40490fdb);
    for(const auto [reg,bits]:{std::pair{2u,0x3f47ae14u},{4u,0x3bb60b61u},{5u,0x3f441b76u},{6u,0x08af3a90u},
        {7u,object+0x1b0},{8u,0x08af0000u},{9u,0x08af0000u},{10u,0x08af3aa0u},{11u,1u},{31u,0x0891baccu}})cpu.set_gpr(reg,bits);
    cpu.pc=0x08a08b28;
}
}
