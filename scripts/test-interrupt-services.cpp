#include "interrupt-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b) { if (!b) throw std::runtime_error("interrupt state regression"); }
int main() {
    ff4::InterruptServices state,other;
    psprecomp::Runtime rt,isolated; state.bind(rt); other.bind(isolated);
    psprecomp::AllegrexContext cpu{};
    auto suspend=[&]{rt.invoke_import("Kernel_Library",0x092968f4,cpu); return cpu.gpr[2];};
    auto resume=[&](auto flag){cpu.gpr[4]=flag; rt.invoke_import("Kernel_Library",0x5f10d406,cpu);};
    auto outer=suspend(); check(outer==1 && !state.enabled);
    auto inner=suspend(); check(inner==0 && !state.enabled && other.enabled);
    cpu.gpr[2]=0x1234; resume(inner); check(!state.enabled && cpu.gpr[2]==0x1234);
    resume(outer); check(state.enabled);
    resume(2); check(!state.enabled); resume(3); check(state.enabled);
    check(state.suspends==2 && state.resumes==4 && !rt.stopped());
    std::cout << "CPU interrupt prior-state, nesting, low-bit restore, void return and isolation tests passed\n";
}
