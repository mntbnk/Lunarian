# Actual SoundMain state-two polling — 2026-11-14

`scripts/Build-SoundState2Probe.ps1 -IsoPath '<your ISO path>'` runs the previous
regression chain and builds a separate 180-routine corpus. It adds inspected
state-two body 0x0892C46C/0x80 bytes and completion predicate 0x0891D690/0x7C.
The device getter at 0x0891D510 was already translated. The 178-routine probe
retains its exact untranslated state-two-entry checkpoint.

After the earlier 210-us timer resume, real game code enters state two. It
performs three calls to the device getter/completion predicate, using indices
zero, one and two from the actual table at 0x08A70084. The predicate uses the
existing device synchronization dispatcher and binary semaphore, then checks
the requested slot for completion state three. Actual slots remain state one
with word-zero 0xFFFFFFFF, so all three calls return false. Device counter stays
three. No request is serviced or marked complete by the host.

Semaphore counters rise from four earlier acquire/release pairs to seven of
each, proving all three predicates executed their synchronization path. The
single semaphore 0x4000 ends at count one, with no waiters, blocks or wakes.
The unchanged heap comparison includes the device slots and synchronization
objects. No new PSP HLE function or service behavior is added.

Because the aggregate completion predicate is false, the real state-two body
returns without advancing SoundMain's state word from two to three. Its
processor then requests DelayThreadCB(100). The call stops with Unsupported
timed wait callback/short-delay/idle state, at PC 0x08A2F7F8, RA 0x0892D978,
SP 0x09FC3EA0, UID 0x106. The state-two/helper frames have returned; the saved
processor return word is checked. A full byte comparison of SoundMain's residual
stack is not claimed here. Callee registers, GP/frame register, FCR31 and all
floating/vector bits and controls remain checked against its resumed context.

Checks require the 100-us argument, valid interrupt-enabled switch prerequisites,
callback-free SoundMain, no best-ready thread and the existing idle-sleep option
enabled. Thus this is the unsupported last-runnable **timed** wait case. The
preceding change handled last-thread sleep only. This second delay has NOT
committed: the original delay count stays one, SoundMain has no new deadline,
no handoff/idle boundary is staged and its stored resumed context is unchanged.
It remains running at the refused import. Virtual time remains 210.

All nine blocked full stacks/contexts and exact vblank deadlines/order remain
checked, along with Disc's wait mask and pending UMD activation/notification.
Only the original SoundMain delay has expired. Heap accounting stays 125 blocks/
102560 used bytes, and every used payload is byte-identical across the resumed
polling path. Earlier kernel/lightweight mutex checks remain intact.

Only pending requests at valid indices zero through two have been exercised.
Completed requests, invalid indices, the successful transition to state three,
device work and a second timed-wait resume remain untested. No success return,
completion state or fabricated timer/event is supplied to hide those gaps.

Next: independently test and add last-runnable timed-wait scheduling, respecting
the earliest existing timer and external UMD-event horizon. Existing PSP memory,
timing, scheduling, synchronization and media emulation remain necessary. There
is no interpreter/JIT fallback, mounted/readable disc0:, activation completion,
guest asset read, audio, rendering, title screen, gameplay or saves. Game files
and generated bodies stay outside Git; nothing is published.
