#pragma once
#include "ge-edram-services.hpp"
#include "thread-services.hpp"
#include <cstring>
namespace ff4 {
struct GeInitChecks {
    psprecomp::AllegrexContext expected,query_cpu;
    std::vector<std::uint8_t> ram,vram,query_ram;
    GeEdramServices service;
    unsigned requests=0,publications=0;
    bool query=false,pending=false;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GE init mismatch: ")+why);}
    GeInitChecks(psprecomp::Runtime &rt):expected(rt.cpu()){
        const auto bytes=rt.memory().bytes();ram.assign(bytes.begin(),bytes.end());vram=rt.memory().vram_bytes();
        const auto flag=rt.memory().load32(0x08af6180);std::cout<<"Original GE initialization flag="<<std::hex<<flag<<'\n';
        require(flag==0,"actual first initialization branch");
        const auto frame=expected.gpr[29]-48;
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        for(unsigned i=0;i<4;++i)put(frame+16+4*i,expected.gpr[16+i]);
        put(frame+32,expected.gpr[31]);
        expected.set_gpr(2,0x80000000);expected.set_gpr(3,0x80000020);expected.set_gpr(4,0);
        expected.set_gpr(18,0x08af0000);expected.set_gpr(19,0x08af6180);
        expected.set_gpr(29,frame);expected.set_gpr(31,0x08a0e998);expected.pc=0x08a2f698;
#ifdef FF4_GE_EDRAM_QUERY_PROBE
        query=true;query_cpu=expected;query_ram=ram;service.bind(rt);
        expected.set_gpr(2,psprecomp::GuestMemory::kVramPhysicalBase);
        put(0x08af6194,psprecomp::GuestMemory::kVramPhysicalBase);
        expected.set_gpr(31,0x08a0e9a0);expected.pc=0x08a0ff1c;
#endif
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(!query || pc!=0x08a2f698)return;
        ++requests;require(requests==1 && ThreadServices::same_context(cpu,query_cpu) &&
            std::equal(query_ram.begin(),query_ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"EDRAM query entry complete CPU/RAM/VRAM");pending=true;
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        auto published=query_cpu;published.set_gpr(2,psprecomp::GuestMemory::kVramPhysicalBase);
        require(query && pending && ThreadServices::same_context(cpu,published) &&
            std::equal(query_ram.begin(),query_ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"EDRAM address publication complete CPU/RAM/VRAM");
        ++publications;pending=false;
    }
    const char *expected_stop() const {return query?"No recompiled function registered at 0x08A0FF1C":"Missing HLE import sceGe_user::sceGeEdramGetAddr";}
    void verify(psprecomp::Runtime &rt){
        require(requests==unsigned(query) && publications==unsigned(query) && service.state->queries==unsigned(query) && !service.state->refused && !pending,"query binding and call counts");
        require(ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"GE init boundary complete CPU/RAM/VRAM");
        require(!rt.memory().load32(0x08af6180),"graphics not reported initialized");
        std::cout<<"Original GE first-init branch reached "<<(query?"state-reset helper after backed EDRAM query":"unbound EDRAM query")<<"; exact CPU/RAM/VRAM passed; no GE completion supplied\n";
    }
};
}
