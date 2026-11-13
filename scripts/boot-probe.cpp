// Diagnostic harness only: deliberately provides no PSP service handlers.
#include "psprecomp/runtime.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp { void register_generated_functions(Runtime &); }
int main(int argc, char **argv) {
    if (argc!=2) return 2;
    try {
        psprecomp::Runtime runtime;
        auto elf=psprecomp::Elf32Image::from_file(argv[1]);
        auto reloc=elf.load_and_relocate(runtime.memory());
        auto module=elf.find_module_info(runtime.memory());
        if (!module || reloc.invalid || reloc.unsupported) return 3;
        auto &cpu=runtime.cpu();
        cpu.gpr[29]=0x09ff0000; // provisional stack inside modeled 32 MiB RAM
        cpu.gpr[28]=module->gp;
        cpu.gpr[4]=0; cpu.gpr[5]=0; // diagnostic module_start(0, nullptr)
        psprecomp::register_generated_functions(runtime);
        runtime.run(elf.runtime_entry(),100);
        std::cout << "STOP: " << runtime.stop_reason() << '\n' << std::hex
                  << "pc=" << cpu.pc << " ra=" << cpu.gpr[31]
                  << " sp=" << cpu.gpr[29] << " a0=" << cpu.gpr[4] << '\n';
        if (runtime.stop_reason() != "Missing HLE import SysMemUserForUser::0x1B4217BC" ||
            cpu.pc!=0x08a2f870 || cpu.gpr[31]!=0x089fe9e4 ||
            cpu.gpr[29]!=0x09feffe0 || cpu.gpr[4]!=0x06030510) {
            std::cerr << "Unexpected first-stop state\n"; return 11;
        }
        std::cout << "First-call state checks passed\n";
        // A missing service is an intentional diagnostic stop, not a game boot.
        return 10;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
