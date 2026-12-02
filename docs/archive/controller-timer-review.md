# End-of-vblank sampling and timer ties — 2026-11-17

Update: a [joint read-service transition](controller-joint-review.md) now handles
one blocked reader alongside timer expiry. The clock-only helper described below
continues to refuse controller waiters, so callers must choose the joint path.

Run `scripts/Test-ControllerSamples.ps1`, or the ControllerInput native build
which runs all five controller suites. No controller backend is enabled in the
game by this increment.

## Phase correction from actual source

The earlier isolated clock reused the diagnostic display-start phase. Closer
inspection of pinned PPSSPP exposed an incorrect assumption in that model:
[Core/HW/Display.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HW/Display.cpp)
calls __CtrlVblank from DisplayFireVblankEnd, not DisplayFireVblankStart.
[sceDisplay.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceDisplay.cpp)
models a0.818ms blank interval and releases display waiters at the beginning.
[sceCtrl.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp)
performs cycle-zero sampling from that end callback. No reference code was
copied or linked; hardware parity remains unproved.

The controller clock now offsets the existing diagnostic begin cadence by818us.
Display scheduling remains unchanged: its first boundary is16684. Controller
sample deadlines are17502,34185,50868,67552,84235,100918. A display waiter at16684
and a software timer at16800 must run before the first sample. The boot phase
origin and microsecond rounding remain explicit project policy; this is not a
complete model of display interrupts, CPU costs or calibrated PSP hardware.

Tests and golden sample bytes were updated to the corrected sample phase,
including the waiting-reader fixture's17502 timestamp. Earlier review/log
timestamps describe their historical versions. The first tie draft passed its
own tests using the old phase; source inspection caught that conceptual error
before commit, and the phase was corrected rather than hiding it behind passing
tests. Evidence: controller-timer-ties-first.log and controller-timer-phase-first.log.

## Coordinated ordinary timer expiry

ControllerSamplingClock::sample_idle_with_timers supports ordinary thread timers
whose earliest deadline exactly equals the sample deadline, after native frames
unwind. ThreadServices' existing idle-timer path validates its complete transition
and invokes an optional before-commit callback before changing scheduler state.
That callback must be atomic on failure and cannot change scheduler/CPU/RAM.
The clock callback appends the supplied sample and advances only its own phase.
The scheduler then expires due timers and selects a thread using its existing
FIFO/priority rules. No guest code runs between sample delivery and timer release.

This sample-before-continuation order is explicit policy for an ordinary delay
coinciding with a sample. The display-start waiter is now a separate earlier
event; this change does not claim generic PSP timer-tie hardware ordering.
Earlier or later thread timers, invalid sample configuration and external events
at or before the sample deadline refuse without partial changes. Unknown stops,
callbacks, corrupt contexts/order and unstarted threads also refuse. A pending
controller reader is deliberately rejected: its wake must compete with all other
ready threads, which requires a separate joint transition.

## Verification and limits

The new fifth suite verifies coordinated sample/timer commit, a native timer
continuation reading the just-delivered record through the real buffered HLE,
duplicate refusal, equal timer FIFO/priority selection, twelve atomic-refusal
conditions, and that a commit callback is not invoked before scheduler preflight.
It also verifies display start16684 and the intervening16800 timer run without
prematurely inserting a sample. Existing ring/read/wait suites use the corrected
phase and pass, including exact serialized timestamps and restored reader CPU.

Logs under local/reports: controller-timer-native-final.log and
controller-timer-scheduler-regression.log. The211-routine/217-wrapper native
startup regression and nine old scheduler suites pass. Old suites retain some
pre-existing warnings in unchanged files; focused controller suites compile
with warnings enabled. Full unchanged audio suites were not rerun.

Next: joint priority selection when the same boundary also wakes a blocked
controller reader, remaining last-thread/running-thread wait cases, and a real
PC input source. No game import is newly bound, fixture sample inserted into
the game, framework patch, dependency, interpreter/JIT fallback or publication.
