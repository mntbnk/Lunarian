#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include <iostream>
namespace ff4 {
inline void check_bgm_start(psprecomp::Runtime &rt,UmdActivationServices &activation,
                            std::uint32_t manager,std::uint32_t size) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Bgm0 entry/lookup checkpoint mismatch"); };
    auto &threads=activation.threads; auto &mem=rt.memory();
    const auto initial=rt.cpu(); const auto &thread=threads.threads.at(0x107);
    check(initial.pc==0x08932eb8 && initial.gpr[4]==4 && initial.gpr[5]!=0 &&
          mem.load32(initial.gpr[5])==0 && threads.current_id()==0x107 &&
          rt.has_function(initial.pc) && rt.has_function(0x08929088) && !rt.has_function(0x0892a78c));
    const auto object=mem.load32(0x08aca068);
    const auto before=inspect_manager(rt,manager,size);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:before.blocks) if (block.used) {
        auto &bytes=payloads[block.header+16]; bytes.resize(block.size); mem.copy_out(block.header+16,bytes);
    }
    check(payloads.contains(object) && payloads.at(object).size()==224 && mem.load32(object)==0);
    std::vector<std::uint8_t> stack(thread.stack_size); mem.copy_out(thread.stack_base,stack);
    const auto sp=initial.gpr[29]-16;
    check(sp>=thread.stack_base && sp+8<=thread.stack_base+thread.stack_size);
    auto stack_word=[&](std::uint32_t address,std::uint32_t value) {
        for (unsigned i=0;i<4;++i) stack.at(address-thread.stack_base+i)=static_cast<std::uint8_t>(value>>(8*i));
    };
    stack_word(sp,initial.gpr[16]); stack_word(sp+4,initial.gpr[31]);
    rt.run(initial.pc,10000);
    auto expected=initial;
    expected.pc=0x0892a78c; expected.gpr[2]=object; expected.gpr[4]=object;
    expected.gpr[5]=0x08aca068; expected.gpr[16]=0; expected.gpr[29]=sp; expected.gpr[31]=0x08932ee4;
    check(rt.stop_reason()=="No recompiled function registered at 0x0892A78C" &&
          ThreadServices::same_context(rt.cpu(),expected) && ThreadServices::same_context(thread.context,initial) &&
          mem.load32(0x08aca068)==object && mem.load32(initial.gpr[5])==0);
    std::vector<std::uint8_t> actual(stack.size()); mem.copy_out(thread.stack_base,actual); check(actual==stack);
    for (const auto &[pointer,bytes]:payloads) {
        actual.resize(bytes.size()); mem.copy_out(pointer,actual); check(actual==bytes);
    }
    check_startup_objects(rt,manager,size,119,102272);
    std::cout << "Actual Bgm0 copied channel argument, object lookup, full CPU/frame and unchanged heap checks passed\n";
}
}
