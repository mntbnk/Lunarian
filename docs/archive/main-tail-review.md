# Native tail return and main state check — 2026-11-16

Follow-up: `-MemstickProcess` and `-MemstickRequest` now execute the device body
and startup helper, reaching the unsupported ms0: capacity devctl. Earlier
profiles remain available. See the [device review](memstick-process-review.md).

The next main-continuation profile executes three additional original game
bodies. It returns through the processing epilogue and reaches the memory-stick
device processor at0x088FEB8C. No new service, guessed result or host replacement
for a game function is introduced.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -MainReady -IsoPath
'<your ISO path>'`, using the existing toolchain and190-routine DevResume CSV.
The script verifies the known ISO/ELF hashes, runs utility tests, regenerates195
game units/217 wrappers, builds and checks the exact stop. Outputs and all game
bodies stay ignored under local/main-ready-probe.

| Profile switch | Game routines | Expected missing-code boundary |
| --- | ---: | --- |
| -MainProcess | 192 | 0x088F70F0 tail helper |
| -MainTail | 193 | 0x088F6B30 state predicate |
| -MainReady | 195 | 0x088FEB8C memory-stick device processor |

These switches select separate output folders and include their preceding
steps automatically. MainReady names this diagnostic continuation; it does not
certify readiness of PSP modules, saves or the device's processing services.

## Inspected bodies and observed behavior

Tail helper0x088F70F0 is0x88 bytes, ending at0x088F7174 with its return delay
slot; the next instruction begins another function. It locks the existing
object mutex, reads byte0x3A and unlocks. The real initialized byte is zero, so
native code branches to its epilogue. It restores its caller's saved registers,
then the outer processing routine restores the main caller's stack and registers.
This path is observed, not forced by a host edit to the flag.

The nonzero-byte path builds a status structure, calls existing string_length,
then imports sceUmdUser::0x87533940 and LoadExecForUser::0xBD2F1094. The first
already has a bounded implementation; the latter remains unbound. This path
was not executed here and is not claimed supported. Its original instructions
are included in AOT; an unprovided import retains its explicit runtime stop.

The caller next executes state predicate0x088F6B30, a complete0x60-byte body
ending with the return delay slot0x088F6B8C. Under a third lock/unlock pair it
tests object word0x10. The actual word is zero, so its original branch-likely
instruction sets the return value to one. Observers verify that result in the
full CPU before the following getter; the test never supplies it on the host.

Getter0x088FE4B4 is a complete four-instruction/0x10-byte body. It reads the
already constructed memory-stick root at global0x08AC9720 and returns its device
pointer. The native main caller passes that pointer to0x088FEB8C, which remains
untranslated. It stops before executing that processor.

## Validation

Read-only dispatch and chained-call observers validate the complete expected
CPU/RAM at processing, tail, predicate and device-getter entries. Final checks
predict all register bits and all main RAM, including exact overwritten stack
words across nested wrappers and restored caller frames. Saved contexts of
every thread remain unchanged. All three host/guest lightweight-mutex pairs
complete and leave recursion/workarea counts and ownership released.

The195-unit stop is exact: UID0x100, PC0x088FEB8C, RA0x088F0F18,
SP0x09FDFA00. Counter0x08AC9678 has incremented once; pending flags0x10E4 remain
copied into the object. Virtual time stays16684, SoundMain is still due16800
and DevModule remains parked until41684. This step does not add automatic CPU
instruction-time accounting or jump ahead to finish the loader wait.

Successful final regeneration/build/native checks and utility regressions:
local/reports/main-ready-final.log. The193-unit profile is separately rebuilt
and checked at its earlier predicate boundary:
local/reports/main-tail-regression.log. The first193-unit exploration also
passed exact CPU/RAM validation: local/reports/main-tail-first.log. No runtime
failure occurred in these runs. A log sentence was corrected to avoid calling
the predicate missing in the profile that now translates it. The unchanged full
audio chain was not rerun; no dependency or framework patch changed.

Next: inspect the complete memory-stick device processor0x088FEB8C and identify
which actual state path/services it needs. Keep media/module availability,
device processing and save behavior as distinct claims. Modules301/302 and
load-result resumption remain later execution work.

PSP memory, mutexes, thread/timer scheduling and hardware/services remain host
models. Game code executes AOT with no interpreter/JIT fallback. Private inputs,
generated game code, logs and binaries stay ignored. Nothing was published.
