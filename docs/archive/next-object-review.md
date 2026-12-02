# Next worker object initialization — 2026-11-27

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -NextObjectConstruct -IsoPath '<own ISO>'`.
The 241-routine profile adds complete initializer 0x0891EAD0/0xB0 and constructor
0x0891E724/0x44. Return delay slots at 0x0891EB7C and 0x0891E764 are included;
adjacent functions are excluded. The earlier 239-routine checkpoint is checked
exactly at the next initializer's entry before the new phase executes. All
profiles retain 217 import wrappers, input hashes and ignored local/ outputs.

The initializer checks global 0x08AC9CE4, conditionally destroys an old object,
locks the existing manager, saves its allocation mode, selects front allocation,
requests 160 bytes, restores the mode and unlocks. Its observed first-start
state must have no old object. The checker rejects an unexpected nonzero global;
it does not zero the field to skip destruction. Replacement/deletion and
allocation-failure behavior remain outside this checkpoint.

## Allocation and constructor checks

Before running, the checker predicts the new object at the sole free block's
front. At original constructor entry it validates the complete heap partition,
one additional 160-byte used block and 176 fewer free bytes including the split
header. Every old allocation identity and live payload must be preserved.
Changed bytes are confined to manager/block metadata, the new payload and the
owning worker's stack. The saved initializer frame and upper caller stack are
checked, as are restored allocation flags and the still-unpublished new global.

The new phase has its own exact manager mutex pre/post service checks and
requires one lock, allocation and unlock. The preceding temporary-list and
collection phases keep their original independent checkpoints and counts.
No service implementation, function return or game pointer is substituted.

Allocator caller-clobbered integer registers and HI/LO are checked as an ABI
boundary rather than independently predicted. The verified constructor entry
then supplies a baseline for a separate instruction-derived whole CPU/RAM
prediction. The constructor writes zero at +0x48, clears exactly +0x4C..+0x8F
using the existing recompiled byte-fill routine, and sets +0x90=0/+0x91=1.
It does not initialize the entire 160-byte payload. All other bytes must retain
their actual post-allocation values. Its caller publishes the pointer at
0x08AC9CE4 before entering configuration at 0x0891EA0C.

## Configuration boundary

`-NextObjectConfigure` adds complete 0x0891EA0C/0xC4 for a 242-routine profile.
It retains the exact configuration-entry checkpoint, predicts its register saves
and original first call at 0x08A0E960. The later configuration code calls routines
whose inspected arguments include 480x272 buffers; describing this as a possible
graphics path is an inference, not evidence of rendering support. Configuration
and graphics services must be inspected before implementing their requirements.
Neither a display, a successful backend nor completed graphics initialization
is claimed from construction or code generation.

PSP memory, kernel services and virtual time retain existing host models. There
is no interpreter/JIT fallback or live keyboard binding. Next-object processing
does not replace the successfully published controller object.

## Evidence and next dependency

The 241-routine run passed at PC 0x0891EA0C, RA 0x0891EB60, SP 0x09FABE80,
UID 0x109. The actual old global was zero; the native 160-byte allocation was
0x08B83BF0. Heap conservation, all old payloads, allocation/service/stack bounds
and the constructor's exact CPU/main-RAM prediction passed. The original caller
published that object to 0x08AC9CE4. Evidence:
local/reports/next-object-construct-first.log.

The 242-routine run also passed at PC 0x08A0E960, RA 0x0891EA24,
SP 0x09FABE70, UID 0x109. The retained configuration entry and exact three
stack saves/next-call context passed. Evidence:
local/reports/next-object-configure-first.log. Both runs retained controller
publication, earlier heap/mutex checks, all saved thread contexts and modeled
time 16684 us with deadlines 16800/17684/41684 us.

Both full builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Standalone checker headers
passed `-Wall -Wextra -Wpedantic` without diagnostics. No new native compile or
runtime failure occurred. Shared services, scheduler and framework files were
unchanged in this increment. The external framework checkout remains at
f6e7d41 with an existing modified src/elf32.cpp; this work did not alter it.

Only the opening of the next dependency was inspected. Its first-initialization
branch calls import 0x08A2F698, sceGe_user NID 0xE47E40E4. The pinned framework's
src/nid_registry.cpp labels it sceGeEdramGetAddr, also confirmed by the primary
[PPSSPP GE source](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceGe.cpp).
That import has not executed in these profiles. Case-insensitive searches of
the framework src/include and project scripts found the name-registry entries
but no service handler for this NID. The framework does have EDRAM/VRAM backing
and alias handling in guest_memory.cpp; their presence alone does not establish
this game's graphics compatibility. These tests compare main RAM, not VRAM.

Next: inspect the complete dependency and actual initialization flag, then audit
the GE/EDRAM service and rendering requirements against existing framework code
before binding any graphics service. No graphics operation or backend availability
is reported successful by these construction checkpoints. Game files remain
untracked and nothing was published externally.

Follow-up: the bundled VCS profile does contain GE processing and DX12/software
rendering outside the reusable core searched above. See
[the GE startup/backend assessment](ge-startup-review.md) for the inspected
interfaces, coupling and FFIV-specific validation still required.
