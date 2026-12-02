# Original matrix storage and concrete constructor return

The `-GraphicsMatrixStore` profile selects318 AOT bodies/217 import wrappers.
It adds original matrix/parameter storage08A17FF8 (0x104 bytes, excluding the
next handler) and pointer setter08918938 (0xC), including delay slots.

The observed call receives the computed64-byte combined matrix at stack+32
and the object's four parameters at object+1F0. The original loop copies the
matrix to08AF6B80. Original scalar stores copy the four parameters to08AF6B70.
The tail call to08918938 retains future handler08A180FC at08AC9C78. That setter
does not invoke the handler;08A180FC is still uncompiled in both native and
isolated-test corpora. No callback is synthesized or silently discarded here.

The setter returns to0891BC24. The original vector routine restores its saved
FPU/GPR registers and frame, the defaults routine returns, and concrete
constructor0891BD5C returns the original object pointer to0891C308. The parent
then publishes the actual640-byte object at08AC9CB4, resets its view matrix
to identity, and writes original BCA3D70A to object+C0/+C4. These latter float
stores change RAM only; the VFPU matrix register remains identity.

The current natural boundary is0891C08C, with A0=original constant table08A6EB00,
RA0891C350 and the original initializer's32-byte frame still active. The concrete
constructor is complete, while the parent initializer and later global setup
remain unfinished. Publication is an original guest store, not a host shortcut.

`GraphicsMatrixStoreChecks` composes with the preceding tangent prediction. It
builds expectations before execution, using the preceding independent RAM
image for source matrix/parameters and all saved frames. Entry and post-copy
setter contexts require exact full CPU/RAM. Final CPU/FPU/VFPU/control/RAM/VRAM
must match after the original return chain and parent stores. The outer object
guard now requires the exact publication state for each profile: null before
the return path, actual object pointer after it. The new child still validates
every other RAM byte; publication does not relax final-state checking.

The complete heap partition remains used+640/free-656/block+1, with original
manager flags and released mutex ownership. Earlier saved-thread contexts,
time50050, ready Main100, input50868, loader66684, framebuffer04088000 and GPU
checks remain. No new allocation, service, pixel drawing or presentation occurs.
Selected instructions remain AOT, with existing PSP hardware/service/timing
models and fixed native VFPU helpers. There is no CPU interpreter/JIT fallback.

## Isolated checks

`scripts/Test-MatrixStorage.ps1` verifies the local ELF hash and generates the
two storage bodies plus original orthographic routine0891C08C (0x6C) in an
ignored isolated corpus. Four cases exercise all supplied/null combinations of
matrix and parameter inputs, reading default data from the original loaded
ELF. Each predicts full CPU/RAM/VRAM, verifies a natural return, and checks that
the future handler is still uncompiled and was not invoked.

The fifth case runs original0891C08C with its real480x272 constants, near/far
-65535/+65535, in a separate fixture. Its ordinary orthographic formula predicts
the complete matrix and all overlapping VFPU scratch lanes, including negative
zero in the depth translation. Exact full CPU/RAM/VRAM and natural return pass.
This also exercises the previous VBFY1 fix with actual source-negation prefixes.

The fixture initializes its own synthetic object pointer only in that isolated
runtime. It changes no native-startup state.0891C08C is not selected or executed
by the full318-body game probe, which still stops at its entry. Its isolated
success does not establish the parent initializer return in the game. The
fixture's host return sentinel replaces no library/game function.

The first318-body native checkpoint passes in
`local/reports/graphics-matrix-store-first.log`; all five isolated cases pass
in `matrix-storage-tests-first.log`. Neither run had a compiler/state failure.
Generated code, disassembly, game data and receipts remain ignored under `local/`.

Reproduce with `scripts/Test-MatrixStorage.ps1`, or run the complete continuation
using `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsMatrixStore
-IsoPath <your-ISO-path>`. The latter includes all earlier suites,24 angle cases,
18 tangent inputs, the AOT butterfly fragment and five matrix cases, then fresh
318-body generation/compilation and native execution. Its receipt is
`local/reports/graphics-matrix-store-full.log`: all prerequisite suites,24 angle
cases,18 tangent inputs/AOT butterfly fragment, five matrix cases, fresh318-body/
217-wrapper generation/compilation and actual native continuation pass.
Expected exit10 is the checked
missing-routine diagnostic, not gameplay success. The reviewed framework patch
from the previous milestone remains unchanged.

Next integrate original0891C08C into the native corpus and model its actual
return into08907D80. Source inspection shows the next global phase locks the
manager and requests393280 bytes through the existing original allocator.
That additional allocation, its ownership/accounting and later globals must be
modeled before claiming further native progress; no new allocation is executed
in this checkpoint. The future08A180FC handler also remains a separate dependency.
