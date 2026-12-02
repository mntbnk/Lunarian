# Native orthographic return and command-buffer allocation

The `-GraphicsOrthographic` profile selects320 AOT bodies/217 import wrappers.
It adds original orthographic setup0891C08C (0x6C bytes) and cursor query08A0F414
(0x3C), including delay slots. The orthographic routine now runs in actual
startup, in addition to its earlier isolated test.

Original480x272 constants and near/far -65535/+65535 produce the predicted
orthographic matrix at the published object's+D0. Full CPU/FPU/VFPU/control/
RAM/VRAM checks preserve its negative-zero depth translation and scratch lanes.
The original object initializer restores its saved registers and32-byte frame
and returns to08907D80. Its concrete constructor and parent initializer are
now complete on this observed first-object path.

The larger graphics-global initializer then calls the original manager lock,
retains/restores its allocation flags, and requests393280 bytes through the
existing original allocator. A single front split creates one used block and
one remaining free block. Independent header/link predictions and full heap
partition checks require used+393280, free-393296 including the16-byte header,
and block+1. The actual manager mutex workarea is checked at entry and return:
count1/owner109 while held, count0/owner0 after release. Lock depth returns to0.
No allocator handler is replaced and no allocation result is manufactured.

Original stores retain the raw pointer and its64-byte-aligned address in the
original globals. Both196608-byte command capacities fit within the allocation
after alignment. The original GU list start uses context4, points its record at
the real aligned buffer and records capacity0x30000. Its one actual PSP
interrupt-suspend/resume pair protects context selection. Entry/return CPU/RAM
and the modeled enable state are checked for both calls. Context4 takes the
original branch that returns without enqueueing a GE list or running defaults.

Original cursor query08A0F414 receives null for its optional remaining-capacity
output and returns the current buffer pointer. Its caller writes original words
D2000003,9D000200,9C000000 and advances the caller's global cursor by12 bytes.
The context record cursor itself is still at the buffer start: the next original
setter08A0F450 has not run. That is the natural boundary, A0=aligned+12,
RA08907E48. No words from this new context have been submitted to or executed
by the GE; framebuffer pixels/presentation remain unchanged.

`GraphicsOrthographicChecks` builds all expectations from the preceding
independent CPU/RAM image before execution. It checks orthographic entry,
allocator entry, GU context entry, cursor-query entry, four owned import
entries/results and exact final CPU/RAM/VRAM. Unknown or out-of-order imports
fail. Existing services perform their normal work; observers only verify it.
The previous object phase hands off observation ownership at actual0891C08C,
preserving its earlier counts while the new phase accounts for its own lock,
allocation and interrupt calls. Exact outer object/arena heap totals now include
the additional393280-byte payload and16-byte header, not a relaxed bound.

Earlier object/arena publication, callback pointer, saved-thread contexts,
time50050, ready Main100, input50868, loader66684, latched framebuffer04088000,
and GE register/list state remain checked. PSP synchronization and interrupt
masking here are stateful host service models, not Windows hardware interrupt
control. PSP memory/timing/hardware state models remain. Selected game
instructions are AOT with native VFPU helpers; no CPU interpreter/JIT fallback,
renderer, new service binding or guest-state shortcut was added.

The matrix test suite now also generates original08A0F414. Four additional cases
cover null output, a distinct remaining-capacity output, and outputs aliased to
the context's cursor/base fields. Predictions retain the original write-before-
reload behavior; a cursor-field alias changes the returned value accordingly.
All nine matrix/orthographic/cursor cases pass exact full CPU/RAM/VRAM and
natural returns. This is isolated coverage of additional branches; native
startup currently exercises only the null-output query.

First319-body `local/reports/graphics-orthographic-first.log` passes through
context4 start to missing08A0F414. First320-body
`graphics-command-header-first.log` passes through query/header stores to
08A0F450. `matrix-storage-cursor-tests-first.log` records nine passing isolated
cases. No compiler or state-check failure occurred. All receipts, generated
game code and disassemblies remain ignored under `local/`.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsOrthographic
-IsoPath <your-ISO-path>`. It runs earlier suites,24 angle cases,18 tangent
inputs/AOT butterfly fixture and nine matrix/cursor cases, then regenerates,
compiles and runs the actual320-body continuation. Its receipt is
`local/reports/graphics-orthographic-full.log`: all prerequisite suites,24 angle
cases,18 tangent inputs/AOT butterfly fixture, nine matrix/cursor cases, fresh
320-body/217-wrapper generation and compilation, and native continuation pass.
Exit10 means the checked missing
setter, not gameplay success. The previously reviewed framework patch is
unchanged. Next08A0F450 is a privately inspected0x10-byte cursor setter; after
its return the caller proceeds to original buffer configuration, which needs
its next native state model. No setter return or later list contents are claimed.
