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
    psprecomp::AllegrexContext iteration_cpu;
    std::vector<std::uint8_t> iteration_ram;
    unsigned iterations=0;
    psprecomp::AllegrexContext collection_cpu,collection_get_cpu;
    std::vector<std::uint8_t> collection_ram;
    unsigned collection_predicates=0,collection_getters=0;
    unsigned pass;
    bool links,second;
    SoundContainerChecks(psprecomp::Runtime &rt,unsigned pass_number=1):expected(rt.cpu()),pass(pass_number),links(rt.has_function(0x08a2b368)),second(pass_number>1){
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
                expected=rt.cpu();expected.set_gpr(2,0);expected.set_gpr(5,0);expected.set_gpr(6,0);
                if(pass==2){
                    expected.set_gpr(4,container);expected.set_gpr(8,container);expected.set_gpr(21,0xffffffff);expected.set_gpr(23,2);expected.set_gpr(30,0x08ad0000);
                    expected.set_fpr_bits(22,0);expected.set_fpr_bits(26,0x3ecccccd);
                    expected.set_gpr(31,0x0892703c);expected.pc=0x08a2b6b4;
                    if(rt.has_function(0x08a2b6b4)){
                        iteration_cpu=expected;iteration_ram=ram;put(frame+16,0x0892703c);
                        expected.set_gpr(6,container);expected.set_gpr(7,0);expected.set_gpr(16,0);
                        expected.set_gpr(31,0x08927620);expected.pc=0x08a2b480;
                    }
                }else{require(pass==3,"supported container pass");expected.set_gpr(4,tail);
                    expected.set_gpr(31,0x08927628);expected.pc=0x08927a00;
                    if(rt.has_function(0x08927a00)){
                        const auto root=rt.memory().load32(0x08ac9d98);
                        require(root && rt.has_function(0x08927a28),"existing collection route and complete getter");
                        const auto object=rt.memory().load32(root);require(object!=0,"actual initialized collection");
                        std::cout<<"Collection route root="<<std::hex<<root<<" object="<<object<<'\n';
                        collection_cpu=expected;collection_ram=ram;
                        collection_get_cpu=expected;collection_get_cpu.set_gpr(2,1);collection_get_cpu.set_gpr(4,object);
                        collection_get_cpu.set_gpr(31,0x08927638);collection_get_cpu.pc=0x08927a28;
                        expected.set_gpr(2,object);expected.set_gpr(4,object);
                        expected.set_gpr(31,0x08927640);expected.pc=0x08927e20;
                    }
                }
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
        if(pass==2 && pc==0x08a2b6b4 && rt.has_function(pc)){++iterations;
            require(iterations==1 && ThreadServices::same_context(cpu,iteration_cpu) &&
                std::equal(iteration_ram.begin(),iteration_ram.end(),rt.memory().bytes().begin()),"retained zero-cursor iteration entry CPU/RAM");}
        if(pass==3 && pc==0x08927a00 && rt.has_function(pc)){++collection_predicates;
            require(ThreadServices::same_context(cpu,collection_cpu) && std::equal(collection_ram.begin(),collection_ram.end(),rt.memory().bytes().begin()),"collection predicate exact CPU/RAM");}
        if(pass==3 && pc==0x08927a28 && rt.has_function(pc)){++collection_getters;
            require(ThreadServices::same_context(cpu,collection_get_cpu) && std::equal(collection_ram.begin(),collection_ram.end(),rt.memory().bytes().begin()),"collection getter exact CPU/RAM");}
    }
    void verify(psprecomp::Runtime &rt){
        require(ThreadServices::same_context(rt.cpu(),expected),"container continuation complete CPU");
        require(std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"container continuation complete RAM");
        if(links){require(getter_entries==(second?6u:9u) && resets==(second?1u:2u) && setters==1 && queries==(second?0u:1u),"empty sentinel native helper call counts");
            if(pass==2 && rt.has_function(0x08a2b6b4))require(iterations==1,"one zero-cursor iteration");
            if(pass==3 && rt.has_function(0x08927a00))require(collection_predicates==1 && collection_getters==1,"one existing collection predicate/getter");
            std::cout<<"Original container pass "<<pass<<" continuation complete CPU/RAM passed\n";}
        else std::cout<<"Original sound container reached its first link getter; complete CPU/RAM and six stack saves passed\n";
    }
};
}
