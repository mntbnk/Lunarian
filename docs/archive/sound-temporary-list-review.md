# Native sound reconciliation and temporary list — 2026-11-22

## Reproduce

Use `scripts/Build-AvcodecLoadProbe.ps1 -SoundReconcile -IsoPath '<own ISO>'`
for the 220-routine checkpoint at the list constructor. Use
`-SoundTemporaryList` for the 221-routine profile that includes the constructor.
Both imply the earlier native prerequisites, check the pinned disc/executable
hashes and retain 217 import wrappers. Generated code and reports stay in
separate ignored folders under local/.

## Original code and checkpoints

Added complete original reconciliation body 0x08926D00/0x2AC, including its
return delay slot at 0x08926FA8. It saves registers in an 80-byte frame, sets
F20/F22 to positive zero and requests a temporary list with count zero. The
220 profile stops at 0x08A28DCC, RA 0x08926D4C, SP 0x09FABDB0, UID 0x109.
The independent full CPU/RAM prediction includes each stack store, the
preserved FPU/VFPU state and both constructor arguments. The entry checkpoint
from the earlier profile also remains checked through read-only observation.
This run passed; evidence is local/reports/sound-reconcile-first.log.

Added complete temporary-list constructor 0x08A28DCC/0x148, ending with its
return delay slot at 0x08A28F10. A zero count skips the optional pool but still
creates a sentinel. It locks the existing native allocator, saves its allocation
mode, selects front allocation, requests 16 bytes, restores the mode, unlocks,
initializes the sentinel and links it into the stack list. Existing recompiled
allocator and lock routines handle these calls; no new host allocation service
or substitute constructor is installed.

## Allocation verification and its limits

The stronger checker requires the exact predicted constructor-entry CPU/RAM.
It records one lock, one real 16-byte request and one unlock with the original
return addresses. Before execution it predicts the node from the sole free
block's front. After execution it validates the complete heap partition, one
additional used block, 16 added used bytes and 32 fewer free bytes including
the split header. All old allocation identities and live payloads must survive.
Allocation flags must be restored. The empty list and new sentinel must have
their defined fields initialized correctly.

The final comparison allows allocator-written heap metadata, the new 16-byte
payload and the owning worker's stack. Every differing byte outside those
regions fails. The final CPU comparison checks preserved registers, complete
FPU/VFPU state, stack/return addresses and the next call's defined arguments.
Caller-clobbered integer registers and HI/LO are not independently predicted
across the allocator. Therefore this is a heap/ABI/write-bound check after
allocation, not an exact prediction of every final register or stack byte.
Earlier checkpoints retain their complete CPU/RAM comparisons.
The caller's stack above the new 16-byte list must also match its earlier
prediction exactly, preserving reconciliation's saved registers and older frames.

The first 221 run failed in the checker: its single-import assumption treated
the allocator's real mutex lock as if it were another controller read. The
checker now permits only the two expected manager mutex imports in this phase,
checks their actual arguments and return addresses, predicts their count/owner
writes, and compares whole CPU/RAM immediately after each service. It still
rejects any unexpected additional import. The service implementations were
unchanged; no missing operation was replaced with a success result.

The next call is the original container routine at 0x08A2B480. The temporary
list is still live while reconciliation is incomplete. Cleanup has not run;
do not claim it is leak-free from construction alone. Active record processing
and audio playback remain unverified. PSP memory, timing and services retain
their existing host models; there is no interpreter/JIT or live input fallback.

## Evidence

The corrected 221 run reached PC 0x08A2B480, RA 0x08926D74, SP 0x09FABDB0,
UID 0x109. It allocated sentinel 0x08B83BF0; heap conservation, previous payloads,
write bounds, preserved CPU/FPU/VFPU, constructor entry and both mutex imports
passed. Time remains 16684 us, with deadlines 16800, 17684 and 41684 us intact.
The controller object is still unpublished while its constructor is unfinished.
The initial failure is retained in local/reports/sound-temporary-list-first.log;
the corrected native rebuild is sound-temporary-list-mutex.log. A final native
rebuild adds the stricter upper-stack guard and passed at the same boundary;
its log is local/reports/sound-temporary-list-final.log.

Both complete build invocations ran the utility/storage/controller/preferences,
seven controller suites and keyboard-state prerequisites. After the checker
fix, only the native executable was rebuilt because those shared implementations
were unchanged. The standalone checker header also compiled with
`-Wall -Wextra -Wpedantic` without diagnostics. Cleanup and nonempty lists remain
outside this checkpoint's verified scope.
