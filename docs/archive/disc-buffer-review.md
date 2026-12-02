# Actual aligned Disc buffers — 2026-11-15

`scripts/Build-DiscBufferProbe.ps1 -IsoPath '<your ISO path>'` derives a separate
184-routine corpus after running the preceding regression chain. Its one added
seed is allocator 0x08930D4C, size 0xB4, through the return delay slot at
0x08930DFC. The next function begins at 0x08930E00 and is excluded. Earlier
183-routine constructor mode keeps its exact missing-allocator stop.

The complete allocator was inspected. It rounds the requested size upward to
64 bytes, adds another 64 bytes, locks the existing manager, saves its allocation
mode, applies the requested mode byte, calls its real allocator, restores the
previous mode and unlocks. All these dependencies were already in the corpus.
It then advances the raw allocation to the next 64-byte boundary, including
advancing a full 64 bytes when already aligned. The byte before the returned
pointer stores the displacement minus one. This is game code, not a host
allocation replacement; no new PSP service is implemented.

Disc calls this allocator twice with size 0x30000 and mode one. Both buffers
are real, distinct 0x30040-byte manager payloads. Checks recover each raw pointer
from its marker, require a displacement of 1–64, 64-byte returned alignment,
the exact manager payload size and enough remaining capacity for 192 KiB.
Buffer contents are not declared zero or filled with fabricated asset data.
Only this native success path is exercised: non-multiple-of-64 sizes, allocation
failure, overflow, deallocation and alternate modes are not claimed tested.

Actual constructor code initializes the second detached record, increments the
serial counter twice in total and stores the record pointers at root+56/+60.
Both records have the expected vtable, serial and cleared links/fields; their
buffer pointers are at record+36. The root's mutex and prefix checks remain.
The constructor sets root+228 to one and root+232 to zero before calling the
next untranslated helper 0x088FBBE8 with (root, zero).

Exact stop: PC 0x088FBBE8, RA 0x088FBEAC, SP 0x09FCB660, UID 0x103.
Constructor locals, saved registers and outer initializer/entry frames remain
checked. Live s0 is the root and s1 is the second record. Callee registers and
unchanged FPR/vector bits and controls remain checked; a full residual Disc
stack byte comparison is not claimed. Later constructor fields are not assigned
invented defaults or claimed initialized.

Complete manager lists/accounting show 131 blocks and 496368 used bytes.
Compared with the previous checkpoint, one 64-byte record and two 196672-byte
buffer payloads add 393408 used bytes and three blocks. Compared with the
pre-Disc snapshot, six new allocations add 393808 used bytes. The manager mode
is restored and every older used payload remains byte-identical.

Nine other blocked full contexts/stacks and exact deadlines/order, the stored
Disc context, activated media and pending UMD callback remain preserved. Time
is still 4000, SoundMain remains delayed to 4200, and no new thread switch or
timer expiry occurs. Existing host/guest mutex and 61 semaphore-pair checks
remain in force.

The constructor has not returned. Global 0x08AC96F0 is still zero; no usable
Disc object or readiness result is supplied. Game readiness flags stay zero and
the UMD callback remains pending. Focused native execution passed:
`local/reports/disc-buffer-check.log`. A C++ type-deduction error in the first
test build was corrected before native testing; it did not produce a passing
binary. The build script accepts native exit 10 only after assertions pass,
because this is deliberately an incomplete execution milestone.

The next helper 0x088FBBE8 has also been inspected through its return delay
slot at 0x088FBCD8 (size 0xF4). The current zero second argument takes a path
storing root+248 zero and returning. Some other error-value branches call
unimplemented device control at 0x08A2F948; these have not executed.

Next: translate that complete helper, then check constructor return and object
publication before attempting readiness helpers. PSP memory, scheduling,
synchronization and UMD services still use bounded host models. There is no
interpreter/JIT fallback, guest file IO/asset read, audio, rendering, title
screen, gameplay or saves. Game files and generated bodies remain outside Git;
nothing is published.

The complete preceding regression chain and final new probe passed their
assertions: `local/reports/disc-buffer-probe.log`. An ad hoc outer command
incorrectly required LASTEXITCODE zero and reported a false failure after the
expected native exit 10. The build script's own check already accepts 10.
A focused repeat with the corrected outer guard confirms the expected status:
`local/reports/disc-buffer-exit-check.log`. No game-code assertion was relaxed.