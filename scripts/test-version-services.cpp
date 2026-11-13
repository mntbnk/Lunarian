#include "version-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool result) { if (!result) throw std::runtime_error("version service regression"); }
int main() {
    ff4::VersionServices state, other;
    psprecomp::Runtime runtime, isolated;
    state.bind(runtime); other.bind(isolated);
    check(!state.sdk && !state.compiler);
    psprecomp::AllegrexContext cpu{};
    cpu.gpr[4]=0x06030510; cpu.gpr[2]=0xffffffff; cpu.gpr[16]=0x12345678;
    runtime.invoke_import("SysMemUserForUser",0x1b4217bc,cpu);
    check(!runtime.stopped() && state.sdk==0x06030510 && !state.compiler);
    check(cpu.gpr[2]==0 && cpu.gpr[4]==0x06030510 && cpu.gpr[16]==0x12345678);
    cpu.gpr[4]=0x00030306;
    runtime.invoke_import("SysMemUserForUser",0xf77d77cb,cpu);
    check(state.compiler==0x00030306 && state.sdk==0x06030510);
    check(state.sdk_calls==1 && state.compiler_calls==1 && !other.sdk && !other.compiler);
    cpu.gpr[4]=0x06050001;
    runtime.invoke_import("SysMemUserForUser",0x1b4217bc,cpu);
    check(state.sdk==0x06050001 && state.sdk_calls==2);
    runtime.invoke_import("SysMemUserForUser",0xdeadbeef,cpu);
    check(runtime.stopped()); // unimplemented calls still fail closed
    std::cout << "Version services: state, replacement, isolation and missing-call checks passed\n";
}
