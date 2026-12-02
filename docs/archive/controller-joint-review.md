# Joint controller-reader and timer event — 2026-11-17

Update: [last-thread read staging](controller-idle-read-review.md) now extends
this transition to an empty reader with no ready peer. The native backend
remains disabled until input-source integration.

Run `scripts/Test-ControllerSamples.ps1`. Its sixth suite now tests a blocked
reader and ordinary timers becoming ready at one sample boundary. ControllerInput
also runs these tests, but the native game host still does not bind the controller
backend or receive fixture input.

## One ready-queue decision

ControllerReadServices::sample_and_resume_idle handles a supplied sample while
the last running peer's DelayThread is staged and one controller reader is
blocked. It verifies that the clock and read service share the same sample buffer,
the buffer is empty, and the retained destination/count still match the original
read's argument registers and complete saved CPU. Earlier external events and
unsupported sample configuration remain refusals.

ThreadServices::resume_idle_at_controller_event validates the owner, reader,
all thread states, callbacks/IRQ permission, pending wait, timer orders, return
PCs and event time before publication. Any timer before the sample deadline
refuses; all timers exactly at that deadline participate. Multiple controller
waiters remain unsupported. The peer's own delay may also expire at this event.

The sample buffer's allocation-free append_for_waiter operation records and
consumes one new sample together, retaining it in historical storage. Old plans
become stale. It refuses to discard pre-existing unread records. The clock then
advances its end-of-vblank phase; the service writes one16-byte masked record
to the original reader destination and completes the retained request.

The scheduler marks the reader ready with result1, expires every due timer and
selects the highest-priority candidate. Publication occurs before any guest
continuation runs, including a timer continuation that outranks the reader.
When a timer wins, the reader keeps result1 and remains ready; it is not falsely
reported as running. The delaying peer retains its original deadline unless it
also expired at this boundary. Self-selection follows the existing counter
policy and is not counted as a thread switch.

Equal-priority policy is explicit: enqueue the reader first, then expired timers
in existing timer order. Higher-priority candidates override that order. This
extends the project's diagnostic scheduler; it is fixture-tested, not claimed
to reproduce unverified PSP hardware ordering for coincident events. The event
owner must serialize host mutations through the entire preflight/publication/
transition. The existing display-start and818us end-of-vblank phase are unchanged.

## Review and tests

Fixtures use the actual buffered-read wait and handoff, then stage the peer's
actual DelayThread request. Tests cover reader/timer priority winners, the
reader-first equal-priority policy, multiple timers with equal and different
priorities, the delaying owner's simultaneous expiry, and a sample with no
expired timers. Selected reader, timer and owner native continuations execute.
Whole predicted CPU/RAM, exact record bytes, result registers, ready order,
retained deadlines, expiry counters and clock advancement are checked.

Twenty-three unsafe-event cases and a cross-buffer clock case preserve the
buffer, retained request, scheduler, clock and guest state. They cover earlier
timers/events, callbacks/IRQ guards, invalid contexts, extra waiting readers,
malformed destinations/counts, timer order, unknown stops, pre-existing unread
data and unsupported configuration. Direct waiter-delivery tests also verify
historical retention and that unread data is never silently discarded.

Review found that bounds checks alone did not reject a retained request whose
address/count had been changed to another valid RAM span. Both the old idle-wake
path and the new joint path now require those fields to match the saved original
argument registers. Two additional refusal cases exercise that correction in
each path. No guest output or return value was bypassed to make the tests pass.

Logs under local/reports: controller-joint-initial-regression.log,
controller-joint-first.log, controller-joint-services-final.log,
controller-joint-native-final.log and controller-joint-scheduler-regression.log.
All six controller suites and nine old scheduler suites pass. The211-routine/
217-wrapper native startup regression retains its original missing controller
read boundary with exact CPU/RAM/thread/timer checks. Old suites retain some
existing warnings in unchanged files. Full unchanged audio suites were not rerun.

## Remaining integration

The ordinary clock-only tie helper still refuses controller waiters; the joint
read-service entry point must be used for this case. Last-thread empty reads,
running-thread event delivery, sleep-only idle peers, multiple readers, cancellation/exit lifecycle,
negative/latch APIs, cycle-cost modeling and a real PC input source remain
unsupported. Those are still required before enabling the backend in the game.
PSP memory/timing/services remain host models; no interpreter/JIT fallback,
framework patch, new dependency or publication was added.
