#include "ge-edram-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
int main(){try{
    using Memory=psprecomp::GuestMemory;psprecomp::Runtime rt;
    const auto base=Memory::kVramPhysicalBase,size=Memory::kVramSize;
    rt.memory().aot_store32(base+size-2,0x11223344);
    check(rt.memory().load16(base+size-2)==0x3344 && rt.memory().load16(base)==0x1122,"AOT EDRAM mirror-boundary store");
    check(rt.memory().load16(base+size)==0x1122 && rt.memory().load16(base|0x40000000)==0x1122 &&
        rt.memory().load16(base|0xa0000000)==0x1122,"backed physical/cached/uncached alias reads");
    std::shared_ptr<ff4::GeEdramServices::State> state;
    {ff4::GeEdramServices service;state=service.state;service.bind(rt);}
    for(unsigned i=1;i<32;++i)rt.cpu().set_gpr(i,0x12340000+i);
    rt.cpu().set_fpr_bits(7,0x7fc01234);rt.cpu().vfpu[19]=std::bit_cast<float>(0x7fc05678u);
    const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();
    for(unsigned i=0;i<2;++i){auto expected=rt.cpu();expected.set_gpr(2,base);
        rt.invoke_import("sceGe_user",0xe47e40e4,rt.cpu());
        check(!rt.stopped() && ff4::ThreadServices::same_context(rt.cpu(),expected),"address query complete CPU/lifetime");
        check(rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"address query changed RAM/VRAM");
        check(rt.memory().raw_pointer(rt.cpu().gpr[2],size)!=nullptr,"returned address has real full VRAM backing");
    }
    auto expected=rt.cpu();rt.invoke_import("sceGe_user",0xab49e76a,rt.cpu());
    check(rt.stopped() && rt.stop_reason().starts_with("Missing HLE import sceGe_user::") && ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
        state->queries==2 && !state->refused,"unsupported GE list was not left unbound atomically");
    std::cout<<"EDRAM address query: backed aliases/mirror boundary, exact CPU/RAM/VRAM, lifetime and unbound GE execution passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
