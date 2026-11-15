#include "sas-reference-audit.hpp"
#include <iostream>
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(){try{
    psprecomp::GuestMemory m;constexpr unsigned p=0x08810000;
    m.store32(p,0x3c1008b1);m.store32(p+4,0x26108980); // signed low reconstructs base
    m.store32(p+8,0x3c1108b1);m.store32(p+12,0x8e22979c); // candidate final-word read
    m.store32(p+16,0x88b08980);m.store32(p+20,0x08b097a0); // alias and one-past
    m.store32(p+24,0x3c1208b1);m.store32(p+28,0x26318980); // mismatched register names
    m.store32(p+32,0x8e028984); // reused high register, additional LO16
    const std::vector<psprecomp::PspRelocationSite> sites{
        {p,5,0,1},{p+4,6,0,1},{p+8,5,0,1},{p+12,6,0,1},
        {p+16,2,1,1},{p+20,2,1,1},{p+24,5,0,1},{p+28,6,0,1},{p+32,6,0,1}};
    const auto refs=ff4::sas_object_references(m,sites);
    check(refs.size()==5,"three encoded references, one alias and a reused-low candidate, excluding one-past");
    check(refs[0].address==0x08b08980 && refs[0].offset==0 && refs[0].operation=="addiu" && refs[0].matching_base,"negative low immediate reconstruction");
    check(refs[1].offset==3612 && refs[1].operation=="lw" && refs[1].matching_base,"interior memory-form reference distinguished from base construction");
    check(refs[2].pointer_word && refs[2].address==0x88b08980 && refs[2].offset==0,"cached alias pointer word canonicalized");
    check(!refs[3].matching_base,"mismatched registers do not imply valid data flow");
    check(refs[4].unresolved_low && refs[4].offset==4 && refs[4].operation=="lw","unpaired reused low-half memory access stays visible as a candidate");
    check(!ff4::sas_object_offset(0x08b0897f) && !ff4::sas_object_offset(0x08b097a0),"both object bounds checked");
    bool refused=false;try{ff4::sas_object_references(m,{{p,5,0,1},{p+4,6,0,2}});}catch(const std::runtime_error &){refused=true;}
    check(refused,"different segment identities cannot be paired");
    std::cout<<"SAS reference audit tests passed: signed lows, aliases/bounds, memory forms, register mismatch, reused-low candidates and missing-pair refusal\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
