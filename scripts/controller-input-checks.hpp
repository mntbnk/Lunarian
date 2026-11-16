#pragma once
#include "thread-services.hpp"
#include <iostream>
namespace ff4 {
inline void check_native_controller_read(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &entry,
                                         std::vector<std::uint8_t> expected_ram){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("Native controller read mismatch: ")+why+": "+rt.stop_reason());};
    const auto object=entry.gpr[4],sp=entry.gpr[29]-176;
    const auto base=psprecomp::GuestMemory::kPhysicalBase;
    check(entry.pc==0x0891dcfc && entry.gpr[5]==1 && expected_ram.at(object+0x42-base)==1 &&
          expected_ram.at(object+0x52-base)==0 && expected_ram.at(object+2-base)==0 &&
          expected_ram.at(object+3-base)==0,"inspected native read branch");
    auto word=[&](std::uint32_t p,std::uint32_t value){const auto offset=p-base;check(offset<=expected_ram.size()-4,"stack range");std::memcpy(expected_ram.data()+offset,&value,4);};
    for(unsigned i=0;i<8;++i)word(sp+132+i*4,entry.gpr[16+i]);
    word(sp+164,entry.gpr[30]);word(sp+168,entry.gpr[31]);word(sp+128,0x08a6eb88);
    // DDF8 copies the old halfword at object+2 to object+0. Both are zero on
    // this real constructor path; no sample-derived fields have run yet.
    expected_ram.at(object-base)=0;expected_ram.at(object+1-base)=0;
    auto expected=entry;
    expected.set_gpr(4,sp);expected.set_gpr(5,8);expected.set_gpr(6,0x08a6eb88);
    expected.set_gpr(16,object);expected.set_gpr(17,object+2);expected.set_gpr(18,object+8);
    expected.set_gpr(19,0);expected.set_gpr(20,0);expected.set_gpr(21,1);expected.set_gpr(22,0);
    expected.set_gpr(23,object+10);expected.set_gpr(30,object+4);
    expected.set_gpr(29,sp);expected.set_gpr(31,0x0891de10);expected.pc=0x08a2f6d8;
    std::cout<<"CONTROLLER READ STOP: "<<rt.stop_reason()<<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
    check(rt.stop_reason()=="Missing HLE import sceCtrl::sceCtrlReadBufferPositive","unbound blocking read");
    check(ThreadServices::same_context(rt.cpu(),expected),"read request exact CPU");
    check(std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()),"read request exact RAM and untouched sample buffer");
    std::cout<<"Original input update reached blocking positive read: eight samples at stack buffer; exact CPU/RAM passed, no samples supplied\n";
}
}
