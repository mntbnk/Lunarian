#include "sas-reference-audit.hpp"
#include "psprecomp/common.hpp"
#include <iostream>
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("usage: inspect-sas-memory decrypted-elf");
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);psprecomp::GuestMemory memory;
    const auto stats=elf.load_and_relocate(memory);
    if(stats.invalid || stats.unsupported)throw std::runtime_error("ELF relocation failure");
    const auto sites=elf.relocation_sites();const auto refs=ff4::sas_object_references(memory,sites);
    std::cout<<"high_site,site,address_or_candidate,object_offset,kind,operation,matching_base_register,destination_register\n";
    unsigned words=0,pairs=0,candidates=0;
    for(const auto &ref:refs){
        if(ref.pointer_word)++words;else if(ref.unresolved_low)++candidates;else ++pairs;
        std::cout<<psprecomp::hex32(ref.high_site)<<','<<psprecomp::hex32(ref.site)<<','<<psprecomp::hex32(ref.address)<<','
            <<ref.offset<<','<<(ref.pointer_word?"word":ref.unresolved_low?"unresolved_low":"pair")<<','<<ref.operation<<','<<(ref.matching_base?"true":"false")<<','
            <<(ref.pointer_word?0:psprecomp::decode_allegrex(memory.load32(ref.site)).rt)<<'\n';
    }
    std::cerr<<"SAS object audit: "<<sites.size()<<" relocation sites, "<<words<<" pointer words, "<<pairs
        <<" encoded HI/LO references, "<<candidates<<" unresolved low-half candidates. Indirect/computed aliases and raw accesses remain unresolved\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
