// Diagnostic harness: baseline, version services, or dormant-thread creation.
#include "version-services.hpp"
#include "thread-services.hpp"
#include "psprecomp/runtime.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
namespace psprecomp { void register_generated_functions(Runtime &); }
int main(int argc, char **argv) {
    if (argc!=2 && argc!=3) return 2;
    const bool baseline=argc==3 && std::string(argv[2])=="--baseline";
    const bool with_threads=argc==3 && std::string(argv[2])=="--threads";
    if (argc==3 && !baseline && !with_threads) return 2;
    try {
        ff4::VersionServices versions;
        ff4::ThreadServices threads;
        psprecomp::Runtime runtime;
        if (!baseline) versions.bind(runtime);
        if (with_threads) threads.bind(runtime);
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
        if (baseline && (runtime.stop_reason() != "Missing HLE import SysMemUserForUser::0x1B4217BC" ||
            cpu.pc!=0x08a2f870 || cpu.gpr[31]!=0x089fe9e4 ||
            cpu.gpr[29]!=0x09feffe0 || cpu.gpr[4]!=0x06030510)) {
            std::cerr << "Unexpected first-stop state\n"; return 11;
        }
        if (!baseline) {
            std::cout << "sdk=" << versions.sdk.value_or(0) << " compiler=" << versions.compiler.value_or(0)
                      << " sdk_calls=" << versions.sdk_calls << " compiler_calls=" << versions.compiler_calls << '\n';
            if (versions.sdk!=0x06030510 || versions.compiler!=0x30306 ||
                versions.sdk_calls!=1 || versions.compiler_calls!=1) return 11;
            if (!with_threads && (
                runtime.stop_reason()!="Missing HLE import ThreadManForUser::sceKernelCreateThread" ||
                cpu.pc!=0x08a2f7d0 || cpu.gpr[31]!=0x089fea88 || cpu.gpr[29]!=0x09feffe0)) return 11;
            if (!with_threads) std::cout << "thread_name=" << runtime.memory().read_c_string(cpu.gpr[4],128)
                      << " entry=" << cpu.gpr[5] << " priority=" << cpu.gpr[6]
                      << " stack_size=" << cpu.gpr[7] << " attributes=" << cpu.gpr[8]
                      << " options=" << cpu.gpr[9] << '\n';
            if (with_threads) {
                std::cout << "created_threads=" << threads.threads.size() << " start_id=" << cpu.gpr[4]
                          << " argument_bytes=" << cpu.gpr[5] << " argument_pointer=" << cpu.gpr[6] << '\n';
                if (runtime.stop_reason()!="Missing HLE import ThreadManForUser::sceKernelStartThread" ||
                    cpu.pc!=0x08a2f798 || cpu.gpr[31]!=0x089feaa0 ||
                    threads.threads.size()!=1 || cpu.gpr[4]!=0x100 || cpu.gpr[5]!=0 || cpu.gpr[6]!=0) return 11;
                const auto &t=threads.threads.at(0x100);
                if (t.name!="user_main" || t.entry!=0x089fead0 || t.stack_size!=0xa000) return 11;
                std::cout << "dormant_stack=" << t.stack_base << " size=" << t.stack_size << '\n';
            }
        }
        std::cout << "Probe state checks passed\n";
        // A missing service is an intentional diagnostic stop, not a game boot.
        return 10;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
