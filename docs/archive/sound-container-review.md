# Native sound container continuation — 2026-11-27

The SoundContainer profile adds complete original routine 0x08A2B480/0x22C,
ending with the return delay slot at 0x08A2B6A8. Its adjacent accessor at
0x08A2B6AC is excluded. Reproduce with
`scripts/Build-AvcodecLoadProbe.ps1 -SoundContainer -IsoPath '<own ISO>'`.
This 222-routine profile uses local/sound-container-native/ and retains 217
import wrappers. Original input hashes and all earlier prerequisites remain.

`-SoundContainerLinks` adds four complete helpers: link getter 0x08A2B368/8,
presence query 0x08A2B370/70, link setter 0x08A2B3FC/8 and cursor reset
0x08A2B45C/24. This 226-routine profile uses
local/sound-container-links-native/ and implies SoundContainer. Sizes include
return delay slots and exclude adjacent functions.

The earlier bounded allocation checkpoint is now checked at the original
container entry, before its body executes. Only after verifying that checkpoint
does the checker capture a new baseline for the continuation. From the inspected
instructions it predicts the six register saves in a 32-byte frame, the actual
container/head/tail loads and the complete CPU/RAM at the first missing link
getter, 0x08A2B368. This separates the allocator's bounded verification from
the container's exact instruction-derived prediction; it does not describe the
allocator snapshot as an independent prediction of volatile registers.

The existing sound-pool construction has two distinct sentinel nodes whose
record-link fields are zero. This is an initialized empty container, rather than
an absent container. The update still executes the original sentinel traversal
and cursor reset operations. Nonempty record traversal, virtual methods and
record deallocation require their own dependencies and tests.

The stronger profile requires two distinct nonzero sentinels, zero links at
both node+12 fields and a zero cursor before execution. From the inspected
empty branches, it predicts nine getter calls, two cursor resets, one setter
and one presence query. It retains the first getter's exact CPU/RAM checkpoint
before following those helpers. The final expectation covers the original
32-byte frame, nested reset/query frame stores, restored registers and the
cleanup arguments. The complete RAM must match; heap state is not exempted
from this new comparison. No active record or virtual-method path is exercised.

The temporary stack list's allocated sentinel remains live during this work.
Reconciliation eventually calls cleanup at 0x08A28FBC, whose inspected code first
calls 0x08A28F14 and then returns its sentinel to the allocator under the manager
lock. Construction alone does not establish that this cleanup executes or
restores the heap. No list data, branches or return values are overridden.
The clear helper spans 0x08A28F14/0xA0; the separate loop at 0x08A28FB4 is
excluded. Cleanup spans 0x08A28FBC/0xD0 through its return delay slot at
0x08A29088. It ultimately calls the native free routine at 0x08931530, which
is not in the current corpus. These dependencies need inspection and real
heap-release checks before claiming cleanup works.

PSP memory, kernel services and virtual time continue to use the existing host
models. Guest instructions use recompiled routines without interpreter/JIT
fallback. Live Windows keyboard sampling and active audio playback remain
outside these bounded startup probes.

The 222 run passed at PC 0x08A2B368, RA 0x08A2B4AC, SP 0x09FABD90, UID 0x109.
Its trace is local/reports/sound-container-first.log. The earlier real-allocation
and mutex checks passed at container entry, then the complete container-entry
CPU/RAM prediction passed. Virtual time and saved thread contexts remained
unchanged.

The 226 run also passed, reaching cleanup at PC 0x08A28FBC, RA 0x08926F74,
SP 0x09FABDB0, UID 0x109. Its actual sentinel addresses were 0x08B14530 and
0x08B14540. All nine getters, both cursor resets, the setter and presence
query executed as predicted. The retained first-getter checkpoint and final
whole CPU/RAM comparison passed; no heap or global changes were allowed by
the latter comparison. The trace is local/reports/sound-container-links-first.log.
Time stayed 16684 us; deadlines 16800, 17684 and 41684 us and every saved
thread context remained intact. The temporary sentinel at 0x08B83BF0 remains
allocated, and the controller object's global is still unpublished.

Both builds passed existing utility/storage/configuration/preferences, all
seven controller sample/scheduler/read/wait suites and keyboard-state
prerequisites. The checker headers compiled standalone with
`-Wall -Wextra -Wpedantic` without diagnostics. No new compile/runtime failure
occurred, and no shared service or scheduler implementation changed. No assets
were added to Git and nothing was published.
