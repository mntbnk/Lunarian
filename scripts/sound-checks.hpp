#pragma once
#include "manager-checks.hpp"
#include "lwmutex-services.hpp"
#include "kernel-mutex-services.hpp"
#include "thread-services.hpp"

namespace ff4 {
inline void check_sound_object(psprecomp::Runtime &rt,const LwMutexServices &mutexes,
                               std::uint32_t manager,std::uint32_t size,bool thread_args=false,bool wakeups=false) {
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
    check(mem.load32(object)==512 && mem.load32(object+4)==2048 && mem.load32(object+8)==(wakeups?2u:1u) &&
          mem.load32(object+16)==2867 && mem.load32(object+24)==0 &&
          mem.load8(object+28)==0 && mem.load8(object+29)==0 &&
          mem.load32(object+0x1a0)==0 && mem.load32(object+0x1a4)==0x10000 &&
          mem.load32(object+0x8bd8)==0x3f333333 && mem.load32(object+0x8be0)==0x3f800000 &&
          mem.load8(object+0x8be4)==0 && mem.load8(object+0x8be5)==0);
    // No stream exists yet, so the real volume setter skips its stream-update calls.
    check(mem.load32(0x08aca0b0)==0 && mem.load32(0x08aca1c8)==(thread_args?33u:32u));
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
    check(owned.size()==37 && heap.blocks.size()==(thread_args?101u:58u) && heap.used==(thread_args?57872u:40800u));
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

inline void check_sound_subworker_constructed(psprecomp::Runtime &rt,const ThreadServices &threads,
    const KernelMutexServices &mutexes,std::uint32_t manager,std::uint32_t size,bool started=false,bool wakeups=false,bool bgm_start=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native kernel mutex/subworker checkpoint mismatch"); };
    auto &mem=rt.memory(); const auto &cpu=rt.cpu(); const auto sp=cpu.gpr[29];
    const auto heap=inspect_manager(rt,manager,size);
    auto allocated=[&](std::uint32_t pointer,std::uint32_t length) {
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
            return b.used && pointer==b.header+16 && length==b.size;
        });
    };
    const auto count=started?2u:1u;
    check(mutexes.objects.size()==count && mutexes.creates==count && mutexes.locks==count &&
          mutexes.unlocks==count && mutexes.next_id==0x5000+count);
    for (unsigned index=0;index<count;++index) {
        const auto subworker=mem.load32(0x08aca068+4*index),uid=0x5000+index;
        check(allocated(subworker,224)); const auto sync=mem.load32(subworker+4); check(allocated(sync,64));
        check(mem.load32(sync)==1 && mem.load32(sync+4)==uid && mem.load32(sync+8)==0 &&
              mem.load32(sync+12)==0 && mem.load32(sync+16)==0x08a6ffcc);
        check(mutexes.objects.contains(uid));
        const auto &mutex=mutexes.objects.at(uid);
        check(mutex.name==mem.read_c_string(0x08a6ffcc,128).substr(0,31) && mutex.attributes==0x300 &&
              mutex.initial==0 && mutex.count==0 && mutex.owner==0xffffffff);
        check(mem.load32(subworker)==index && mem.load32(subworker+8)==0 && mem.load32(subworker+12)==0 &&
              mem.load32(subworker+32)==0 && mem.load32(subworker+36)==0);
        for (unsigned i=0;i<10;++i)
            check(mem.load8(subworker+20+i)==((i==6 || i==9)?1u:0u));
        for (unsigned i=44;i<172;++i) check(mem.load8(subworker+i)==0);
        for (auto offset:{172u,176u,180u}) check(mem.load32(subworker+offset)==0xffffffff);
        for (unsigned i=196;i<202;++i) check(mem.load8(subworker+i)==(i==198?1u:0u));
        for (unsigned i=204;i<224;++i) check(mem.load8(subworker+i)==0);
    }
    check(mem.load32(0x08aca070)==0);
    if (started) {
        // The parent argument slot belonged to a returned frame and is reused
        // by later initialization. Only the children's owned copies stay live.
        const auto sound_sp=threads.threads.at(0x106).delay_until?threads.threads.at(0x106).context.gpr[29]:sp;
        check(threads.argument_starts==2 && threads.argument_bytes==8 &&
              mem.load32(sound_sp+(wakeups?24:72))==0x09fc3ec0);
        for (unsigned i=0;i<2;++i) {
            const auto id=0x107+i; const auto &child=threads.threads.at(id); const auto &ctx=child.context;
            const auto k0=child.stack_base+child.stack_size-256;
            check(child.name=="MyThread-Sound-Bgm"+std::to_string(i) && child.entry==0x08932eb8 && child.priority==0x21 &&
                  child.attributes==0 && child.stack_base==0x09fb4000-0x8000*i && child.stack_size==0x8000 &&
                  child.gp==threads.threads.at(0x106).gp && child.ready && !child.running && !child.sleeping &&
                  !child.waiting_semaphore && rt.has_function(child.entry)==bgm_start && ctx.pc==child.entry &&
                  ctx.gpr[4]==4 && ctx.gpr[5]==k0-16 && mem.load32(ctx.gpr[5])==i && ctx.gpr[26]==k0 &&
                  ctx.gpr[28]==child.gp && ctx.gpr[29]==k0-80 && ctx.gpr[30]==ctx.gpr[29] &&
                  ctx.gpr[31]==ctx.gpr[29] && ctx.fcr31==0xe00 && rt.has_function(ctx.gpr[31]) &&
                  mem.load32(ctx.gpr[31])==0x0000000c && mem.load32(child.stack_base)==id &&
                  mem.load32(k0+0xc0)==id && mem.load32(k0+0xc8)==child.stack_base &&
                  mem.load32(0x08aca3b0+32*i)==id);
            for (unsigned j=4;j<16;++j) check(mem.load8(ctx.gpr[5]+j)==0xff);
        }
        check(mem.load32(0x08aca068)!=mem.load32(0x08aca06c));
        std::cout << "Native Bgm0/Bgm1 start commits, independent argument copies and unexecuted ready contexts checks passed\n";
        return;
    }
    check(mem.load32(0x08aca06c)==0 && threads.argument_starts==0 && threads.argument_bytes==0);
    check(cpu.gpr[4]==0x107 && cpu.gpr[5]==4 && cpu.gpr[6]==sp+32 && mem.load32(cpu.gpr[6])==0 &&
          cpu.gpr[2]==0x107 && cpu.gpr[16]==4 && cpu.gpr[17]==sp+32 && cpu.gpr[18]==0x107 &&
          mem.load32(0x08aca3b0)==0xffffffff);
    const auto &child=threads.threads.at(0x107);
    const auto k0=child.stack_base+child.stack_size-0x100;
    check(child.name=="MyThread-Sound-Bgm0" && child.entry==0x08932eb8 && child.priority==0x21 &&
          child.attributes==0 && child.stack_base==0x09fb4000 && child.stack_size==0x8000 &&
          child.gp==threads.threads.at(0x106).gp && !child.ready && !child.running &&
          !child.sleeping && !child.waiting_semaphore && !rt.has_function(child.entry) &&
          ThreadServices::same_context(child.context,psprecomp::AllegrexContext{}));
    check(mem.load32(child.stack_base)==0x107 && mem.load32(child.stack_base+4)==0xffffffff &&
          mem.load32(k0+0xc0)==0x107 && mem.load32(k0+0xc8)==child.stack_base);
    check(mem.load32(sp+20)==0x08928f5c && mem.load32(sp+40)==mem.load32(0x08aca178) &&
          mem.load32(sp+56)==0x0892c3c8 && mem.load32(sp+76)==0x08932de4 &&
          mem.load32(sp+88)==0x09fc3ec0);
    std::cout << "Native kernel mutex acquire/release, completed subworker, dormant thread and four-byte start-request checks passed\n";
}
}
