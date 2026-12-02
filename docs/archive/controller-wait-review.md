# Bounded controller read wait and wake — 2026-11-17

The fixture timing below records the initial implementation. The subsequent
[sampling phase correction](controller-timer-review.md) moves the first sample
and reader wake to17502; the wait contract is unchanged.
The later [joint event path](controller-joint-review.md) also handles timer expiry
at that boundary and tightens retained-address/count validation.

Reproduce with `scripts/Test-ControllerSamples.ps1`. Its fourth suite now covers
an actual controller wait/handoff/delivery/wake sequence in synthetic native
fixtures. The ControllerInput build also runs this suite. The game host still
does not enable the new controller backend or receive fixture samples.

## Distinct wait ownership

ThreadServices now has a controller WaitKind and a separate waiting_controller
flag, counted in its thread-state validation. It is not represented as sleep,
semaphore or timer state. Current/ready selection, start/activation, timer
transitions, handoff completion and unrelated wake guards recognize the flag.
WakeupThread cannot add a wake credit or resume a controller waiter; semaphore
wake cannot resume it either.

ControllerReadServices optionally owns a shared ThreadServices reference. With
that integration enabled, a positive read of an empty buffer can stage one
pending reader if another thread is ready and the existing scheduling/context
preflight passes. It retains owner UID, output address, requested count and the
complete saved CPU. The native caller unwinds before complete_handoff selects
the peer and marks the owner as waiting for controller input. No buffer bytes
are written and the guest reader does not run with an invented successful read.
The temporary zero return register in the saved blocked context is replaced by
the real result on wake. This follows existing wait-staging conventions.

The controller preflight reuses the stricter timed-result validation without
scheduling a timeout. Its conservative time/counter limits remain explicit
refusals. No scheduler object means the old empty-read unsupported stop remains.
Only one pending read per backend is supported; another consuming read refuses
while its wake is pending, preventing it from stealing the delivered record.

## Delivered-record wake

Re-inspected pinned PPSSPP [sceCtrl.cpp sampling wake path](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp),
which wakes a waiting reader with one record. No reference code was copied or
linked. Hardware parity remains unproved.

complete_idle_wait supports the case where the peer has staged a last-thread
DelayThread wait and one sample has just been delivered at current virtual time.
Preflight validates that sample, the retained destination/count and saved reader
CPU, distinct controller wait ownership, pending peer delay, callback/interrupt
permission and every thread/timer state. It then publishes one16-byte masked
record, consumes it, commits the peer's original delay and resumes the reader
with return value1. No timer is skipped; the peer keeps its original deadline.
The single-virtual-CPU event model must serialize delivery and wake so this
preflight cannot be invalidated by concurrent host event mutation.

Unsupported, stale or inconsistent completion leaves CPU/RAM, buffer and wait
ownership unchanged. Duplicate completion cannot publish again. Accumulated
multiple unread records deliberately refuse this bounded wake rather than
guessing which pending sample to deliver.

## Verification

The end-to-end fixture runs its read through Runtime::run, confirms no switch
inside the native body, completes the controller handoff after unwind, runs the
peer into an actual DelayThread service, delivers a sample at16684, and wakes
the reader. Exact CPU/RAM, record bytes and return1 are checked. The peer remains
delayed until66010 with its timer order intact. The reader's registered native
continuation then executes and observes the expected result and record.

Twelve wake-refusal cases and five unsafe-stage cases pass, including absent/
extra samples, bad destination/count, changed saved CPU, callbacks/IRQ guards,
invalid owner/deadline, unknown stops and missing ready peers. Additional checks
cover duplicate completion, pending-sample theft, generic wake credits and
semaphore wake isolation. Existing ring, clock and available-buffer suites pass.

First wait-suite compilation failed because the fixture captured its owner in
a lambda while the framework requires a plain function pointer. Reworked the
fixture to use a capture-free body and explicit active-fixture pointer, matching
other native harnesses. No framework workaround was added. Logs under
local/reports: controller-wait-initial-regression.log, controller-wait-first.log,
controller-wait-second.log, controller-wait-services-final.log and
controller-wait-native-final.log.

Nine existing scheduler suites pass: priority handoff, thread wakeup/delay,
idle delay/sleep, vblank, UMD wait, exit status and semaphore services. Evidence:
controller-wait-scheduler-regression.log. Those older suites emit some existing
warnings in unchanged files; new focused controller suites compile with warnings
enabled and pass. Native211/217 startup regression also passes its original
missing-read boundary. Full unchanged audio suites were not rerun.

## Remaining limits

Last-thread empty reads, multiple pending readers, waking while another thread
is executing, simultaneous sample/timer ordering, cancellation/thread exit,
negative variants, latch/cycle-cost modeling and a real PC input source remain
unsupported. This is tested wait machinery, not enabled controller support in
the game. PSP memory, timing and services still use host models; no interpreter
or JIT fallback, dependency, framework patch or publication was added.
