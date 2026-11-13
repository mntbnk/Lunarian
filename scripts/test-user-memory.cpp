#include "user-memory.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b) { if (!b) throw std::runtime_error("user allocator regression"); }
int main() {
    ff4::UserMemory memory{0x08804000,0x0a000000};
    check(memory.reserve(0x08804000,0x30a000,"ELF"));
    check(memory.reserve(0x09fe0000,0x20000,"root"));
    auto stack=memory.allocate(0xa000,256,true,"child");
    auto heap=memory.allocate(0x1400000,0x1000,false,"heap");
    check(stack==0x09fd6000 && heap && *heap+0x1400000<=*stack);
    auto count=memory.blocks.size();
    check(!memory.reserve(*stack-0x100,0x200,"overlap"));
    check(!memory.allocate(0xffffffff,0x1000,false,"overflow"));
    check(!memory.allocate(0x100,3,false,"bad alignment"));
    check(!memory.allocate(0,256,false,"zero"));
    check(memory.blocks.size()==count);
    check(memory.release(*heap));
    check(memory.allocate(0x1400000,0x1000,false,"reuse")==heap);
    ff4::UserMemory small{0x1000,0x2000};
    check(small.reserve(0x1400,0x400,"middle"));
    check(small.allocate(0x400,256,false,"low")==0x1000);
    check(small.allocate(0x800,256,true,"high")==0x1800);
    check(!small.allocate(1,256,false,"full"));
    ff4::UserMemory guest{0x08820000,0x08830000};
    ff4::PartitionServices service{guest};
    psprecomp::Runtime rt; service.bind(rt);
    rt.memory().store32(0x08810000,0x00747374);
    psprecomp::AllegrexContext cpu{};
    cpu.gpr[4]=2; cpu.gpr[5]=0x08810000; cpu.gpr[6]=3;
    cpu.gpr[7]=0x1001; cpu.gpr[8]=0x1000;
    rt.invoke_import("SysMemUserForUser",0x237dbd4f,cpu);
    check(!rt.stopped() && service.handles.size()==1);
    cpu.gpr[4]=cpu.gpr[2];
    rt.invoke_import("SysMemUserForUser",0x9d9a5ba1,cpu);
    check(cpu.gpr[2]==0x08820000 && guest.blocks.at(cpu.gpr[2]).size==0x1100);
    cpu.gpr[4]=0xdeadbeef;
    rt.invoke_import("SysMemUserForUser",0x9d9a5ba1,cpu);
    check(rt.stopped());
    std::cout << "Shared allocator: collision, overflow, alignment, exhaustion, reuse and handle tests passed\n";
}
