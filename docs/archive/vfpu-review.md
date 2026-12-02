# VFPU review — 2026-11-14

Pinned framework: PSPRecomp f6e7d415c7f447b934cc3865a31eb725f353d659.
Inspected decoder.cpp, tools/codegen_main.cpp, allegrex_context.hpp and upstream
tests/test_main.cpp. The decoder/emitter support several vector arithmetic,
prefix, transfer, constant, initialization, comparison and matrix families.
Unknown VFPU encodings reach Runtime::unsupported; no interpreter/JIT is enabled.
Presence of a lowering is not proof of complete or bit-exact PSP semantics.

The formerly blank context needs neutral source/target prefixes. The opt-in
thread-start profile seeds all 16 controls, including condition/revision and
random-control values, using the reviewed
[PPSSPP reset profile](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
and [control indices](https://github.com/hrydgard/ppsspp/blob/master/Core/MIPS/MIPS.h).
All 128 lanes receive diagnostic poison 0x7F800001. These unspecified lane
contents are not claimed to reproduce hardware. No implementation code was copied.

Build-VfpuProbe.ps1 generates a standalone synthetic ELF, compiles its emitted
C++ and executes it. Tests verify nonuniform vector addition with neutral
prefixes, vector zero/identity, integer immediate loading, independent thread
state and an explicit unsupported-opcode stop without lane changes. This
validates that subset through AOT code, not general VFPU arithmetic, random
generation, rounding, exceptions or all prefix edge cases.

Only the observed 0x4000 creation flag is additionally admitted, with null
options; other attribute combinations remain strict. New lanes/controls do not
inherit parent state. Existing context-switch tests preserve every VFPU lane
and control bit, including NaNs. Coprocessor-disabled faults and
ChangeCurrentThreadAttr remain unimplemented.

Native game result: MyThread-Main is created and ready with the reviewed start
profile, but its entry is untranslated and has not executed. No game-side VFPU
instruction compatibility is established by the synthetic tests. Next stop is
missing GetThreadExitStatus during parent startup-status polling.
