# Native temporary-list release — 2026-11-27

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -SoundListCleanup -IsoPath '<own ISO>'`.
This profile adds complete clear 0x08A28F14/0xA0, cleanup
0x08A28FBC/0xD0 and manager free 0x08931530/0x180 bodies to the previous
226-routine corpus. The result has 229 routines and 217 import wrappers.
Generated code and logs remain under ignored local/sound-list-cleanup-native/
and local/reports/. Original executable/disc hashes are checked.

The bodies include every return delay slot and exclude their adjacent functions.
The free routine ends at 0x089316AC, before the separate diagnostic routine at
0x089316B0. Its valid-pointer path unlinks the used block, inserts it into the
free list, updates byte totals and coalesces adjacent free blocks through
existing recompiled block-link/unlink helpers. Invalid-pointer/error paths are
not established by this startup test.

## Checkpoints

Before cleanup executes, the previous empty-container checkpoint still requires
complete predicted CPU/RAM and the exact helper call counts. Cleanup receives
the real stack-list address and flag 2. Clear removes no active nodes because
the sentinel's link is zero. The destructor frees the sentinel under the
existing manager mutex, clears list+8 and skips freeing the stack-list object
itself because flag bit 0 is clear. No successful free is manufactured.

The new checker independently predicts complete CPU/RAM immediately before
the real free call, including both cleanup/clear frames, the lock-frame store,
manager nesting counter, mutex owner/count and the actual sentinel argument.
Existing pre/post service checks verify both mutex acquisitions and releases
over the allocation-and-free sequence. An unexpected import still fails.

After cleanup returns and reconciliation restores its registers, the checker
requires the full heap partition to equal its pre-allocation partition: every
block address, size and used/free identity, total used/free bytes and block
count. All old live payloads and the caller's upper stack must survive. The
manager's complete 64-byte header and every original block's 16-byte header
must also match the pre-allocation bytes exactly. The
temporary sentinel link must be zero. Memory differences are confined to heap
metadata, the released 16-byte sentinel and dead 16-byte split header, and the
owning worker's stack. Allocation flags and unrelated globals must be retained.
This checks a real release/coalesce path, rather than only a successful return.

The allocator's caller-clobbered integer registers and HI/LO are checked through
an ABI boundary rather than independently predicted. Callee-preserved state,
complete FPU/VFPU state, stack restoration and the next call's defined arguments
remain checked. The subsequent container pass then has a separate exact
CPU/RAM prediction from that verified boundary.

## Continuation and limits

The outer sound-state update calls the same empty container again after
reconciliation returns. This pass uses six link getters, one reset and one
setter, with no presence query. It then prepares its original float constants
and requests record iteration at 0x08A2B6B4. The first and second container
passes keep separate observation counts and snapshots.

Nonempty list removal, repeated gameplay allocation/free cycles, invalid frees
and active sound playback remain outside this checkpoint. PSP memory, services
and virtual time still use host models. Guest instructions use recompiled
code without interpreter/JIT fallback; live keyboard sampling is still separate.

## Evidence

The first 229-routine run passed at PC 0x08A2B6B4, RA 0x0892703C,
SP 0x09FABE00, UID 0x109. Sentinel 0x08B83BF0 was released; the full original
heap partition and old live payloads were restored, the stack list link was
cleared, and the caller's saved stack/registers survived. Exact pre-free CPU/RAM,
both lock/unlock pairs and both container passes passed. Time remained 16684 us
with deadlines 16800, 17684 and 41684 us and all saved contexts retained.
Evidence is local/reports/sound-list-cleanup-first.log. The final native rebuild
adds exact original heap-header restoration checks and also passed at the same
boundary; its log is local/reports/sound-list-cleanup-final.log.

The full build passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Initial standalone-header
checks reported two misleading-indentation warnings in the new checker; both
were corrected before the native run. The final standalone checker compilation
with `-Wall -Wextra -Wpedantic` passed without diagnostics. There was no new
native compile/runtime failure. Shared host services and scheduler were unchanged.

Next: inspect and add complete iteration routine 0x08A2B6B4/0x64, whose actual
zero-cursor input is now known, then follow the outer update's next original
branch. This does not establish active record iteration or playback.
