# Original graphics-object allocation and defaults

The `-GraphicsObjectDefaults` profile contains309 AOT bodies/217 import wrappers.
Three original bodies were inspected and selected with their delay slots:

| Routine | Address | Bytes |
| --- | --- | --- |
| Graphics-object initializer | 0891C270 | 0xF8 |
| Graphics-object constructor | 0891BD5C | 0x40 |
| Scalar/vector/matrix defaults | 0891BC40 | 0x11C |

Actual08AC9CB4 is null, so the initializer takes its original first-object path.
It requests640 bytes through the original manager under one real mutex pair.
The existing host mutex service checks ownership and changes the real modeled
workarea; no handler is rebound to force success. New stage-owned pre/post-import
observations check both full CPU contexts and complete RAM snapshots, including
held count1/owner109 and released count0/owner0. Unknown additional imports fail.
The semantic front-split prediction requires a single sufficiently large free
block. Original allocator flags and the manager lock-depth counter are restored.

Original0891BD5C invokes the already recompiled common base0892FAE4 and its
link helper0892FA6C. The base clears its actual empty links/fields, increments
the global object-ID counter08ACA1C8 and stores the new ID. The concrete
constructor writes its original vtable pointer08AF2314 and enters defaults.
No host constructor or fabricated object image substitutes for these bodies.

The original defaults write scalar constants, flags, an existing VFPU vector
and two4x4 identity matrices at object+90/+D0. The copied C720 quad uses the
current worker's previously initialized lanes120..123; the earlier native math
initialization established those zero lanes. They are not guessed hardware
power-on values. Full FPU/VFPU/control-state predictions cover the writes and
the matrix0 register changes. Framework storage mapping was checked against
the [primary PPSSPP VFPU register utilities](https://github.com/hrydgard/ppsspp/blob/master/Core/MIPS/MIPSVFPUUtils.cpp)
for vector/matrix register selection. The diagnostic predicts identity values
independently rather than reading the emitted matrices back as its expectation.

Generated `vmidt` statements call fixed-argument native VFPU semantic helpers
over the modeled PSP register file; the instruction stream stays AOT. They do
not invoke a CPU interpreter or JIT. These game-side RAM matrices are separate
from GE hardware matrix registers, which remain unchanged.

The defaults then request original0891B744 with object pointer and maskFFFFFFFF
(RA0891BD50). That body remains uncompiled, so this checkpoint stops inside the
constructor. The640-byte object is allocated and partially initialized but is
not yet published at08AC9CB4. Neither its constructor return nor the parent
initializer's later matrix/float stores are claimed complete.

The independent RAM prediction covers every initializer/allocator/constructor
frame, manager-list/header/accounting change, common-base field, ID increment,
scalar/flag store, copied vector and identity matrix. Complete final CPU/RAM/VRAM
must match. `inspect_manager` validates the full heap partition: one additional
block,640 more used bytes and656 fewer free bytes including its header. All
earlier arena blocks, publication and hook records are retained. Every saved
thread context, timer counter, ready Main100, input50868, loader66684, SoundMain
contention, current framebuffer04088000 and GPU register/list record is checked.

Fast307-body `local/reports/graphics-object-allocate-first.log` and309-body
`graphics-object-defaults-first.log` pass their first checked native runs, with
no compiler or native-state failure. The later run verifies intermediate
constructor/defaults entries as well as the new final boundary. Tightened the
local heap check to explicit before/after accounting before the fresh build.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsObjectDefaults
-IsoPath <your-ISO-path>`. Earlier `-GraphicsObjectAllocate` remains available.
The full latest profile passes all prerequisite suites, fresh309-body/217-wrapper
generation/compilation and actual native diagnostic exit10:
`local/reports/graphics-object-defaults-full.log`. Exit10 denotes the checked
missing-code boundary inside the unfinished constructor, not gameplay/rendering.
All generated code, inspection receipts and native logs remain ignored under
`local/`. No new host service, renderer, pixel writes or presentation was added;
existing PSP services/hardware state and diagnostic zero-charge execution
timing remain host models.

This verifies the observed first allocation and defaults path, not replacement,
failed allocation, the remaining constructor, or general VFPU instruction
compatibility. Next inspect/recompile0891B744, whose inspected prefix begins
vector subtraction and conditional floating-point setup. Later source-only
0891C270 publication and0891C08C calls must wait for a verified constructor return.
