# Initial non-callback UMD drive wait — 2026-11-14

The media build now also runs --umd-drive-wait with the same 153 AOT game
routines. It first verifies all earlier activation checkpoints and held-image
identity, then binds only the observed unsatisfied non-CB readable-mask wait.
The original activation mode retains its exact missing-wait endpoint.

Reviewed [PPSSPP sceUmdWaitDriveStat](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.cpp):
the wait validates its status mask/context and blocks when the requested state
is unsatisfied. This non-CB form does not process pending callbacks. No
implementation source was copied or linked.

The host supports only mask 0x20 while the verified-image activation request
is pending at a future deadline and activated remains false. Masks with no
waitable bits return 0x80010016; other valid/mixed masks remain unsupported.
Already-readable waits, completed/expired activation, missing/failed backend,
unknown owner, unsupported dispatch state, no next ready thread, invalid
continuation and diagnostic capacity all stop instead of supplying readiness.
This profile does not infer readability from an emulator's pre-mounted boot
defaults: this project's guest filesystem is still unfinished.

Added a distinct waiting_umd mask to thread state and a UMD handoff kind. The
real import wrapper stages a deferred switch with the caller's continuation
saved, then unwinds native guest frames before the scheduler commits it. Disc
is removed from running/ready state and retains mask 0x20 with no timeout. Its
saved zero return is for an eventual resumption; it has not returned past the
wait. No wake/completion/cancellation implementation exists yet.

Thread current/ready selection, start/status, semaphore/sleep wake guards,
timer expiry and handoff validation now account for this independent wait.
An active UMD waiter is a live non-dormant thread. It cannot be restarted or
released by an unrelated semaphore/sleep/timer operation. Conflicting states
stop before mutation. The new field is appended so older aggregate fixtures
retain their existing meanings.

Observed native transition: the eighth switch (sixth blocking switch) is Disc
UID 0x103 -> Decode UID 0x104. Disc's full continuation is saved at PC/RA
0x08902260, SP 0x09FCB6A0, v0=0, wait mask 0x20. Its pending callback 0x3003
still has count 1/argument 0x32, is untranslated/unexecuted and has not changed
game-side UMD status. Decode is selected but stops immediately at its untranslated
entry: No recompiled function registered at 0x08932BA4. No Decode instruction
has run. The switch is also appended to the validated switch-history record.

The remaining ready queue is 0x101/0x105/0x107/0x108. There are five blocked
threads: Disc's UMD wait, SoundMain's delay at 210, and the three existing
vblank waits at 16684. The activation record remains pending at 4000, activated
is false and virtual time remains zero. Thread timer serial stays 4; no expiry,
activation completion, callback delivery or filesystem operation occurs.

Native checks require the exact staged wait/context, selected Decode context,
all five full paused stacks/contexts, scheduling/history, old deadlines, queued
notification, zero readiness and 101-block/57872-byte startup heap. Tests cover
deferred enrollment/switching, non-CB notification preservation, live status,
restart/wakeup isolation, contradictory semaphore/timer/ready flags and failure
for unsupported masks, deadlines, contexts, backend/dispatch/idle states and
capacity. Refusal preserves CPU, pending notifications and wait state.

Remaining work: actual Decode/Data startup and a unified scheduler for UMD
activation plus thread deadlines. Activation completion must include real
filesystem-backed readiness before satisfying this wait. General UMD mask
queries, timeout/CB waits, cancellation and callback delivery remain unsupported.
There is no mounted/readable guest disc0:, asset read, audio, rendered output,
title screen, gameplay, saves or interpreter/JIT fallback.
