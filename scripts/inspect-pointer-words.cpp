#include "psprecomp/elf32.hpp"
#include "psprecomp/common.hpp"
#include "psprecomp/decoder.hpp"
#include <iostream>
#include <set>
int main(int argc,char **argv){try{
    if(argc<3 || argc>4)throw std::runtime_error("usage: inspect-pointer-words decrypted-elf target-address [range-bytes-hex]");
    std::size_t used=0;const std::string input=argv[2];const auto target=std::stoull(input,&used,16);
    if(used!=input.size() || target>0xffffffff || (target&3))throw std::runtime_error("Invalid target address");
    std::uint64_t bytes=4;
    if(argc==4){const std::string size=argv[3];used=0;bytes=std::stoull(size,&used,16);if(used!=size.size() || !bytes || bytes>0x10000)throw std::runtime_error("Invalid target range");}
    const auto first=psprecomp::GuestMemory::canonical(static_cast<unsigned>(target));
    if(std::uint64_t(first)+bytes>0x20000000)throw std::runtime_error("Target range crosses canonical window");
    auto matches=[&](unsigned value){const auto p=psprecomp::GuestMemory::canonical(value);return p>=first && std::uint64_t(p)<first+bytes;};
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);psprecomp::GuestMemory mem;
    const auto reloc=elf.load_and_relocate(mem);if(reloc.invalid || reloc.unsupported)throw std::runtime_error("ELF relocation failure");
    std::set<unsigned> words,visited;for(const auto &r:elf.relocation_sites())if(r.type==2)words.insert(r.patch_address);
    std::cout<<"site,value,relocated32,executable_section,section,kind,high_site,matching_base\n";unsigned hits=0;
    for(const auto &section:elf.sections())if(section.type==1 && (section.flags&2) && section.size){
        const auto base=elf.section_runtime_address(section);
        if((base&3) || !mem.contains(base,section.size))throw std::runtime_error("Unsupported loaded section range");
        for(unsigned offset=0;std::uint64_t(offset)+4<=section.size;offset+=4){
            const auto address=base+offset;if(!visited.insert(address).second)continue;
            const auto value=mem.load32(address);
            if(!matches(value))continue;
            ++hits;std::cout<<psprecomp::hex32(address)<<','<<psprecomp::hex32(value)<<','<<(words.contains(address)?"true":"false")<<','
                <<((section.flags&4)?"true":"false")<<','<<section.name<<",word,0,false\n";
        }
    }
    const auto sites=elf.relocation_sites();std::set<unsigned> paired;unsigned pairs=0,candidates=0;
    for(std::size_t i=0;i<sites.size();++i)if(sites[i].type==5){
        const auto &hi=sites[i];const psprecomp::PspRelocationSite *lo=nullptr;
        for(std::size_t j=i+1;j<sites.size();++j)if(sites[j].type==6 && sites[j].patch_segment==hi.patch_segment && sites[j].target_segment==hi.target_segment){lo=&sites[j];break;}
        if(!lo)throw std::runtime_error("Unpaired high relocation");
        paired.insert(lo->patch_address);
        const auto high=psprecomp::decode_allegrex(mem.load32(hi.patch_address));const auto low=psprecomp::decode_allegrex(mem.load32(lo->patch_address));
        const auto value=((mem.load32(hi.patch_address)&0xffffu)<<16)+static_cast<unsigned>(static_cast<std::int32_t>(low.immediate));
        if(matches(value)){++pairs;std::cout<<psprecomp::hex32(lo->patch_address)<<','<<psprecomp::hex32(value)<<",false,,,encoded_pair,"<<psprecomp::hex32(hi.patch_address)<<','
            <<(high.kind==psprecomp::OpcodeKind::Lui && high.rt==low.rs?"true":"false")<<'\n';}
    }
    for(const auto &site:sites)if(site.type==6 && !paired.contains(site.patch_address)){
        const auto low=psprecomp::decode_allegrex(mem.load32(site.patch_address));
        const auto value=((first+0x8000u)&0xffff0000u)+static_cast<unsigned>(static_cast<std::int32_t>(low.immediate));
        if(matches(value)){++candidates;std::cout<<psprecomp::hex32(site.patch_address)<<','<<psprecomp::hex32(value)<<",false,,,unresolved_low,0,false\n";}
    }
    std::cerr<<"Address audit: "<<hits<<" aligned words, "<<pairs<<" encoded pairs, "<<candidates<<" unresolved low-half candidates; use/reaching definitions/indirect calls are not proved\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
