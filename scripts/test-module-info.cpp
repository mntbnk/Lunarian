#include "psprecomp/elf32.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
static void word(std::vector<std::uint8_t> &b, size_t at, std::uint32_t v) {
    for (unsigned i=0;i<4;++i) b.at(at+i)=static_cast<std::uint8_t>(v>>(8*i));
}
static void check(bool b) { if (!b) throw std::runtime_error("module metadata regression"); }
static void run(std::uint32_t paddr, bool expected) {
    // Synthetic stripped PRX, module info at file 0x140 / guest base+0x40.
    std::vector<std::uint8_t> b(0x200);
    std::memcpy(b.data(), "\x7f" "ELF\x01\x01\x01",7);
    b[16]=0xa0; b[17]=0xff; b[18]=8; word(b,20,1);
    word(b,28,52); b[40]=52; b[42]=32; b[44]=1;
    word(b,52,1); word(b,56,0x100); word(b,60,0);
    word(b,64,paddr); word(b,68,0x100); word(b,72,0x100); word(b,76,7);
    std::memcpy(b.data()+0x144,"synthetic",10);
    auto elf=psprecomp::Elf32Image::from_bytes(std::move(b));
    psprecomp::GuestMemory mem;
    elf.load_into(mem);
    auto info=elf.find_module_info(mem);
    check(info.has_value()==expected);
    if (expected) { check(info->name=="synthetic"); check(info->address==0x08804040); }
}
int main() {
    run(0x140,true); run(0x80000140,true);
    run(0,false); run(0x1ff,false); run(0xffffffff,false);
    std::vector<std::uint8_t> compressed(0x100);
    std::memcpy(compressed.data(), "\x7f" "ELF\x01\x01\x01",7);
    compressed[16]=0xa0; compressed[17]=0xff; compressed[18]=8;
    word(compressed,20,1); word(compressed,28,52);
    compressed[40]=52; compressed[42]=32; compressed[44]=1;
    word(compressed,52,0x700000a1); word(compressed,56,0x80); word(compressed,68,1);
    auto elf=psprecomp::Elf32Image::from_bytes(std::move(compressed));
    psprecomp::GuestMemory mem;
    bool rejected=false;
    try { (void)elf.apply_relocations(mem); }
    catch (const std::exception &e) { rejected=std::string(e.what()).find("compressed PSP relocations")!=std::string::npos; }
    check(rejected);
    std::cout << "Stripped PRX module offset and bounds tests passed\n";
}
