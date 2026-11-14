# Actual Bgm0 processing reaches indirect idle handler — 2026-11-14

`scripts/Build-BgmProcessProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain and derives a separate 169-routine corpus. It adds the complete
inspected processing body at 0x0892A78C, size 0x34C through the return delay slot
at 0x0892AAD4. Earlier corpora retain their exact missing-entry checkpoints.

The synchronization dispatchers 0x08931F54/0x08931FBC and kernel mutex wrappers
were already translated. Their presence in the existing corpus was checked
before adding any helper. On the actual startup state, Bgm0 uses its existing
worker and mutex, locks/unlocks once, locks again, reads a zero work flag at
worker+196 and unlocks. With worker+36 zero and the inspected local predicate
still true, it selects the first entry of the table at 0x08ACA074.

The selected descriptor has adjustment zero, indirect-index zero and target
0x08929E1C. Real game code computes that target and passes the original worker
pointer. The test requires this descriptor and the initial empty-work state;
it does not choose a target or invent a return value for the indirect call.
The exact stop is No recompiled function registered at 0x08929E1C, PC equal
to that address, RA 0x0892A960, SP initial Bgm0 SP minus 64, UID 0x107.
The idle handler has not executed.

The entire live CPU is compared against the inspected instructions, including
all unchanged floating/vector state. The entire Bgm0 stack is compared against
its snapshot plus the actual entry/processor saves and residual synchronization
frames. Every used heap payload remains byte-identical. The heap still has
119 blocks/102272 used bytes; no worker data or queued work changes.

Kernel mutex operation counters increase from two startup locks/unlocks to four
of each, verifying two additional pairs. Both kernel mutex objects end with
count zero and owner 0xFFFFFFFF; guest-side mutex payloads also match their
snapshots. This uses the existing uncontended PSP mutex service model. No new
HLE function or substitute processing result is added.

Seven paused full stacks/contexts, ten switches/eight blocking switches and
ready queue {Background 0x101, Bgm1 0x108} remain checked. Bgm0 stays running
at the untranslated handler; Bgm1 has not executed. Virtual time remains zero,
Disc's notification and activation remain pending, and no earlier wait expires.

Only the initial empty-work branch has executed. Queued-work processing,
state transitions, copy/file operations, later waits/loops and Bgm1 remain
untested; untranslated callees still stop. Source inspection of 0x08929E1C
shows mutex-protected conditional flag handling followed by the existing sleep
wrapper, but that handler is deliberately outside this corpus and has not run.

There is no interpreter/JIT fallback, mounted/readable disc0:, activation
completion, guest asset read, audio decoding/mixing/playback, rendering,
title screen, gameplay or saves. Existing bounded PSP memory, synchronization,
scheduling and media service emulation remain necessary. Game files and
generated bodies remain outside Git; nothing is published.

Next: translate the inspected 0x64-byte idle handler at 0x08929E1C and verify
its real sleep path and mutex state before committing another thread switch.
