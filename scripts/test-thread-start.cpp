#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b) { if (!b) throw std::runtime_error("thread start regression"); }
int main() {
    ff4::ThreadServices state;
    psprecomp::Runtime rt;
    state.bind(rt); state.bind_start(rt);
    rt.memory().store32(0x08810000,0x00636261);
    psprecomp::AllegrexContext parent{};
    parent.pc=0x08805000; parent.gpr[29]=0x09ff0000;
    parent.gpr[4]=0x08810000; parent.gpr[5]=0x08804000;
    parent.gpr[6]=0x20; parent.gpr[7]=0xa000; parent.gpr[8]=0x80000000;
    parent.gpr[28]=0x1234;
    rt.invoke_import("ThreadManForUser",0x446d8de6,parent);
    parent.gpr[4]=parent.gpr[2]; parent.gpr[5]=0; parent.gpr[6]=0;
    rt.invoke_import("ThreadManForUser",0xf475845d,parent);
    check(!rt.stopped() && state.ready_id==0x100 && parent.gpr[2]==0);
    check(parent.pc==0x08805000 && parent.gpr[29]==0x09ff0000);
    const auto &t=state.threads.at(0x100); const auto &c=t.context;
    check(t.ready && c.pc==t.entry && c.gpr[28]==0x1234);
    check(c.gpr[26]==0x09efff00 && c.gpr[29]==0x09effec0 && c.gpr[30]==c.gpr[29]);
    check(c.gpr[31]==c.gpr[29] && c.gpr[4]==0 && c.gpr[5]==0);
    check(rt.memory().load32(c.gpr[26]+0xc0)==0x100);
    check(rt.memory().load32(c.gpr[26]+0xc8)==t.stack_base);
    check(rt.memory().load32(t.stack_base+4)==0xffffffff);
    rt.invoke_import("ThreadManForUser",0xf475845d,parent);
    check(parent.gpr[2]==0x800201a4 && state.ready_id==0x100);
    std::cout << "Thread start context, stack metadata, parent preservation and repeat-start checks passed\n";
}
