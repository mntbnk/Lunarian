#include "psprecomp/elf32.hpp"
#include "psprecomp/common.hpp"
#include <iostream>
#include <map>
#include <set>
int main(int argc,char **argv){try{
    if(argc<2 || argc>3)throw std::runtime_error("usage: inspect-sas-calls decrypted-elf [direct-target-address|--inventory]");
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);psprecomp::GuestMemory memory;
    const auto stats=elf.load_and_relocate(memory);
    if(stats.invalid || stats.unsupported)throw std::runtime_error("Unsupported/invalid ELF relocations");
    const auto module=elf.find_module_info(memory);if(!module)throw std::runtime_error("Missing module info");
    std::map<std::uint32_t,psprecomp::PspImport> imports;
    for(const auto &item:elf.scan_imports(memory,*module))if(item.library=="sceSasCore")imports.emplace(item.stub_address,item);
    if(imports.empty())throw std::runtime_error("No SAS imports");
    const bool inventory=argc==3 && std::string(argv[2])=="--inventory";
    const bool direct=argc==3 && !inventory;
    if(direct){
        const std::string value=argv[2];std::size_t used=0;const auto target=std::stoull(value,&used,16);
        if(used!=value.size() || target>0xffffffff || (target&3))throw std::runtime_error("Invalid direct target");
        imports.clear();imports.emplace(static_cast<std::uint32_t>(target),psprecomp::PspImport{"direct-target",0,static_cast<std::uint32_t>(target)});
    }
    std::set<std::uint32_t> relocated,visited;
    for(const auto &site:elf.relocation_sites())if(site.type==4)relocated.insert(site.patch_address);
    std::map<std::uint32_t,unsigned> counts;
    if(!inventory)std::cout<<"call_site,operation,stub,nid,relocated_mips26,section\n";
    unsigned sections=0,hits=0;
    for(const auto &section:elf.sections())if(section.type==1 && (section.flags&4) && section.size){
        ++sections;const auto base=elf.section_runtime_address(section);
        if((base&3) || (section.size&3) || !memory.contains(base,section.size))throw std::runtime_error("Invalid executable section range");
        for(std::uint32_t offset=0;offset<section.size;offset+=4){
            const auto pc=base+offset;if(!visited.insert(pc).second)continue;
            const auto word=memory.load32(pc),opcode=word>>26;
            if(opcode!=2 && opcode!=3)continue;
            const auto target=((pc+4)&0xf0000000u)|((word&0x03ffffffu)<<2);
            const auto found=imports.find(target);if(found==imports.end())continue;
            const auto &item=found->second;++hits;++counts[target];
            if(!inventory)std::cout<<psprecomp::hex32(pc)<<','<<(opcode==3?"jal":"j")<<','<<psprecomp::hex32(target)<<','
                <<(direct?"":psprecomp::hex32(item.nid))<<','<<(relocated.contains(pc)?"true":"false")<<','<<section.name<<'\n';
        }
    }
    if(!sections || (!hits && !direct))throw std::runtime_error("No executable sections/SAS direct calls found");
    if(inventory){
        std::cout<<"stub,nid,direct_calls\n";
        for(const auto &[stub,item]:imports)std::cout<<psprecomp::hex32(stub)<<','<<psprecomp::hex32(item.nid)<<','<<counts[stub]<<'\n';
    }
    std::cerr<<"Static scan: "<<imports.size()<<(direct?" explicit target, ":" SAS imports, ")<<hits<<" direct calls/jumps in "<<sections
        <<" executable sections; indirect calls and reachability are not established\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
