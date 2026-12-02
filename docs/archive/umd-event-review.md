# Backed UMD activation event and real Disc resume — 2026-11-14

`scripts/Build-UmdEventProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain, ISO/event service tests and --umd-event using the same
180-routine corpus. No game body or fallback execution engine is added.

Reviewed [PPSSPP's activation, state-change and wait handling](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.cpp)
and [status bits](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.h).
Its mode-one request schedules a 4000-us state change. Completion wakes matching
drive waits without queuing another callback notification. The SDK-dependent
notification belongs to the earlier activation request. This is a reference
emulator timing profile, not new hardware timing evidence. No reference source
was copied or linked.

## Real read-only backing

LockedIso now exposes bounded reads (maximum 1 MiB) from the same held,
fully hashed image handle. The new read-only IsoVolume parses a restricted
ISO9660 layout: matching endian fields, 2048-byte blocks, bounded root and
directory extents, bounded records, one extent per file, volume sequence one,
and no extended attributes/interleaving or unsupported record flags.
Lookup accepts bounded uppercase relative components, rejects traversal and
host path syntax, and strips only the standard ;1 version suffix.

Before native activation can complete, it constructs this filesystem backend,
finds PSP_GAME/PARAM.SFO and UMD_DATA.BIN on the actual held ISO and reads their
metadata. The former must have the PSP parameter-file magic and the latter
the reviewed USA disc identifier. These are real file reads, not an unconditional
readiness stub. Missing/invalid metadata or backend errors prevent completion.
The root descriptor, range checks and supported layout have independent synthetic
tests; synthetic data is never used as the native game's disc.

This is a host-side read-only filesystem subset. Guest file descriptors,
sceIoOpen/read/seek, directory enumeration and a guest-mounted disc0: namespace
are NOT implemented by this step. No game asset has been read by guest code.
It supplies genuine filesystem-backed readiness for this activation checkpoint
without claiming general filesystem compatibility.

## Event and scheduler commit

The prior probe still stops at time 3990 with SoundMain's next delay staged for
4200 and UMD activation at 4000. A new explicit completion API checks the pending
mode-one request, its owner/wait/deadline and the real backing before invoking
the bounded scheduler event commit. It supports the observed single non-CB
readable waiter only; general masks, multiple-waiter ordering and reactivation/
ejection lifecycles remain unsupported.

Only after native frames unwind does the commit install SoundMain's timer for
4200, advance time to 4000 and wake Disc UID 0x103 from its 0x20 wait. Earlier
or equal thread deadlines, invalid states/contexts/PCs, disabled interrupts or
backend failure refuse. Disc's pending notification is allowed because its
wait was non-CB; it is neither delivered nor discarded. Activation becomes true
and its pending deadline clears after the successful commit.

SoundMain remains delayed until 4200; no sound/vblank timer expires at 4000.
Timer serial becomes 23, delay requests committed 20, delay expiries 19 and
idle resumes 20. The fourteenth actual guest-thread handoff, twelfth blocking
handoff, is SoundMain -> Disc. The restored Disc CPU must match its exact saved
wait continuation at 0x08902260 before executing recompiled code.

## Actual next stop

Disc executes its real next call and stops at missing import sceUmdUser::
0x87533940, identified in the reviewed reference as sceUmdReplaceProhibit.
PC is 0x08A2F508, RA 0x08902268, SP 0x09FCB6A0 and time 4000. It is not
sceUmdGetDriveStat (that service has a different NID). No replacement-prohibit
result is fabricated. Full live CPU comparison permits only the inspected
PC/RA changes, and the full Disc stack remains byte-identical.

Nine other blocked full stacks/contexts remain: SoundMain replaces Disc in
that set. Its new 4200 timer, three 16684-us vblank deadlines/order, five
sleepers, and every used heap payload remain checked (125 blocks/102560 used
bytes). Callback 0x3003 is still untranslated/unexecuted, count one/argument
0x32; game-side UMD status globals remain zero. No callback or guest file IO is
silently completed. Prior semaphore and mutex registry checks still pass.

Tests cover lookup/read and malformed path/endian/extent/layout/root records,
event ordering, no extra timer expiry, full CPU preservation, queued non-CB
notification preservation, duplicate event refusal, missing/failed backing,
invalid owner/request/wait/PC/stop/IRQ and earlier or tied thread deadlines.
The new mode also has a top-level assertion requiring its own final checkpoint.

Next: inspect the replacement-prohibit contract and subsequent actual Disc
calls. General UMD services, callback execution, guest filesystem integration,
later timing and last-thread vblank remain incomplete. No interpreter/JIT,
guest asset read, audio, rendering, title screen, gameplay or saves. All game
files/generated bodies remain outside Git; nothing is published.
