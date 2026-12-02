# Native empty collection pruning — 2026-11-27

`scripts/Build-AvcodecLoadProbe.ps1 -SoundCollectionPrune -IsoPath '<own ISO>'`
adds complete routine 0x08A2C230/0xC8 for a 235-routine profile. It includes the
return delay slot at 0x08A2C2F4 and excludes the separate loop at 0x08A2C2F8.
The profile retains 217 import wrappers, original input hashes and all prior
startup prerequisites. Generated outputs remain in ignored
local/sound-collection-prune-native/.

The actual first collection container has a nonzero sentinel, zero record link
and zero count. The original routine saves registers, follows the sentinel,
reads the zero link, and restores its caller without removing or freeing a
record. The checker retains the exact entry checkpoint from the previous
profile, independently predicts all four stack saves and the complete return
context, then checks whole CPU/RAM at the next record getter, 0x08A2BEA0.

The collection's modeled PSP mutex remains owned by UID 0x109 with count 1 and
object nesting 1. Existing lock entry/publication checks and all earlier real
temporary-allocation/free, exact heap-header and saved-thread checks remain.
No cursor, link, count, branch or return value is changed to select an empty path.

The next getter is a complete 0x18-byte body at 0x08A2BEA0. It loads the
sentinel and returns its first record link, including a branch-likely delay
load on the nonzero-sentinel path. A zero record link selects the caller's
third-container pruning routine at 0x08A2C5B0, followed by second-container
pruning at 0x08A2C680. Both complete bodies span 0xC8 bytes; their return delay
slots are 0x08A2C674 and 0x08A2C744, and their adjacent loops are excluded.

Nonempty pruning calls pool-membership and native-free helpers, changes links
and counts, and can require more manager locking. This startup test does not
establish those cases, contention, the eventual collection unlock or playback.
The existing PSP service/timing/memory models remain; there is no interpreter/
JIT fallback, new host service, live input binding or framework patch.

`-SoundCollectionSweep` adds the complete first getter 0x08A2BEA0/0x18,
third prune 0x08A2C5B0/0xC8 and second prune 0x08A2C680/0xC8 for a 238-routine
profile under local/sound-collection-sweep-native/. It requires the actual
remaining containers to have sentinel-only state and zero counts. An exact
getter-entry checkpoint is retained before following the caller's zero-record
branch. The checker requires the original third/second sweep order, arguments
and return addresses, then compares complete CPU/RAM at 0x08A2BEB8. No active
record is freed by these observed empty paths.

The 235 run passed at PC 0x08A2BEA0, RA 0x08927E64, SP 0x09FABDE0, UID 0x109.
Evidence: local/reports/sound-collection-prune-first.log. The 238 run passed at
PC 0x08A2BEB8, RA 0x08927F78, with the same SP/UID. Its third container and
sentinel were 0x08B18270/0x08B182C0; the second pair was
0x08B17FE0/0x08B18030. Evidence: local/reports/sound-collection-sweep-first.log.
Both retained the collection mutex, all previous heap/service checks, time
16684 us, deadlines 16800/17684/41684 us and every saved thread context.

`-SoundCollectionFinish` additionally compiles the complete second getter
0x08A2BEB8/0x18, producing 239 routines in local/sound-collection-finish-native/.
The actual zero record link selects the original unlock wrapper and method.
This stronger checker retains the second getter checkpoint and predicts
complete CPU/RAM before and after the actual Kernel_Library unlock import.
It then follows the inspected native epilogues through collection, sound-state
update, controller update/reset/constructor and initializer. The expected
initializer store publishes the already allocated controller object; neither
the return path nor the global is replaced by a host implementation.

The epilogue prediction reads saved registers from the independently predicted
stack image, including stores made by the update itself. It requires the actual
neutral input fields before selecting the no-shortcut controller tail. The
final whole CPU/RAM expectation includes restored FPR/VFPU state, both mutex
count/owner and object-nesting reset, controller publication and the worker's
next original call. This is a bounded initialized-empty path; it does not
establish active records, contention or repeated gameplay behavior.

The 239 run passed at PC 0x0891EAD0, RA 0x089329B0, SP 0x09FABEA0,
UID 0x109. The collection workarea count/owner and synchronization nesting
returned to zero. The original initializer stored controller object 0x08B83B70
into global 0x08AC9CD8 after its constructor/update returned. Complete final
CPU/RAM, both collection mutex service publications, all earlier heap checks,
time 16684 us, deadlines 16800/17684/41684 us and saved thread contexts passed.
Evidence: local/reports/sound-collection-finish-first.log.

All three full builds passed utility/storage/configuration/preferences, all
seven controller suites and keyboard-state prerequisites. Standalone checker
headers passed `-Wall -Wextra -Wpedantic` without diagnostics. There was no new
native compile/runtime failure, and shared service/scheduler/framework code
was unchanged. The earlier held-lock profiles remain separate checkpoints;
only the stronger finish profile expects the controller global to be published.

Next: inspect the complete next worker helper at 0x0891EAD0 and its own optional
object/deletion/allocation requirements before adding it. Only its opening
instructions were inspected here; no claim is made about completing it.
Game files remain untracked and nothing was published externally.
