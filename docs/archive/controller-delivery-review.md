# Idle sample delivery and buffered reads — 2026-11-17

Run `scripts/Test-ControllerSamples.ps1` for the ring, clock, scheduling/delivery
and available-buffer HLE tests. The existing ControllerInput build includes all
of them as prerequisites. These components remain isolated from the game host;
no fixture samples are inserted into the native game run.

## Idle sample event

ControllerSamplingClock::sample_idle_at_boundary supports the existing staged
last-thread DelayThread boundary, after native frames unwind. It validates the
running owner, saved CPU, pending wait, interrupt/handoff permission, callback
state, ready queue, thread states and timer ordering before changing anything.
The sample must precede every thread timer and any supplied other external event.
Unsupported configuration or a failed buffer append leaves virtual time intact.

With supplied input at the exact next sample deadline, the method appends one
record and advances idle virtual time to that event. The owner's delay request,
CPU, saved contexts and thread deadlines remain unchanged. The existing stop
reason remains Idle delay pending; the caller must continue event arbitration,
not resume the waiting guest prematurely. Later sample events may occur during
the same wait. The next earlier thread timer is still resumed through the
existing ThreadServices path.

Equal-time sample/timer events, last-thread sleep, running-thread event delivery
and controller-reader wakeups remain unsupported here. This strict subset avoids
silently assigning an untested ordering to simultaneous events. The game has a
vblank-related deadline which an earlier clock revision incorrectly tied to its
first sample. See the [sampling phase correction](controller-timer-review.md).
Only fixtures supply input; there is no PC
device polling, historical reconstruction or implicit neutral sampling.

## Available-buffer PSP services

Re-inspected pinned PPSSPP [sceCtrl.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp)
for read/peek behavior, wait-context checks and blocking behavior, plus
[sceCtrl.h](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.h)
for the user-button mask. No reference implementation copied or linked;
hardware parity remains unproved.

ControllerReadServices binds positive ReadBuffer (1F803938) and PeekBuffer
(3A622550) only when explicitly installed. It requires shared buffer ownership
and an explicit context-permission callback. The native host does not install it.
Read checks that callback; nonblocking Peek does not require a waitable context.
A future host must supply a real guard for its dispatch/interrupt state.

Handlers preflight the full requested destination span (1..64 records, aligned
RAM including cached/uncached aliases), prepare serialized output, then commit
the buffer transfer and copy the records. Read returns the actual count, which
may be less than requested. Peek preserves consumption state. The publication
layer masks button bits to the reference user mask0x00FFFFFF. Its16-byte records
use the buffer's explicit timestamp, analog and reserved-byte policy.

Empty reads explicitly stop at Controller read wait backend unavailable without
changing CPU, destination RAM or the unread head. Unsupported pointers, sizes
and context also stop atomically; no guessed error codes or success values are
returned. This is not yet an implementation of blocking controller waits.
Negative variants, latch services, reference cycle costs, device input and wait
wakeup delivery remain unimplemented. The handlers' captured state keeps the
buffer and context callback alive after the facade is destroyed.

## Evidence and next work

Warning-enabled suites pass. Delivery tests cover a sample followed by an earlier
thread timer, three sample events within one original delay, retained CPU/waits,
and12 refusal conditions including earlier/equal timers and external events,
callbacks, IRQ permission, corrupt context/order and unsupported cycle state.
Read tests check exact whole CPU/RAM effects, timed bytes, button masking, analog
values, aliases, actual partial counts, multiple records, context/empty/buffer
refusals, a64-record peek ending exactly at RAM's boundary, mandatory backend
dependencies, peek semantics and handler lifetime. These are fixtures, not game input.

Logs under local/reports: controller-delivery-first.log, controller-read-first.log,
controller-delivery-services-final.log and controller-delivery-native-final.log.
The last rebuild retains211 routines
and217 wrappers, with the original native stop at missing ReadBufferPositive
and all old exact CPU/RAM/thread/timer checks. No new game routine or import
binding is enabled there. Unchanged full audio suites were not rerun.

Next: add a distinct controller wait kind and a validated reader wait/wakeup
transition, resolve simultaneous sample/timer ordering, then attach a real input
source before enabling this backend in the native game. Existing memory,
scheduler and PSP service models remain in use; no interpreter/JIT fallback,
framework patch, new dependency or publication was added.
