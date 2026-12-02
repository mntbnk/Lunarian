# Native worker flag and VFPU setup — 2026-11-16

Follow-up: `-WorkerConstruct` now executes the initializer's real allocation and
partial constructor chain, stopping at unsupported controller sampling-mode
configuration. The 201-unit profile remains available. See the
[constructor review](worker-constructor-review.md).

Reproduce: `scripts/Build-AvcodecLoadProbe.ps1 -WorkerInit -IsoPath
'<your ISO path>'`. This includes preceding profiles and uses separate ignored
local/worker-init-native output. Known input hashes are checked;201 unique AOT
game routines/217 import wrappers are generated and built. The prior200-routine
metadata profile remains available.

Added the complete16-byte original function0x0892B02C through its return delay
slot0x0892B038. It masks argument a0 to one byte and stores it at0x08ACA0B4.
The following instruction begins another function. No host replacement or guest
flag edit is used; native execution stores the actual argument value one.

Worker109 then continues through its already-recompiled math-register setup.
The inspected generated instructions and selected context model predict these
physical VFPU lanes independently of the instruction runtime helpers:

| Physical lane(s) | Expected bits/value |
| --- | --- |
| 112 | 0x40C90FDB |
| 113 | 255.0 (0x437F0000) |
| 114 | 0x40490FDB |
| 115 | 0x3F22F983 |
| 119..126 | positive zero |
| 127 | 1.0 |

All other lanes and all VFPU control fields must retain their original bits.
The actual starting prefix controls are checked inactive. This validates the
observed translated sequence in the selected model, not general instruction/
hardware parity. Unspecified model lane poison is not a PSP power-on guarantee.

Read-only dispatch and chained-call observers first verify the earlier flag
entry with full CPU/RAM unchanged. Final checks cover all integer/FPU/VFPU bits,
all main RAM (only the expected global byte changes), every saved thread context
and pending timers. Exact next stop: missing initializer0x0891E60C,
UID0x109, RA0x089329A8, SP0x09FABEA0. Metadata caller100 remains parked17684,
SoundMain is due16800 and DevModule41684; virtual time stays16684. No scheduling
shortcut or automatic CPU instruction-time accounting added.

The next initializer body was inspected: it uses the existing allocator for a
104-byte request and calls constructor0x0891E530 before publishing its global.
That constructor additionally calls0x0891DAD8 and0x0891E500. These bodies remain
untranslated in this profile; no allocation/construction/publication result is
claimed. Next work is to inspect/translate this chain and check real heap and
object initialization, preserving the earlier timer ordering.

Native generation/build/state checks pass on the first run:
local/reports/worker-init-first.log. Prior200-unit profile is separately rebuilt
and passes its original flag-entry stop:
local/reports/worker-init-metadata-regression.log. Utility, capacity, metadata
and callback tests pass in both builds. No build/runtime failure occurred.
Only a source comment was clarified after the first run; no semantic change.
Full unchanged audio chain not rerun; no new dependency or framework patch.

PSP memory/kernel/timer services and VFPU register behavior remain modeled.
Game CPU code remains AOT without interpreter/JIT fallback. All game inputs,
generated bodies, binaries, logs and local storage remain ignored. Nothing
published.
