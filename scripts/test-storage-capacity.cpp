#include "memstick-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    ff4::CallbackServices callbacks;
    ff4::MemoryStickServices device{callbacks,true,true};
    psprecomp::Runtime rt;
    explicit Fixture(const char *root){
        device.capacity.emplace(root);device.bind(rt);
        constexpr char name[]="ms0:";for(unsigned i=0;i<sizeof(name);++i)rt.memory().store8(0x08810000+i,name[i]);
        rt.memory().store32(0x08810100,0x08810200);
        auto &cpu=rt.cpu();cpu.pc=0x08820000;cpu.gpr[4]=0x08810000;cpu.gpr[5]=0x02425818;
        cpu.gpr[6]=0x08810100;cpu.gpr[7]=4;cpu.gpr[2]=0xfeed;cpu.set_fpr_bits(2,0x7fc01234);
    }
    void call(){rt.invoke_import("IoFileMgrForUser",0x54f5fb11,rt.cpu());}
};
int main(int argc,char **argv){
    if(argc!=2)return 2;
    {
        Fixture f(argv[1]);auto expected=f.rt.cpu();expected.set_gpr(2,0);
        const auto bytes=f.rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        f.call();check(!f.rt.stopped() && f.device.capacity_queries==1 && f.device.last_capacity.has_value(),"real host query");
        const auto &sample=*f.device.last_capacity;
        check(sample.words[0]==sample.bytes.capacity/32768 && sample.words[1]==sample.bytes.available/32768 &&
              sample.words[2]==sample.words[0] && sample.words[3]==512 && sample.words[4]==64 && sample.words[1]<=sample.words[0],"host-derived virtual geometry");
        for(unsigned i=0;i<5;++i)std::memcpy(ram.data()+0x810200+4*i,&sample.words[i],4);
        check(ff4::ThreadServices::same_context(f.rt.cpu(),expected) &&
              std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()),"exact result/RAM extent");
    }
    for(const auto output:{0x48810200u,0x09ffffecu}){
        Fixture f(argv[1]);f.rt.memory().store32(0x08810100,output);
        auto expected=f.rt.cpu();expected.set_gpr(2,0);const auto bytes=f.rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        f.call();check(!f.rt.stopped() && f.device.last_capacity,"valid mirror/end-of-RAM output");
        const auto offset=psprecomp::GuestMemory::canonical(output)-psprecomp::GuestMemory::kPhysicalBase;
        for(unsigned i=0;i<5;++i)std::memcpy(ram.data()+offset+4*i,&f.device.last_capacity->words[i],4);
        check(ff4::ThreadServices::same_context(f.rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()),"valid alternate output extent");
    }
    for(unsigned i=0;i<12;++i){
        Fixture f(argv[1]);auto &cpu=f.rt.cpu();
        switch(i){
        case 0:cpu.gpr[7]=3;break;
        case 1:cpu.gpr[8]=0x08810300;break;
        case 2:cpu.gpr[9]=4;break;
        case 3:cpu.gpr[6]=0x08810101;break;
        case 4:f.rt.memory().store32(cpu.gpr[6],0x09fffff0);break;
        case 5:f.rt.memory().store32(cpu.gpr[6],0x04000000);break;
        case 6:f.rt.memory().store32(cpu.gpr[6],cpu.gpr[6]);break;
        case 7:f.rt.memory().store32(cpu.gpr[6],0x48810100);break;
        case 8:f.rt.memory().store32(cpu.gpr[6],cpu.gpr[4]);break;
        case 9:f.device.inserted=false;break;
        case 10:f.device.fat_ready=false;break;
        case 11:f.device.capacity->root /= "absent-capacity-test-7e108fe9";check(!std::filesystem::exists(f.device.capacity->root),"fixture path exists");break;
        }
        const auto before=cpu;const auto bytes=f.rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        f.call();check(f.rt.stopped() && ff4::ThreadServices::same_context(before,cpu) &&
            std::equal(ram.begin(),ram.end(),f.rt.memory().bytes().begin()) && !f.device.capacity_queries && !f.device.last_capacity,"capacity refusal changed guest state");
    }
    check(ff4::StorageCapacity::format({0,0,0}).words[0]==0,"zero capacity");
    check(ff4::StorageCapacity::format({100000,90000,70000}).words==std::array<std::uint32_t,5>{3,2,3,512,64},"round down total/available independently");
    const std::uintmax_t limit=std::uintmax_t(UINT32_MAX)*32768;
    check(ff4::StorageCapacity::format({limit+32767,limit,limit-1}).words[0]==UINT32_MAX,"largest capacity rounding");
    for(const auto info:{std::filesystem::space_info{limit+32768,0,0},{0,1,0},{1,0,1},{std::uintmax_t(-1),0,0}}){
        bool refused=false;try{ff4::StorageCapacity::format(info);}catch(const std::runtime_error &){refused=true;}check(refused,"invalid/overflow geometry accepted");
    }
    std::cout<<"Real directory space query, nested-pointer/mirror/end-of-RAM publication, full CPU/RAM and 12 refusal cases passed; geometry/overflow boundaries passed\n";
}
