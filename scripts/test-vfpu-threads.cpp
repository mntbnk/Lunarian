#include "thread-services.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
#include <stdexcept>
namespace psprecomp { void register_generated_functions(Runtime &); }
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    ff4::ThreadServices threads; psprecomp::Runtime rt;
    threads.allow_user_workers=true; threads.allow_vfpu_threads=true;
    threads.bind(rt); threads.bind_start(rt);
    auto image=psprecomp::Elf32Image::from_file(argv[1]);
    const auto reloc=image.load_and_relocate(rt.memory());
    check(!reloc.invalid && !reloc.unsupported,"synthetic load");
    psprecomp::register_generated_functions(rt);
    auto &cpu=rt.cpu(); rt.memory().store32(0x08810000,0x00746676);
    auto create=[&](std::uint32_t attributes,std::uint32_t options=0) {
        cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x08804000; cpu.gpr[6]=0x20;
        cpu.gpr[7]=0x1000; cpu.gpr[8]=attributes; cpu.gpr[9]=options;
        rt.invoke_import("ThreadManForUser",0x446d8de6,cpu); return cpu.gpr[2];
    };
    auto start=[&](std::uint32_t id) {
        cpu.gpr[4]=id; cpu.gpr[5]=0; cpu.gpr[6]=0;
        rt.invoke_import("ThreadManForUser",0xf475845d,cpu);
    };
    check(create(0x80000000)==0x100,"bootstrap create"); start(0x100);
    check(threads.activate_bootstrap(0x100),"bootstrap activate"); cpu=threads.threads.at(0x100).context;
    for (unsigned i=0;i<128;++i) cpu.vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
    for (unsigned i=0;i<16;++i) cpu.vfpu_ctrl[i]=0xabcd0000+i;
    check(create(0x4000)==0x101,"VFPU thread create"); const auto parent=cpu; start(0x101);
    const auto &child=threads.threads.at(0x101); const auto &ctx=child.context;
    check(!rt.stopped() && child.ready && !child.running && child.attributes==0x4000 &&
          threads.ready_queue==std::deque<std::uint32_t>{0x101},"VFPU equal-priority readiness");
    const std::array<std::uint32_t,16> controls{0xe4,0xe4,0,0x3f,0,0,0,0x7772ceab,
        0x3f800001,0x3f800002,0x3f800004,0x3f800008,0x3f800000,0x3f800000,0x3f800000,0x3f800000};
    check(ctx.vfpu_ctrl==controls && ctx.fcr31==0xe00,"VFPU control profile");
    for (unsigned i=0;i<128;++i) {
        check(std::bit_cast<std::uint32_t>(ctx.vfpu[i])==0x7f800001,"new lane poison");
        check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(parent.vfpu[i]),"parent lanes changed");
    }
    check(cpu.vfpu_ctrl==parent.vfpu_ctrl && ctx.gpr[29]==ctx.gpr[26]-64 &&
          rt.memory().load32(ctx.gpr[26]+0xc0)==0x101,"parent controls and child TLS/frame");
    cpu=ctx;
    for (unsigned i=0;i<4;++i) { cpu.vfpu[i]=static_cast<float>(i+1); cpu.vfpu[16+i]=static_cast<float>(10*(i+1)); }
    rt.register_function(cpu.gpr[31],[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &){rt.stop("Synthetic VFPU return");},"vfpu_fixture_return");
    rt.run(0x08804000,100);
    check(rt.stop_reason()=="Synthetic VFPU return","generated VFPU execution stopped");
    for (unsigned i=0;i<4;++i) {
        check(cpu.vfpu[32+i]==static_cast<float>(11*(i+1)),"generated nonuniform vector add/neutral prefixes");
        check(cpu.vfpu[48+i]==0 && cpu.vfpu[64+i]==(i==0?1.f:0.f),"generated vector zero/identity");
    }
    check(cpu.vfpu[113]==255.f && cpu.vfpu_ctrl[0]==0xe4 && cpu.vfpu_ctrl[1]==0xe4 && cpu.vfpu_ctrl[2]==0,"generated immediate/prefix state");
    const auto before=cpu; rt.run(0x08804020,10);
    check(rt.stop_reason().find("not lowered yet")!=std::string::npos && cpu.pc==0x08804020 &&
          cpu.vfpu_ctrl==before.vfpu_ctrl,"unsupported VFPU did not stop explicitly");
    for (unsigned i=0;i<128;++i)
        check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(before.vfpu[i]),"unsupported VFPU changed lanes");
    std::cout << "VFPU thread control profile, independent lanes, generated vector arithmetic/init/immediate and unsupported-opcode stop tests passed\n";
}
