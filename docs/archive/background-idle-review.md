# Actual empty Background queue reaches missing idle scheduling — 2026-11-14

`scripts/Build-BackgroundIdleProbe.ps1 -IsoPath '<your ISO path>'` runs the
preceding regression chain and derives a separate 178-routine corpus. It adds
the inspected processor 0x08931CD8/0x70 bytes, cleanup helper 0x08A28848/0xC8,
value lookup 0x08A2D350/0x2C and node lookup 0x08A2D2FC/0x54. The earlier
174-routine corpus retains its untranslated processor-entry checkpoint.

Actual game code initializes Background as before, enters its processing loop,
locks its existing lightweight mutex and calls the queue cleanup helper. Only
the occupied sentinel exists and its next pointer is zero, so cleanup returns
without releasing/removing a node. The value helper requests index zero. The
node lookup compares against the queue's zero count and returns null; the value
helper consequently returns zero. No host empty-queue result is substituted.

The processor stores that real zero result, releases its mutex, skips the
nonzero indirect job call and enters the existing worker sleep wrapper. The
wrapper obtains UID 0x101, finds Background's row 0x08ACA4B0 and changes byte
0x08ACA4CC from zero to one. It calls SleepThreadCB.

The actual stop is Unsupported wait scheduling state/idle/interrupts, at
the sleep import stub PC 0x08A2F820, RA 0x089327C8, SP 0x09FD5E90 (initial
Background SP minus 48), UID 0x101. Tests explicitly require enabled wait
switching, a valid interrupt-enabled switch call and no best-ready thread:
the ready queue is empty. Thus this is the current service model's unsupported
last-runnable-thread case, rather than an untranslated function or mutex issue.

Background has NOT slept. The refusal stages no handoff and does not overwrite
its saved initial thread context. It remains the running thread with the live
CPU at the refused import; its v0 still contains 0x101 from GetThreadId rather
than an invented success return. Its game-owned sleep flag has already changed
because actual game instructions ran before the call. These facts describe a
halted incomplete service boundary, not a coherent resumed/post-sleep state.

Checks cover the three live frames (entry/processor/sleep), saved returns and
callee registers, active UID/row-search arguments, FCR31/FPR/vector preservation,
queue/pool/mutex invariants and every heap payload predating Background startup.
The empty sentinel, bitmap and count remain intact, with no processed job.
Heap accounting remains 125 blocks/102560 used bytes. Background's residual
stack bytes are not claimed to have a full snapshot comparison.

All nine already blocked full stacks/contexts, exact SoundMain/vblank deadlines
and order, Disc wait mask, twelve committed switches and pending media state
remain checked. Virtual time stays zero; activation and its notification remain
pending. The mutex's host registration and unlocked guest state still agree.
No new HLE behavior or service success is added in this checkpoint.

Only the empty-queue path runs. Marked-node removal/freeing, populated-index
lookup, indirect job execution, job requeueing and post-wake processing remain
untested; their untranslated callees still stop if reached. This step does not
establish a host idle engine or correct ongoing game timing.

Next: implement and independently test parking the last runnable thread and
advancing to a real pending virtual event after native frames unwind. Preserve
deadline ordering and pending UMD activation/callback requirements; do not use
an unknown-code stop as permission to advance time. Existing timer-test support
does not yet provide this automatic idle transition.

Existing bounded PSP scheduling, memory, synchronization and media emulation
remain necessary. There is no interpreter/JIT fallback, mounted/readable disc0:,
activation completion, guest asset read, audio, rendering, title screen,
gameplay or saves. Game files/generated bodies stay outside Git; nothing is
published.
