#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include <iostream>
namespace ff4 {
inline void check_bgm_start(psprecomp::Runtime &rt,UmdActivationServices &activation,
                            std::uint32_t manager,std::uint32_t size,bool process=false,bool idle=false,unsigned channel=0) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Bgm entry/processing checkpoint mismatch"); };
    auto &threads=activation.threads; auto &mem=rt.memory();
    check(channel<=1 && (channel==0 || (process && idle)));
    const auto uid=0x107+channel,row=0x08aca3b0+32*channel,slot=0x08aca068+4*channel;
    const auto initial=rt.cpu(); const auto &thread=threads.threads.at(uid);
    check(initial.pc==0x08932eb8 && initial.gpr[4]==4 && initial.gpr[5]!=0 &&
          mem.load32(initial.gpr[5])==channel && threads.current_id()==uid &&
          rt.has_function(initial.pc) && rt.has_function(0x08929088) && rt.has_function(0x0892a78c)==process);
    const auto object=mem.load32(slot);
    const auto before=inspect_manager(rt,manager,size);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:before.blocks) if (block.used) {
        auto &bytes=payloads[block.header+16]; bytes.resize(block.size); mem.copy_out(block.header+16,bytes);
    }
    check(payloads.contains(object) && payloads.at(object).size()==224 && mem.load32(object)==channel);
    std::vector<std::uint8_t> stack(thread.stack_size); mem.copy_out(thread.stack_base,stack);
    const auto sp=initial.gpr[29]-16;
    check(sp>=thread.stack_base && sp+8<=thread.stack_base+thread.stack_size);
    auto stack_word=[&](std::uint32_t address,std::uint32_t value) {
        for (unsigned i=0;i<4;++i) stack.at(address-thread.stack_base+i)=static_cast<std::uint8_t>(value>>(8*i));
    };
    stack_word(sp,initial.gpr[16]); stack_word(sp+4,initial.gpr[31]);
    if (process) {
        check(rt.has_function(0x08929e1c)==idle && mem.load16(0x08aca074)==0 &&
              mem.load16(0x08aca076)==0 && mem.load32(0x08aca078)==0x08929e1c &&
              mem.load8(object+196)==0 && mem.load32(object+36)==0);
        const auto frame=sp-48;
        check(frame>=thread.stack_base+32);
        stack_word(frame,channel);
        for (unsigned i=17;i<=23;++i) stack_word(frame+4*(i-16),initial.gpr[i]);
        stack_word(frame+32,0x08932ee4);
        stack_word(frame-16,0x0892a910);
        stack_word(frame-32,0); stack_word(frame-28,0x08932018);
        if (idle) {
            check(mem.load32(object+32)==0 && mem.load32(row)==uid && mem.load8(row+28)==0);
            stack_word(frame-16,channel); stack_word(frame-12,0x0892a960);
            stack_word(frame-32,object); stack_word(frame-28,0x08929e70);
            stack_word(frame-48,object); stack_word(frame-44,0x08932018);
        }
    }
    rt.run(initial.pc,10000);
    auto expected=initial;
    expected.pc=0x0892a78c; expected.gpr[2]=object; expected.gpr[4]=object;
    expected.gpr[5]=0x08aca068; expected.gpr[16]=channel; expected.gpr[29]=sp; expected.gpr[31]=0x08932ee4;
    if (process) {
        expected.pc=0x08929e1c; expected.gpr[2]=0; expected.gpr[5]=0x08929e1c;
        expected.gpr[6]=mem.load32(object+4); expected.gpr[7]=0x08aca270;
        expected.gpr[17]=1; expected.gpr[18]=6+channel; expected.gpr[19]=object;
        expected.gpr[20]=1; expected.gpr[21]=object; expected.gpr[22]=0;
        expected.gpr[29]=sp-48; expected.gpr[31]=0x0892a960;
    }
    if (idle) {
        expected.pc=0x089327c8; expected.gpr[4]=1; expected.gpr[5]=10+channel;
        expected.gpr[6]=uid; expected.gpr[7]=uid; expected.gpr[16]=row;
        expected.gpr[29]=sp-80; expected.gpr[31]=0x089327c8;
        check(threads.pending_handoff && threads.pending_handoff->from==uid && threads.pending_handoff->to==(channel?0x101u:0x108u) &&
              threads.pending_handoff->wait==ThreadServices::WaitKind::sleep && threads.pending_handoff->resource==0 &&
              threads.pending_handoff->deadline==0 && mem.load8(row+28)==1);
    }
    check(rt.stop_reason()==(idle?"Thread wait switch pending":(process?"No recompiled function registered at 0x08929E1C":"No recompiled function registered at 0x0892A78C")) &&
          ThreadServices::same_context(rt.cpu(),expected) && ThreadServices::same_context(thread.context,idle?expected:initial) &&
          mem.load32(slot)==object && mem.load32(initial.gpr[5])==channel);
    std::vector<std::uint8_t> actual(stack.size()); mem.copy_out(thread.stack_base,actual); check(actual==stack);
    for (const auto &[pointer,bytes]:payloads) {
        actual.resize(bytes.size()); mem.copy_out(pointer,actual); check(actual==bytes);
    }
    check_startup_objects(rt,manager,size,119,102272);
    std::cout << (idle?(channel?"Actual Bgm1 channel-one processing/idle sleep, full CPU/stack and unchanged heap checks passed\n":"Actual Bgm0 idle handler, mutex release, own sleep row, full CPU/stack and unchanged heap checks passed\n"):
                 (process?"Actual Bgm0 empty-work processing, mutex pairs, indirect idle target, full CPU/stack and unchanged heap checks passed\n":
                          "Actual Bgm0 copied channel argument, object lookup, full CPU/frame and unchanged heap checks passed\n"));
}
}
