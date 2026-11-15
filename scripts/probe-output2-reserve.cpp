#include "output2-channel.hpp"
#include "manager-checks.hpp"
#include "psprecomp/elf32.hpp"
#include "thread-services.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char **argv){try{
    check(argc==3,"usage: probe-output2-reserve elf private-checked-boot-ram");psprecomp::Runtime rt;
    const auto image=psprecomp::Elf32Image::from_file(argv[1]);const auto reloc=image.load_and_relocate(rt.memory());check(!reloc.invalid&&!reloc.unsupported,"ELF relocation failed");
    std::ifstream input(argv[2],std::ios::binary);check(bool(input),"Checked boot RAM missing");const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    check(bytes.size()==rt.memory().size(),"Unexpected boot RAM size");rt.memory().copy_in(psprecomp::GuestMemory::kPhysicalBase,bytes);
    const auto heap=rt.memory().load32(0x08aca1d8),size=rt.memory().load32(heap+4);const auto partition=ff4::inspect_manager(rt,heap,size);
    check(partition.blocks.size()==101&&partition.used==57872,"Unreviewed boot heap context");
    const auto manager=rt.memory().load32(0x08aca178);
    check(std::any_of(partition.blocks.begin(),partition.blocks.end(),[&](const auto &b){return b.used&&b.header+16==manager&&b.size==0x8bf0;}),"Manager not allocated by boot");
    check(rt.memory().load32(manager)==512&&rt.memory().load32(manager+4)==2048,"Unexpected actual manager configuration");
    psprecomp::register_generated_functions(rt);auto &cpu=rt.cpu();const auto module=image.find_module_info(rt.memory());check(bool(module),"Module info missing");
    cpu.set_gpr(4,manager);cpu.set_gpr(16,0x12340010);cpu.set_gpr(28,module->gp);cpu.set_gpr(29,0x09fff000);cpu.set_gpr(31,0x09ffe200);
    const auto initial=cpu;auto expected=rt.memory().bytes();const auto counter=rt.memory().load32(0x08aca17c);constexpr unsigned frame=0x09ffeff0;
    auto put=[&](unsigned address,unsigned value){for(unsigned i=0;i<4;++i)expected[address-psprecomp::GuestMemory::kPhysicalBase+i]=(value>>(8*i))&255;};
    put(frame,initial.gpr[16]);put(frame+4,initial.gpr[31]);put(0x08aca17c,counter+1);
    ff4::Output2Channel channel(rt.memory());rt.run(0x0892c4ec,1000);
    check(rt.stop_reason()=="Missing HLE import sceAudio::0x01562BA3"&&cpu.pc==0x08a2f530&&cpu.gpr[4]==512&&cpu.gpr[31]==0x0892c514,"Native reserve request differs");
    check(rt.memory().bytes()==expected&&!channel.view().reserved,"Unbound reserve published channel or extra RAM writes");const auto boundary=cpu;
    unsigned calls=0;rt.register_hle("sceAudio",0x01562ba3,[&](auto &,auto &ctx){++calls;ctx.set_gpr(2,channel.reserve(ctx.gpr[4]));});
    rt.run(cpu.pc,1000);
    auto after=boundary;after.set_gpr(2,0);after.set_gpr(4,20);after.set_gpr(5,512);after.set_gpr(31,0x0892c520);after.pc=0x08a1e944;
    check(calls==1&&channel.view().reserved&&channel.view().queued==0&&!channel.view().wait,"Actual reservation not committed correctly");
    check(rt.stop_reason()=="No recompiled function registered at 0x08A1E944"&&ff4::ThreadServices::same_context(cpu,after)&&rt.memory().bytes()==expected,"Native continuation changed extra state or bypassed missing SDK");
    std::cout<<"Native Output2 reserve prefix passed: actual boot manager, one real 512-frame reservation, exact CPU/RAM and explicit stop at SDK initialization 08A1E944\n";
    std::cout<<"Initializer did not return or set ready state; no output provider, scheduling, audio device or normal boot success claimed\n";
}catch(const std::exception &e){std::cerr<<"OUTPUT2 RESERVE FAILURE: "<<e.what()<<'\n';return 1;}}
