#include "thread-services.hpp"
#include "psprecomp/elf32.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;
    static constexpr unsigned sentinel=0x08800100,stack=0x09e10000;
    explicit Fixture(const char *path){
        auto image=psprecomp::Elf32Image::from_file(path);const auto relocated=image.load_and_relocate(rt.memory());check(!relocated.invalid && !relocated.unsupported,"ELF relocation");
        psprecomp::register_generated_functions(rt);
        rt.register_function(sentinel,[](auto &runtime,auto &){runtime.stop("Tangent fixture returned");},"tangent_fixture_return");
        auto &cpu=rt.cpu();for(unsigned r=1;r<32;++r)cpu.set_gpr(r,0x56780000+r);
        for(unsigned r=0;r<32;++r)cpu.set_fpr_bits(r,0x3f000000+r);
        for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x3e800000u+r);
        cpu.vfpu_ctrl={0xe4,0xe4,0,0x2a};cpu.fcr31=0xe00;cpu.hi=0x2345;cpu.lo=0x6789;cpu.set_gpr(29,stack);cpu.set_gpr(31,sentinel);
    }
};
int main(int argc,char **argv){try{
    if(argc!=2)return 2;
    const float inputs[]{0.0f,-0.0f,0.001f,-0.001f,0.01f,-0.01f,0.1f,-0.1f,0.2f,-0.2f,0.3f,-0.3f,
        std::bit_cast<float>(0x3eb2b8c3u),-std::bit_cast<float>(0x3eb2b8c3u),0.5f,-0.5f,0.6f,-0.6f};
    for(const auto input:inputs){
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();cpu.fpr[12]=input;const auto before=cpu;auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();
        auto word=[&](unsigned address,unsigned bits){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&bits,4);};
        word(Fixture::stack-8,std::bit_cast<unsigned>(input));word(Fixture::stack-4,Fixture::sentinel);
        word(Fixture::stack-48,std::bit_cast<unsigned>(input));word(Fixture::stack-28,0x08a08b80);
        f.rt.run(0x08a08b28,1000);check(f.rt.stopped() && f.rt.stop_reason()=="Tangent fixture returned" && cpu.pc==Fixture::sentinel,"original tangent natural return");
        // Host math is an isolated numerical oracle, never a game replacement.
        const float reference=static_cast<float>(std::tan(static_cast<double>(input)));
        const auto actual_bits=cpu.fpr_bits(0),reference_bits=std::bit_cast<unsigned>(reference);
        const auto distance=actual_bits>reference_bits?actual_bits-reference_bits:reference_bits-actual_bits;
        check(std::isfinite(cpu.fpr[0]) && distance<=2,"original tangent exceeded two-ULP oracle tolerance");
        if(input==0)check(actual_bits==std::bit_cast<unsigned>(input),"signed zero tangent");
        for(unsigned r=1;r<32;++r)if(r<4 || r>9)check(cpu.gpr[r]==before.gpr[r],"tangent preserved GPRs");
        for(unsigned r=20;r<32;++r)check(cpu.fpr_bits(r)==before.fpr_bits(r),"tangent callee-saved FPU");
        check(cpu.hi==before.hi && cpu.lo==before.lo && cpu.fcr31==before.fcr31 && cpu.vfpu==before.vfpu && cpu.vfpu_ctrl==before.vfpu_ctrl &&
            f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"exact tangent frame/RAM/VRAM/VFPU and control preservation");
    }
    {
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();cpu.vfpu[0]=4;cpu.vfpu[1]=-4;cpu.vfpu[2]=2;cpu.vfpu[3]=-2;cpu.vfpu[4]=6.5f;cpu.vfpu[5]=4000;
        auto expected=cpu;expected.pc=0x0891bb90;expected.vfpu[0]=0;expected.vfpu[1]=8;expected.vfpu[2]=0;expected.vfpu[3]=4;expected.vfpu[4]=4006.5f;expected.vfpu[5]=-3993.5f;
        const auto ram=f.rt.memory().bytes(),vram=f.rt.memory().vram_bytes();f.rt.run(0x0891bb88,1000);
        check(f.rt.stop_reason()=="No recompiled function registered at 0x0891BB90" && ff4::ThreadServices::same_context(cpu,expected) &&
            f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"actual quad/pair butterfly AOT lowering exact CPU/RAM/VRAM");
    }
    std::cout<<"Original AOT tangent:18 small-range signed inputs within two ULP of a double-precision oracle, exact frames/preservation; actual quad/pair butterfly code exact CPU/RAM/VRAM passed\n";
    return 0;
}catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}}
