#include "thread-services.hpp"
#include "psprecomp/elf32.hpp"
#include <cstring>
#include <iostream>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;static constexpr unsigned sentinel=0x08800100,object=0x09d00000;
    explicit Fixture(const char *path){
        auto image=psprecomp::Elf32Image::from_file(path);const auto relocated=image.load_and_relocate(rt.memory());check(!relocated.invalid && !relocated.unsupported,"fixture ELF relocation");
        psprecomp::register_generated_functions(rt);rt.register_function(sentinel,[](auto &runtime,auto &){runtime.stop("Matrix fixture returned");},"matrix_fixture_return");
        auto &cpu=rt.cpu();for(unsigned r=1;r<32;++r)cpu.set_gpr(r,0x45670000+r);
        for(unsigned r=0;r<32;++r)cpu.set_fpr_bits(r,0x3f000000+r);
        for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x3e000000u+r);
        cpu.vfpu_ctrl={0xe4,0xe4,0,0x2a};cpu.fcr31=0xe00;cpu.hi=0x1234;cpu.lo=0xabcd;cpu.set_gpr(29,0x09e10000);cpu.set_gpr(31,sentinel);
    }
    void run(unsigned address){rt.run(address,1000);check(rt.stopped() && rt.stop_reason()=="Matrix fixture returned","original matrix natural return");}
};
int main(int argc,char **argv){try{
    if(argc!=2)return 2;
    for(unsigned nulls=0;nulls<4;++nulls){
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();const unsigned matrix=0x09d10000,params=matrix+0x100;
        for(unsigned i=0;i<16;++i)f.rt.memory().store32(matrix+4*i,0x3f000000+i*0x1000);
        for(unsigned i=0;i<4;++i)f.rt.memory().store32(params+4*i,0x3e800000+i*0x1000);
        cpu.set_gpr(4,(nulls&1)?0:matrix);cpu.set_gpr(5,(nulls&2)?0:params);auto expected=cpu;auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();
        auto word=[&](unsigned address,unsigned bits){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&bits,4);};
        const auto source=(nulls&1)?0x08ab5660:matrix,arguments=(nulls&2)?0x08ab5650:params;
        for(unsigned lane=0;lane<16;++lane)word(0x08af6b80+4*lane,f.rt.memory().load32(source+4*lane));
        for(unsigned lane=0;lane<4;++lane)word(0x08af6b70+4*lane,f.rt.memory().load32(arguments+4*lane));
        word(0x08ac9c78,0x08a180fc);expected.set_gpr(2,0x08af6b70);expected.set_gpr(3,0x08af0000);expected.set_gpr(4,0x08a180fc);expected.set_gpr(5,0x08ad0000);
        expected.set_gpr(6,f.rt.memory().load32(arguments+4));expected.set_gpr(7,f.rt.memory().load32(arguments+8));expected.set_gpr(8,source+64);expected.set_gpr(9,(nulls&2)?0:params);expected.pc=Fixture::sentinel;
        f.run(0x08a17ff8);check(ff4::ThreadServices::same_context(cpu,expected) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"four original supplied/default matrix/parameter paths exact CPU/RAM/VRAM");
        check(!f.rt.has_function(0x08a180fc),"future callback remains uncompiled and was not invoked");
    }
    {
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();f.rt.memory().store32(0x08ac9cb4,Fixture::object);cpu.set_gpr(4,0x08a6eb00);auto expected=cpu;
        auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();
        const unsigned input[6]{0,0x43f00000,0x43880000,0,0xc77fff00,0x477fff00};
        for(unsigned i=0;i<6;++i)check(f.rt.memory().load32(0x08a6eb00+4*i)==input[i],"original480x272 orthographic constants");
        const float inv_x=1.0f/-480.0f,inv_y=1.0f/272.0f,inv_z=1.0f/-131070.0f;
        const float projection[16]{-2.0f*inv_x,0,0,0,0,-2.0f*inv_y,0,0,0,0,2.0f*inv_z,0,480.0f*inv_x,272.0f*inv_y,0.0f*inv_z,1};
        for(unsigned lane=0;lane<16;++lane){const auto bits=std::bit_cast<unsigned>(projection[lane]);std::memcpy(ram.data()+Fixture::object+0xd0+4*lane-psprecomp::GuestMemory::kPhysicalBase,&bits,4);expected.vfpu[16+lane]=projection[lane];}
        expected.vfpu[0]=480;expected.vfpu[1]=inv_x;expected.vfpu[2]=272;expected.vfpu[3]=inv_y;expected.vfpu[4]=0;expected.vfpu[5]=inv_z;expected.vfpu[6]=2;
        expected.set_gpr(5,Fixture::object+0xd0);expected.pc=Fixture::sentinel;f.run(0x0891c08c);
        check(ff4::ThreadServices::same_context(cpu,expected) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"isolated original orthographic projection exact CPU/RAM/VRAM including signed depth zero");
    }
    for(unsigned output_case=0;output_case<4;++output_case){
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();constexpr unsigned global=0x08af6180,record=0x09d20000,base=0x09d30000,current=base+16,capacity=0x30000;
        f.rt.memory().store32(global+0x48,record);f.rt.memory().store32(record+4,base);f.rt.memory().store32(record+8,current);f.rt.memory().store32(record+12,capacity);
        const unsigned output=output_case==0?0:(output_case==1?0x09d40000:(output_case==2?record+8:record+4));cpu.set_gpr(4,output);
        auto expected=cpu;auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();
        if(output){
            const unsigned remaining=capacity-16;std::memcpy(ram.data()+output-psprecomp::GuestMemory::kPhysicalBase,&remaining,4);
            expected.set_gpr(3,base);expected.set_gpr(4,16);expected.set_gpr(5,record);expected.set_gpr(8,capacity);expected.set_gpr(9,current);
        }
        expected.set_gpr(2,output==record+8?capacity-16:current);expected.set_gpr(6,record);expected.set_gpr(7,0x08af0000);expected.set_gpr(10,global);expected.pc=Fixture::sentinel;
        f.run(0x08a0f414);check(ff4::ThreadServices::same_context(cpu,expected) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"original cursor query null/distinct/aliased output full CPU/RAM/VRAM");
    }
    std::cout<<"Original matrix/cursor tests:nine supplied/default matrix, orthographic and null/distinct/aliased cursor-output cases passed exact CPU/RAM/VRAM and natural returns; future callback uninvoked\n";
    return 0;
}catch(const std::exception &error){std::cerr<<error.what()<<"\n";return 1;}}
