#pragma once
#include "psprecomp/elf32.hpp"
#include "psprecomp/decoder.hpp"
#include <optional>
#include <stdexcept>
#include <set>
namespace ff4 {
struct SasObjectReference {
    std::uint32_t high_site,site,address,offset;
    bool pointer_word,matching_base,unresolved_low=false;
    std::string operation;
};
inline std::optional<std::uint32_t> sas_object_offset(std::uint32_t address){
    const auto physical=psprecomp::GuestMemory::canonical(address);
    if(physical>=0x08b08980 && physical<0x08b097a0)return physical-0x08b08980;
    return std::nullopt;
}
// Audit encoded relocation references, not reaching definitions or pointer
// aliasing. Matching a register name alone never proves it still holds a LUI.
inline std::vector<SasObjectReference> sas_object_references(
    const psprecomp::GuestMemory &memory,const std::vector<psprecomp::PspRelocationSite> &sites){
    std::vector<SasObjectReference> result;
    std::set<std::uint32_t> paired_lows;
    for(std::size_t i=0;i<sites.size();++i){
        const auto &site=sites[i];const auto word=memory.load32(site.patch_address);
        if(site.type==2){
            if(const auto offset=sas_object_offset(word))result.push_back({0,site.patch_address,word,*offset,true,false,false,"pointer32"});
        }else if(site.type==5){
            const auto high=psprecomp::decode_allegrex(word);
            const psprecomp::PspRelocationSite *low_site=nullptr;
            for(std::size_t j=i+1;j<sites.size();++j)if(sites[j].type==6 &&
                sites[j].patch_segment==site.patch_segment && sites[j].target_segment==site.target_segment){low_site=&sites[j];break;}
            if(!low_site)throw std::runtime_error("Unpaired HI16 relocation in object audit");
            paired_lows.insert(low_site->patch_address);
            const auto low=psprecomp::decode_allegrex(memory.load32(low_site->patch_address));
            const auto value=(low.kind==psprecomp::OpcodeKind::Ori)
                ?(((word&0xffffu)<<16)|static_cast<std::uint16_t>(low.immediate))
                :(((word&0xffffu)<<16)+static_cast<std::uint32_t>(static_cast<std::int32_t>(low.immediate)));
            if(const auto offset=sas_object_offset(value))result.push_back({site.patch_address,low_site->patch_address,value,*offset,false,
                high.kind==psprecomp::OpcodeKind::Lui && high.rt==low.rs,false,low.mnemonic});
        }
    }
    // A LUI may be reused by several LO16 references. Do not silently drop
    // lows without their own first-pair association. These are candidates,
    // since their actual reaching high register value is not established.
    for(const auto &site:sites)if(site.type==6 && !paired_lows.contains(site.patch_address)){
        const auto low=psprecomp::decode_allegrex(memory.load32(site.patch_address));
        const auto possible=(low.kind==psprecomp::OpcodeKind::Ori)
            ?(0x08b00000u|static_cast<std::uint16_t>(low.immediate))
            :(0x08b10000u+static_cast<std::uint32_t>(static_cast<std::int32_t>(low.immediate)));
        if(const auto offset=sas_object_offset(possible))result.push_back({0,site.patch_address,possible,*offset,false,false,true,low.mnemonic});
    }
    return result;
}
}
