#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b) { if (!b) throw std::runtime_error("thread creation regression"); }
int main() {
    ff4::ThreadServices state;
    psprecomp::Runtime rt;
    state.bind(rt);
    rt.memory().store32(0x08810000,0x00636261); // "abc"
    psprecomp::AllegrexContext cpu{};
    cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x08804000; cpu.gpr[6]=0x20;
    cpu.gpr[7]=0x201; cpu.gpr[8]=0x80000000; cpu.gpr[28]=0x1234;
    auto call=[&] { rt.invoke_import("ThreadManForUser",0x446d8de6,cpu); };
    call(); const auto first=cpu.gpr[2];
    check(!rt.stopped() && first==0x100 && state.threads.size()==1);
    const auto &thread=state.threads.at(first);
    check(thread.stack_size==0x300 && thread.stack_base==0x09effd00);
    check(thread.name=="abc" && thread.gp==0x1234 && thread.priority==0x20);
    call(); check(cpu.gpr[2]!=first && state.threads.size()==2);
    check(state.threads.at(cpu.gpr[2]).stack_base+0x300==thread.stack_base);
    const auto top=state.stack_top;
    cpu.gpr[6]=7; call(); check(cpu.gpr[2]==0x80020193 && state.stack_top==top);
    cpu.gpr[6]=0x20; cpu.gpr[7]=0x100; call(); check(cpu.gpr[2]==0x80020194);
    cpu.gpr[7]=0xffffffff; call(); check(cpu.gpr[2]==0x80020190 && state.stack_top==top);
    cpu.gpr[7]=0x400; cpu.gpr[9]=1; call(); check(rt.stopped() && state.threads.size()==2);
    std::cout << "Dormant thread IDs, stack bounds, validation and unsupported-options checks passed\n";
}
