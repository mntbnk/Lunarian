// Narrow, profile-specific recognition of straight-line constructor entries.
// Outputs only metadata into an ignored local CSV; never executes PSP code.
#include "psprecomp/elf32.hpp"
#include "psprecomp/decoder.hpp"
#include <fstream>
#include <iostream>
#include <set>
#include <optional>
#include <vector>
#include <stdexcept>
static bool simple(psprecomp::OpcodeKind kind) {
    using K=psprecomp::OpcodeKind;
    switch (kind) {
    case K::Nop: case K::Lui: case K::Addiu: case K::Ori: case K::Andi:
    case K::Addu: case K::Or: case K::Sw: case K::Sh: case K::Sb:
    case K::Lw: case K::Lh: case K::Lhu: case K::Lb: case K::Lbu:
    case K::Mtc1: case K::Swc1: case K::Lwc1: return true;
    default: return false;
    }
}
template<class Read,class Contains>
static std::optional<std::uint32_t> recognize(std::uint32_t entry,Read read,Contains contains) {
    for (unsigned n=0;n<512;++n) {
        const auto pc=entry+4*n;
        if (!contains(pc) || !contains(pc+4)) break;
        const auto word=read(pc);
        if (word==0x03e00008 && simple(psprecomp::decode_allegrex(read(pc+4)).kind)) return (n+2)*4;
        if (!simple(psprecomp::decode_allegrex(word).kind)) break;
    }
    return {};
}
static int self_test() {
    auto test=[](std::vector<std::uint32_t> words,std::optional<std::uint32_t> expected) {
        const auto found=recognize(0,[&](auto pc){ return words.at(pc/4); },
            [&](auto pc){ return pc/4<words.size(); });
        if (found!=expected) throw std::runtime_error("Leaf recognition regression");
    };
    test({0x3c0408ab,0x03e00008,0xac850004},12);
    test({0x03e00008,0},8);
    test({0x0c000000,0,0x03e00008,0},{}); // call
    test({0x10000001,0,0x03e00008,0},{}); // branch
    test({0x03e00008,0x10000001},{}); // unsafe delay slot
    test({0x03e00008},{}); // truncated delay slot
    test(std::vector<std::uint32_t>(514,0),{}); // bound, no return
    std::cout << "Leaf recognition acceptance, control-flow rejection and bounds tests passed\n";
    return 0;
}
int main(int argc,char **argv) {
    if (argc==2 && std::string(argv[1])=="--self-test") return self_test();
    if (argc!=3) return 2;
    auto elf=psprecomp::Elf32Image::from_file(argv[1]);
    psprecomp::GuestMemory mem;
    (void)elf.load_and_relocate(mem);
    auto code=[&](std::uint32_t pc) {
        for (std::size_t i=0;i<elf.segments().size();++i) {
            const auto &s=elf.segments()[i]; const auto start=elf.segment_runtime_address(i);
            if (s.type==1 && (s.flags&1) && pc>=start &&
                static_cast<std::uint64_t>(pc)+4<=static_cast<std::uint64_t>(start)+s.file_size) return true;
        }
        return false;
    };
    std::ofstream out(argv[2]); if (!out) return 3;
    out << "name,address,size\n";
    std::set<std::uint32_t> seen;
    for (unsigned i=0;i<512;++i) {
        const auto entry=mem.load32(0x08af31d8+8*i);
        if (!entry) { std::cout << "Constructor table: " << i << " entries, " << seen.size() << " straight-line leaves\n"; return out ? 0 : 3; }
        if ((entry&3) || !code(entry)) return 4;
        const auto size=recognize(entry,[&](auto pc){ return mem.load32(pc); },code);
        if (size && seen.insert(entry).second)
            out << "leaf_" << std::hex << entry << ",0x" << entry << ",0x" << *size << '\n';
        if (!size) std::cout << "Not eligible for leaf recognition (manual range required): 0x" << std::hex << entry << std::dec << '\n';
    }
    std::cerr << "Constructor table terminator not found within bound\n"; return 5;
}
