# Native allocation and partial constructor — 2026-11-16

Follow-up: `-ControllerConfig` now retains the actual sampling settings and
executes native field resets; `-ControllerUpdate` continues to the unbound PSP
language/button-preference query. Earlier profiles remain available. See the
[configuration review](controller-config-review.md).

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -WorkerConstruct -IsoPath
'<your ISO path>'`. It generates 206 unique game routines and 217 import
wrappers in ignored local/worker-construct-native. Earlier profile flags remain
available. Known disc/ELF hashes and corpus uniqueness are checked before build.

## Complete bodies added

| Body | Address | Size including return delay slot |
| --- | --- | --- |
| Initializer | 0x0891E60C | 0x84 |
| Derived constructor | 0x0891E530 | 0x4C |
| Base constructor | 0x0891DAD8 | 0x34 |
| Reset caller | 0x0891E500 | 0x30 |
| Configuration/reset routine | 0x0891DBCC | 0xD0 |

Each following instruction starts a separate function. The configuration/reset
body includes later calls that remain untranslated or unbound. No game body,
allocation, field setter or return result is replaced by a host implementation.

The real initializer locks the existing manager, saves the allocator mode,
requests 104 bytes with arguments 104/0/0, restores that mode and unlocks. Its
native allocator produces a 112-byte aligned payload. The manager partition
grows from 131 to 132 blocks; used payload grows 496368 to 496480 bytes and free
payload decreases by 128 (including the new split header). The actual object
address in this trace is 0x08B83B70; checks derive ownership rather than hard-code
that address.

Base/derived constructors initialize the original table pointer and fields,
including sentinel words and flags. Untouched payload bytes retain allocator
output. Reset then requests sceCtrlSetSamplingMode with argument one. No handler
is registered, so the call stops before producing a result. The constructor has
not returned and initializer global 0x08AC9CD8 stays zero: the object remains
partially constructed and unpublished. Later cycle/threshold and reset/update
operations have not executed. PC controller integration is separate future work.

## Validation and its limits

Read-only dispatch/chained-call observers verify the prior full worker/VFPU
checkpoint, the exact native allocation arguments and constructor chain counts.
The complete manager graph/accounting is validated, each old live block retains
its identity/size, and every old live payload byte remains unchanged.

Allocation writes are confined to manager control/list headers, the new payload
and this worker's owned stack. Caller-volatile integer registers may change;
callee-saved/thread state and all FPU/VFPU bits are checked. Allocator stack-spill
contents are not predicted word by word; ownership and ABI preservation are
validated. This does not prove all allocation-failure paths.

From the post-allocation snapshot, every subsequent constructor stack/object
store and every CPU bit is independently predicted and checked across all RAM.
Exact stop: sceCtrlSetSamplingMode at PC 0x08A2F6D0, RA 0x0891DBF0,
SP 0x09FABE60, UID 0x109. Other saved thread contexts remain unchanged.
Virtual time stays 16684; SoundMain 16800, metadata caller 17684 and DevModule
41684 remain pending. No timer is skipped to finish the object.

The first check failed because it assumed the saved getter result was a manager
pointer. Inspection of 0x089312C0 proved it returns the manager's mode bit.
Corrected that expectation and also verify restoration of the original mode
word. No native code or register was changed to make the test pass.
Failure/diagnostic evidence: local/reports/worker-construct-first.log and
worker-construct-abi.log. Corrected intermediate run: worker-construct-second.log.

Final regeneration/build/native checks pass: worker-construct-final.log.
The earlier 201-unit profile is rebuilt and passes its original initializer
boundary: worker-construct-init-regression.log. These are under local/reports.
Utility/capacity/metadata/callback suites pass in the builds. Full unchanged
audio chain not rerun; no dependency or framework patch changed.

Next: research and implement the required PSP controller configuration semantics,
then continue the actual reset/constructor path with explicit unsupported stops.
Do not publish the object before its original initializer does. PSP memory,
kernel/timer and device behavior remain host models. Game code remains AOT with
no interpreter/JIT fallback. Private inputs, generated bodies, binaries, logs
and storage stay ignored. Nothing published.
