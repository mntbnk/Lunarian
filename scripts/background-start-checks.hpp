#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include <source_location>
#include <bit>
namespace ff4 {
inline void check_background_start(psprecomp::Runtime &rt,UmdActivationServices &activation,std::uint32_t manager,std::uint32_t size,bool idle=false) {
    auto check=[](bool b,std::source_location where=std::source_location::current()) {
        if (!b) throw std::runtime_error("Native Background startup mismatch at line "+std::to_string(where.line()));
    };
    auto &mem=rt.memory(); auto &threads=activation.threads; const auto initial=rt.cpu();
    check(initial.pc==0x08932b1c && threads.current_id()==0x101 && mem.load32(0x08aca1e8)==0 &&
          rt.has_function(0x08931b10) && rt.has_function(0x08931a14) && rt.has_function(0x08931c84) && rt.has_function(0x08931cd8)==idle);
    if (idle) check(mem.load32(0x08aca4b0)==0x101 && mem.load8(0x08aca4cc)==0 && threads.ready_queue.empty());
    const auto before=inspect_manager(rt,manager,size); const auto flags=mem.load32(manager+20);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:before.blocks) if (block.used) {
        auto &bytes=payloads[block.header+16]; bytes.resize(block.size); mem.copy_out(block.header+16,bytes);
    }
    rt.run(initial.pc,10000);
    const auto heap=inspect_manager(rt,manager,size); const auto root=mem.load32(0x08aca1e8); const auto &cpu=rt.cpu();
    std::cout << "BACKGROUND START STOP: " << rt.stop_reason() << " root=" << std::hex << root
              << " pc=" << cpu.pc << " ra=" << cpu.gpr[31] << " sp=" << cpu.gpr[29]
              << " blocks=" << std::dec << heap.blocks.size() << " used=" << heap.used << '\n';
    check(rt.stop_reason()==(idle?"Unsupported wait scheduling state/idle/interrupts":"No recompiled function registered at 0x08931CD8") &&
          cpu.pc==(idle?0x08a2f820u:0x08931cd8u) && cpu.gpr[31]==(idle?0x089327c8u:0x08932b3cu) &&
          cpu.gpr[29]==initial.gpr[29]-(idle?48u:16u) &&
          mem.load32(cpu.gpr[29]+(idle?32:0))==initial.gpr[31] && ThreadServices::same_context(threads.threads.at(0x101).context,initial));
    if (idle) {
        check(rt.has_function(0x08a28848) && rt.has_function(0x08a2d350) && rt.has_function(0x08a2d2fc) &&
              !rt.has_function(0x08931c90) && !rt.has_function(0x08a28a2c) && cpu.gpr[2]==0x101 &&
              cpu.gpr[4]==1 && cpu.gpr[5]==18 && cpu.gpr[6]==0x101 && cpu.gpr[7]==0x101 &&
              cpu.gpr[16]==0x08aca4b0 && cpu.gpr[17]==0 && mem.load8(0x08aca4cc)==1 &&
              mem.load32(cpu.gpr[29])==root && mem.load32(cpu.gpr[29]+4)==0x08931d40 &&
              mem.load32(cpu.gpr[29]+16)==initial.gpr[16] && mem.load32(cpu.gpr[29]+20)==initial.gpr[17] &&
              mem.load32(cpu.gpr[29]+24)==0x08932b3c && !threads.pending_handoff &&
              threads.current_id()==0x101 && !threads.threads.at(0x101).sleeping &&
              threads.allow_wait_switches && threads.valid_switch_call(rt,cpu) && !threads.best_ready());
    } else check(cpu.gpr[4]==root && cpu.gpr[2]==root);
    std::set<std::uint32_t> created;
    auto allocation=[&](std::uint32_t pointer,std::uint32_t length) {
        check(!payloads.contains(pointer) && created.insert(pointer).second &&
              std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) { return b.used && b.header+16==pointer && b.size==length; }));
    };
    allocation(root,16);
    const auto queue=mem.load32(root),mutex=mem.load32(root+4); allocation(queue,16); allocation(mutex,64);
    const auto descriptor=mem.load32(queue+12); allocation(descriptor,32);
    const auto data=mem.load32(descriptor),bitmap=mem.load32(descriptor+8); allocation(data,144); allocation(bitmap,16);
    check(mem.load8(queue)==0 && mem.load32(queue+4)==0 && mem.load32(queue+8)==data &&
          mem.load32(descriptor+4)==128 && mem.load32(descriptor+12)==16 && mem.load32(descriptor+16)==8 &&
          mem.load32(bitmap)==1 && mem.load32(data)==0 && mem.load8(data+8)==0);
    check(mem.load32(mutex)==2 && mem.load32(mutex+4)==0xffffffff && mem.load32(mutex+8)==0 && mem.load32(mutex+12)==0 &&
          mem.load32(mutex+16)==0x08a703b8 && mem.load32(mutex+20)==mutex+24 && mem.load32(mutex+24)==0 &&
          mem.load32(mutex+28)==0 && mem.load32(mutex+32)==0x300 && mem.load32(mutex+36)==0 && mem.load32(mutex+40)==0x2007);
    check(created.size()==6 && heap.blocks.size()==before.blocks.size()+6 && heap.used==before.used+288 && mem.load32(manager+20)==flags);
    for (const auto &[pointer,bytes]:payloads) {
        std::vector<std::uint8_t> actual(bytes.size()); mem.copy_out(pointer,actual); check(actual==bytes);
    }
    for (unsigned i=idle?18:16;i<=23;++i) check(cpu.gpr[i]==initial.gpr[i]);
    for (auto i:{28u,30u}) check(cpu.gpr[i]==initial.gpr[i]);
    check(cpu.fcr31==initial.fcr31 && cpu.vfpu_ctrl==initial.vfpu_ctrl);
    for (unsigned i=0;i<32;++i) check(cpu.fpr_bits(i)==initial.fpr_bits(i));
    for (unsigned i=0;i<128;++i) check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(initial.vfpu[i]));
    check_startup_objects(rt,manager,size,125,102560);
    std::cout << "Actual Background root, eight-slot single-sentinel pool, unlocked mutex, initializer/getter return and prior heap payload checks passed\n";
    if (idle) std::cout << "Actual empty-queue cleanup/lookup, released mutex and sleep request stopped at unsupported no-ready-thread scheduling boundary\n";
}
}
