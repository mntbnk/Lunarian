#pragma once
#include "thread-services.hpp"
#include <cstring>
namespace ff4 {
struct SoundContainerChecks {
    psprecomp::AllegrexContext expected;
    std::vector<std::uint8_t> ram;
    psprecomp::AllegrexContext first_cpu;
    std::vector<std::uint8_t> first_ram;
    unsigned getter_entries=0,resets=0,setters=0,queries=0;
    bool links,second;
    SoundContainerChecks(psprecomp::Runtime &rt,bool second_pass=false):expected(rt.cpu()),links(rt.has_function(0x08a2b368)),second(second_pass){
        const auto bytes=rt.memory().bytes();ram.assign(bytes.begin(),bytes.end());
        const auto container=expected.gpr[4],frame=expected.gpr[29]-32;
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        for(unsigned i=0;i<5;++i)put(frame+4*i,expected.gpr[16+i]);
        put(frame+20,expected.gpr[31]);
        expected.set_gpr(16,container);expected.set_gpr(18,rt.memory().load32(container));
        expected.set_gpr(4,rt.memory().load32(container+4));expected.set_gpr(29,frame);
        expected.set_gpr(31,0x08a2b4ac);expected.pc=0x08a2b368;
        if(links){
            require(rt.has_function(0x08a2b45c) && rt.has_function(0x08a2b3fc) && rt.has_function(0x08a2b370),"complete empty-container helper set");
            first_cpu=expected;first_ram=ram;
            const auto head=rt.memory().load32(container),tail=rt.memory().load32(container+4);
            require(head && tail && head!=tail && rt.memory().load32(head+12)==0 && rt.memory().load32(tail+12)==0 && rt.memory().load32(container+8)==0,"actual distinct empty sentinels and cursor");
            std::cout<<"Sound container sentinels head="<<std::hex<<head<<" tail="<<tail<<'\n';
            // Original empty branches traverse the tail then head, reset the
            // cursor twice and return zero from the presence query.
            put(frame-16,0x08a2b67c);if(!second)put(frame+16,0x08926d90);
            put(container+8,0);put(tail+12,0);
            expected=rt.cpu();expected.set_gpr(2,0);expected.set_gpr(4,frame+32);
            expected.set_gpr(5,2);expected.set_gpr(6,0);expected.set_gpr(7,0);
            expected.set_gpr(16,0xffffffff);expected.set_gpr(18,0);
            expected.set_gpr(31,0x08926f74);expected.pc=0x08a28fbc;
            if(second){
                expected=rt.cpu();expected.set_gpr(2,0);expected.set_gpr(4,container);expected.set_gpr(5,0);expected.set_gpr(6,0);
                expected.set_gpr(8,container);expected.set_gpr(21,0xffffffff);expected.set_gpr(23,2);expected.set_gpr(30,0x08ad0000);
                expected.set_fpr_bits(22,0);expected.set_fpr_bits(26,0x3ecccccd);
                expected.set_gpr(31,0x0892703c);expected.pc=0x08a2b6b4;
            }
        }
    }
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native sound container mismatch: ")+why);}
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(!links)return;
        if(pc==0x08a2b368){++getter_entries;if(getter_entries==1)require(ThreadServices::same_context(cpu,first_cpu) &&
            std::equal(first_ram.begin(),first_ram.end(),rt.memory().bytes().begin()),"retained first getter exact CPU/RAM");}
        if(pc==0x08a2b45c)++resets;
        if(pc==0x08a2b3fc)++setters;
        if(pc==0x08a2b370)++queries;
    }
    void verify(psprecomp::Runtime &rt){
        require(ThreadServices::same_context(rt.cpu(),expected),"container continuation complete CPU");
        require(std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"container continuation complete RAM");
        if(links){require(getter_entries==(second?6u:9u) && resets==(second?1u:2u) && setters==1 && queries==(second?0u:1u),"empty sentinel native helper call counts");
            std::cout<<(second?"Second original container update reached record iteration; complete CPU/RAM passed\n":"Original empty-container traversal, cursor resets and presence query reached list cleanup; complete CPU/RAM passed\n");}
        else std::cout<<"Original sound container reached its first link getter; complete CPU/RAM and six stack saves passed\n";
    }
};
}
