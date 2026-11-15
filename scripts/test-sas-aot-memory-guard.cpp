#include "sas-aot-memory-guard.hpp"
#include <iostream>
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(){try{
    psprecomp::GuestMemory memory;auto raw=memory.aot_fast_view();ff4::SasAotMemoryGuard guard(raw);
    constexpr unsigned core=0x08b08980,end=0x08b097a0;
    memory.store32(core,0x12345678);memory.store32(end-4,0x87654321);
    guard.aot_store32(core-4,0xabcdef01);guard.aot_store32(end,0x10203040);
    check(guard.aot_load32(core-4)==0xabcdef01 && guard.aot_load32(end)==0x10203040,"outside boundaries remain usable");
    guard.aot_store8(end+4,0xaa);guard.aot_store16(end+6,0xbbcc);
    check(guard.aot_load8(end+4)==0xaa && guard.aot_load16(end+6)==0xbbcc,"all scalar widths work outside object");
    for(unsigned alias:{0u,0x40000000u,0x80000000u,0xa0000000u})for(unsigned fault=0;fault<10;++fault){
        const auto bytes=memory.bytes();const std::vector<std::uint8_t> saved(bytes.begin(),bytes.end());
        unsigned result=0xcafebabe;bool refused=false;
        try{
            if(fault==0)result=guard.aot_load8(core|alias);
            if(fault==1)result=guard.aot_load16((end-2)|alias);
            if(fault==2)result=guard.aot_load32(core|alias);
            if(fault==3)guard.aot_store8((end-1)|alias,0);
            if(fault==4)guard.aot_store16(core|alias,0);
            if(fault==5)guard.aot_store32((end-4)|alias,0);
            if(fault==6)result=guard.aot_load16((core-1)|alias);
            if(fault==7)guard.aot_store32((core-2)|alias,0);
            if(fault==8)result=guard.aot_load32((end-1)|alias);
            if(fault==9)guard.aot_store16((end-1)|alias,0);
        }catch(const std::runtime_error &e){
            refused=std::string(e.what()).starts_with("Direct AOT ");
        }
        check(refused && result==0xcafebabe && std::equal(saved.begin(),saved.end(),memory.bytes().begin()),"opaque access refuses before returning fabricated data or changing any RAM");
    }
    std::cout<<"Probe AOT guard passed: all scalar widths, aliases, partial overlaps and exact outside boundaries; no fabricated reads or partial writes\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
