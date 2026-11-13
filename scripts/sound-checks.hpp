#pragma once
#include "manager-checks.hpp"
#include "lwmutex-services.hpp"

namespace ff4 {
inline void check_sound_object(psprecomp::Runtime &rt,const LwMutexServices &mutexes,
                               std::uint32_t manager,std::uint32_t size) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native sound-object checkpoint mismatch"); };
    const auto heap=inspect_manager(rt,manager,size);
    auto &mem=rt.memory();
    std::set<std::uint32_t> owned;
    auto allocation=[&](std::uint32_t pointer,std::uint32_t length) {
        check(owned.insert(pointer).second && std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length==b.size;
        }));
    };
    const auto state=mem.load32(0x08aca174),object=mem.load32(0x08aca178);
    allocation(state,544); allocation(object,0x8bf0);
    const auto buffer=mem.load32(state); allocation(buffer,256);
    check(mem.load32(state+4)==0x407f407f);
    for (unsigned i=8;i<540;++i) check(mem.load8(state+i)==0);
    for (unsigned i=0;i<2;++i) {
        const auto sync=mem.load32(object+0x8bd0+4*i),uid=0x2003+i,name=0x08a700d4+12*i;
        allocation(sync,64);
        check(mem.load32(sync)==2 && mem.load32(sync+4)==0xffffffff && mem.load32(sync+8)==0 &&
              mem.load32(sync+12)==0 && mem.load32(sync+16)==name && mem.load32(sync+20)==sync+24);
        check(mutexes.objects.contains(uid));
        const auto &host=mutexes.objects.at(uid);
        check(host.address==sync+24 && host.attributes==0x300 &&
              host.name==mem.read_c_string(name,128).substr(0,31));
        for (auto offset:{24u,28u,36u,44u,48u,52u}) check(mem.load32(sync+offset)==0);
        check(mem.load32(sync+32)==0x300 && mem.load32(sync+40)==uid);
    }
    check(mem.load32(object)==512 && mem.load32(object+4)==2048 && mem.load32(object+8)==1 &&
          mem.load32(object+16)==2867 && mem.load32(object+24)==0 &&
          mem.load8(object+28)==0 && mem.load8(object+29)==0 &&
          mem.load32(object+0x1a0)==0 && mem.load32(object+0x1a4)==0x10000 &&
          mem.load32(object+0x8bd8)==0x3f333333 && mem.load32(object+0x8be0)==0x3f800000 &&
          mem.load8(object+0x8be4)==0 && mem.load8(object+0x8be5)==0);
    // No stream exists yet, so the real volume setter skips its stream-update calls.
    check(mem.load32(0x08aca0b0)==0 && mem.load32(0x08aca1c8)==32);
    for (unsigned i=0;i<32;++i) {
        const auto record=object+0x430*i,slot=mem.load32(record+0x9e4);
        allocation(slot,80);
        check(mem.load32(slot+12)==i+1 && mem.load32(slot+32)==0x08af1f9c);
        for (auto offset:{0u,4u,8u,16u,20u,36u,44u,48u,56u,60u}) check(mem.load32(slot+offset)==0);
        check(mem.load8(slot+40)==0 && mem.load8(slot+42)==0);
        for (auto offset:{0x5d0u,0x9d4u,0x9d8u,0x9dcu,0x9ecu}) check(mem.load32(record+offset)==0);
        check(mem.load32(record+0x9e0)==0xffffffff && mem.load32(record+0x9e8)==1 &&
              mem.load16(record+0x9f0)==0 && mem.load8(record+0x9f8)==0 &&
              mem.load8(record+0x9f9)==0 && mem.load32(record+0x9fc)==0xffffffff);
        check(mem.load32(object+0xa0+4*i)==0);
        // The separate 32-entry table was zeroed before its sentinel IDs were set.
        for (unsigned j=0;j<8;++j)
            check(mem.load32(object+0x1d0+32*i+4*j)==(j==3?0xffffffffu:0u));
    }
    for (unsigned i=0;i<5;++i)
        check(mem.load32(object+0x1a8+8*i)==0x3f800000 && mem.load32(object+0x1ac+8*i)==0x3f800000);
    check(owned.size()==37 && heap.blocks.size()==58 && heap.used==40800);
    std::cout << "Native sound constructor: 32 distinct slots, buffer, mutexes and volume values remain intact\n";
}

inline void check_sound_subworker_request(psprecomp::Runtime &rt,std::uint32_t manager,std::uint32_t size) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native sound subworker request mismatch"); };
    const auto heap=inspect_manager(rt,manager,size);
    auto &mem=rt.memory(); const auto &cpu=rt.cpu(); const auto sp=cpu.gpr[29];
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length==b.size;
        });
    };
    const auto sync=cpu.gpr[16],subworker=mem.load32(sp+16);
    check(allocated(sync,64) && allocated(subworker,224) && sync!=subworker &&
          cpu.gpr[4]==0x08a6ffcc && cpu.gpr[5]==0x300 && cpu.gpr[6]==0 && cpu.gpr[7]==0);
    // Construction stops inside the kernel call: neither the UID nor object pointer is committed.
    check(mem.load32(sync)==1 && mem.load32(sync+4)==0xffffffff && mem.load32(sync+8)==0 &&
          mem.load32(sync+12)==0 && mem.load32(sync+16)==0x08a6ffcc);
    for (unsigned i=0;i<3;++i) check(mem.load32(0x08aca068+4*i)==0);
    check(mem.load32(sp)==sync && mem.load32(sp+4)==0x08931e80 &&
          mem.load32(sp+20)==0x08928dd8 && mem.load32(sp+48)==0x08928f2c &&
          mem.load32(sp+64+8)==mem.load32(0x08aca178) &&
          mem.load32(sp+64+24)==0x0892c3c8 && mem.load32(sp+96+12)==0x08932de4 &&
          mem.load32(sp+112+8)==0x09fc3ec0);
    std::cout << "Native partial subworker allocation, kernel-mutex request, uncommitted globals and live call-chain checks passed\n";
}
}
