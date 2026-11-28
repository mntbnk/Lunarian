#include "thread-services.hpp"
#include "psprecomp/elf32.hpp"
#include <cstring>
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;
    static constexpr unsigned sentinel=0x08800100,stack=0x09e10000;
    explicit Fixture(const char *path){
        auto image=psprecomp::Elf32Image::from_file(path);const auto relocated=image.load_and_relocate(rt.memory());
        check(!relocated.invalid && !relocated.unsupported,"fixture ELF relocation");psprecomp::register_generated_functions(rt);
        // Test-only natural return destination; no game/library routine is replaced.
        rt.register_function(sentinel,[](auto &runtime,auto &){runtime.stop("Angle fixture returned");},"angle_fixture_return");
        auto &cpu=rt.cpu();for(unsigned r=1;r<32;++r)cpu.set_gpr(r,0x12340000+r);
        for(unsigned r=0;r<32;++r)cpu.set_fpr_bits(r,0x3f000000+r);
        for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x3e800000u+r);
        cpu.vfpu_ctrl={0xe4,0xe4,0,0x3f};cpu.fcr31=0xe00;cpu.hi=0x3456;cpu.lo=0x789a;cpu.set_gpr(29,stack);cpu.set_gpr(31,sentinel);
    }
    void run(unsigned address){rt.run(address,1000);check(rt.stopped() && rt.stop_reason()=="Angle fixture returned" && rt.cpu().pc==sentinel,"natural generated-code return");}
};
int main(int argc,char **argv){try{
    if(argc!=2)return 2;
    struct Case {unsigned y,x,result;};
    // Exact constants from the original axis/quadrant paths. This library's
    // pi-high constant is40490FDA; do not replace it with host atan2 rounding.
    const Case cases[]{
        {0x41200000,0,0x3fc90fdb},{0xc1200000,0,0xbfc90fdb},
        {0,0x41200000,0},{0x80000000,0x41200000,0x80000000},
        {0,0xc1200000,0x40490fda},{0x80000000,0xc1200000,0xc0490fda},
        {0,0,0},{0x80000000,0,0x80000000},{0,0x80000000,0x40490fda},{0x80000000,0x80000000,0xc0490fda},
        {0x7f800000,0x7f800000,0x3f490fdb},{0x7f800000,0xff800000,0x4016cbe4},
        {0xff800000,0x7f800000,0xbf490fdb},{0xff800000,0xff800000,0xc016cbe4}};
    for(const auto test:cases){
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();cpu.set_fpr_bits(12,test.y);cpu.set_fpr_bits(13,test.x);
        const auto before=cpu;auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();
        auto word=[&](unsigned address,unsigned bits){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&bits,4);};
        word(Fixture::stack-32,test.x);word(Fixture::stack-28,test.y);word(Fixture::stack-16,before.gpr[16]);word(Fixture::stack-12,Fixture::sentinel);
        f.run(0x08a0966c);
        if(cpu.fpr_bits(0)!=test.result){std::cerr<<std::hex<<"atan2 y="<<test.y<<" x="<<test.x<<" got="<<cpu.fpr_bits(0)<<" expected="<<test.result<<"\n";throw std::runtime_error("axis/quadrant result");}
        check(cpu.gpr[29]==before.gpr[29] && cpu.gpr[31]==before.gpr[31] && cpu.hi==before.hi && cpu.lo==before.lo && cpu.fcr31==before.fcr31,"core stack/return/HI/LO/FCSR preservation");
        for(unsigned r=1;r<32;++r)if(r<4 || r>10)check(cpu.gpr[r]==before.gpr[r],"core registers outside volatile argument/temp set");
        for(unsigned r=20;r<32;++r)check(cpu.fpr_bits(r)==before.fpr_bits(r),"core callee-saved FPU");
        check(cpu.vfpu==before.vfpu && cpu.vfpu_ctrl==before.vfpu_ctrl && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"core exact frame and RAM/VRAM/VFPU preservation");
    }
    const unsigned classify[]{0,0x80000000,0x3f800000,0xbf800000,0x00000001,0x7f800000,0xff800000,0x7fc12345,0xffc12345,0x7f800001};
    for(const auto bits:classify){
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();cpu.set_fpr_bits(12,bits);auto expected=cpu;
        expected.set_gpr(4,bits&0x7fffffff);expected.set_gpr(5,0x7f800000);expected.set_gpr(2,(bits&0x7fffffff)>0x7f800000?1:0);expected.pc=Fixture::sentinel;
        const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();f.run(0x08a0c320);
        check(ff4::ThreadServices::same_context(cpu,expected) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"real classifier exact CPU/RAM/VRAM including NaN payloads");
    }
    std::cout<<"Original AOT angle library:14 signed-axis/zero/infinity-quadrant cases and10 NaN-classifier bit patterns passed; exact frames, preservation and natural returns; no host math substitution\n";
    return 0;
}catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}}
