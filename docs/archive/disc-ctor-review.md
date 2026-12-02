# Actual Disc constructor reaches aligned-buffer allocation — 2026-11-14

`scripts/Build-DiscCtorProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain and derives a separate 183-routine corpus. It adds the inspected
0x204-byte constructor at 0x088FBCDC through its return delay slot at 0x088FBEDC.
The earlier 182-routine mode retains its exact untranslated-constructor stop.
No new PSP service is implemented by this step.

The constructor's first path uses existing manager and mutex helpers, plus the
already translated record base constructor 0x0892FAE4 and detached-link helper
0x0892FA6C. These were checked in the actual corpus before adding anything else.
The constructor initializes root vtable 0x08AF1FDC, its inspected zero words and
flag bytes (offsets 12 and 13 one), and the offset-20 word to 0xFFFFFFFF.
Unwritten fields and padding are not assigned invented values.

It allocates a 64-byte mutex payload, constructs kind two/name 0x08A6A844,
attributes 0x300 and UID 0x2008, then stores its pointer at root+68. Guest count,
owner and work-area fields must show unlocked state; host registry address,
attributes/name and exact object/create/next-ID counts are checked. The earlier
Background mutex remains validated as a separate object.

Next it allocates a 64-byte payload for the first record (request size 0x34).
Actual base initialization clears its links and inspected fields, increments
the global serial counter exactly once and stores that new serial in record+12.
The caller replaces its vtable with 0x08AF3360 and clears record+44. Its null
parent leaves the older shared-root list and every earlier heap payload intact.

The constructor then calls untranslated allocator 0x08930D4C with size 0x30000
(192 KiB) and mode byte one. Initial inspection shows 64-byte alignment logic;
the complete helper must be reviewed before translating it. Exact stop:
PC 0x08930D4C, RA 0x088FBE68, SP 0x09FCB660, UID 0x103. The first buffer has
NOT been allocated. Neither a buffer pointer nor contents are fabricated.

Checks require the actual root/record/mutex allocation graph and distinct
payloads, allocator size/mode and record arguments, local temporaries, saved
constructor registers/return and the outer initializer/entry frames. Callee
registers and all unchanged FPR/vector bits and controls remain checked. A full
byte snapshot of Disc's residual stack is not claimed.

Compared with the previous checkpoint, the mutex and first record add 128 used
bytes and two blocks, giving 128 blocks/102960 used bytes. Compared with startup
before Disc allocation, the three distinct payloads total 400 bytes. Complete
manager lists/accounting and restored allocation mode remain checked.

This constructor has not returned and root publishing global 0x08AC96F0 remains
zero. The first record pointer's later publishing store, its buffer, second
record, later flags/helper calls and constructor return have not run. The
constructor's allocation-failure branches are untested. No initialized Disc
object or completed filesystem/file operation is claimed.

Nine other blocked full stacks/contexts and exact timed/vblank deadlines/order,
the stored Disc context, all older used heap payloads, complete activation and
pending UMD callback remain preserved. Time stays 4000, SoundMain stays delayed
to 4200, and no new switch or timer expiry occurs. The game-side readiness flags
remain zero. Earlier semaphore/kernel-mutex registry checks still pass.

Next: inspect the rest of 0x08930D4C and test its actual allocation/alignment
contract. Existing bounded PSP memory/scheduling/synchronization/media models
remain necessary. There is no interpreter/JIT fallback, guest file IO or asset
read, audio, rendering, title screen, gameplay or saves. Game files/generated
bodies remain outside Git; nothing is published.
