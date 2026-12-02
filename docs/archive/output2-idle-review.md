# Exclusive Output2 wait/completion adapter — 2026-11-16

scripts/output2-idle.hpp connects the separately tested descriptor queue to a
single modeled worker in isolated import tests. It does not bind normal game
output, complete SDK/SAS setup, or add a module provider. Test-Output2Idle.ps1
generates zero game-body units and the pinned executable's 217 import wrappers;
all exercised CPU work is those native trampolines and a test return callback.
The existing 202-routine game-worker experiment is separate.

The fixture creates, starts and activates a VFPU-enabled worker through the
actual modeled thread imports, using the module GP and a real owned stack.
ELF/BSS, return storage, two synthetic PCM buffers and name storage are reserved
so the stack cannot overlap them. Output2 reservation uses its real import
wrapper and the tested channel model. Only the fixture binds blocking output
to the new adapter; no normal FFIV host binding is enabled.

Each request validates the current running/started UID and generation, known
callback-clear state, dispatch permission, stack/return address, channel memory
ownership and absence of other threads/ready queues/pending events. An explicit
event policy and identity are mandatory; there is no default clock policy.
Policies are trusted side-effect-free callbacks, with identity changes required
when their meaning changes. This is not a concurrent/reentrant callback model.

Submission is checked on private queue state. A genuine immediate result/error
commits its queue changes and v0 only. An idle-start buffer is armed and returns
512 without being consumed. A second buffer stages a queue receipt while the
CPU result remains unpublished. Before committing that wait, the adapter
requires a positive future event covering exactly the remaining frames of the
head descriptor; it stages the full CPU/RAM and thread metadata first.

While waiting, an exclusive lease blocks all direct channel mutations,
including consume, release, reserve and completion pickup. The worker is parked
using delay_until/timer metadata and native dispatch stops. This is diagnostic
wait representation, not a sceKernelDelayThread call or a new general audio
wait type. No guest RAM, result, caller continuation or time is published early.
The already-submitted descriptors remain armed, so this differs from ATRAC's
private-until-completion decoded-track preparation.

After native stacks unwind, resume checks the exact saved UID/generation,
thread/queue state, CPU including FPU/VFPU, full RAM, callback/dispatch state,
policy identity, stop reason, virtual clock and timer serial. It consumes the
head descriptor on private channel state, obtains its real ready receipt and
rechecks guards. Only then does it publish queue progress, v0/return PC, running
thread context and event deadline. The produced owned stereo 32-bit accumulator
chunk is returned to the host caller; it is not sent to an audio device.

Late guest-buffer reads remain intact between the first immediate return and
the subsequent wait; the tests modify an unconsumed sample there and observe
the new sample later. During an exclusive wait, any changed guest RAM is refused
as an unexpected external event. Ordinary multi-thread/DMA writes during that
interval are therefore unsupported rather than silently accepted.

No periodic DMA event is armed on the first submission, no call-cycle cost or
sample-rate phase is modeled, and consumption occurs only at the explicitly
planned diagnostic wait event. Tests use 200us for a whole head buffer and
150us for a partial remainder; these are fixtures, not PSP timing estimates.
Independent output while the CPU keeps running, multiple producers/waiters,
shared audio families, general release/cancellation and Windows device output
remain missing. The adapter cannot be a normal provider on these results.

There is intentionally no invented cancellation result. Destroying a pending
driver stops explicitly with an unresolved-wait reason and releases its internal
lease; armed descriptors, queue receipt, CPU/RAM and parked thread metadata stay
intact. It does not pretend to resume/repair the thread or discard queued PCM.
Runtime, ThreadServices, channel and policy-capture lifetimes must outlive cleanup.

Tests pass immediate submission, exact blocked/unpublished state, sample/FIFO
completion, repeated waits, partial descriptors, null drain waits, ordinary
unreserved/volume errors and saved caller continuations. They cover 22 rejected
request configurations, changed policy/identity/thread/timer/CPU/FPU/VFPU/RAM,
duplicate requests, wrong Runtime, leased mutation attempts and unresolved
destructor behavior. A first test attempted to change a byte by writing zero,
but that sample's low byte was already zero; corrected to toggle the actual
byte, preserving strict rejection for real changed RAM.

Initial test/failure: local/reports/output2-idle-first.log and its error log.
Final expanded build and tests: output2-idle-final.log; compiler/error log empty.
Existing descriptor and native reserve/SDK/SAS-refusal tests still pass after
the channel lease guards: output2-idle-reserve-regression.log. The main module
build includes this suite; the unchanged full chain was not rerun.

Normal boot still stops at AVCODEC, expected exit ten with CPU/RAM/semaphore
intact: output2-idle-native-baseline.log. Main corpus remains 190; reserve/SDK3
and worker202 probes are separate. No title/frame, gameplay, saves, decoded
game music or Windows sound. Host PSP service/hardware models remain required;
no CPU interpreter/JIT fallback. Private data and generated code stay ignored;
nothing published.

Next: establish an actual audio-clock/event phase and integrate appropriate
multi-thread ownership before connecting native worker output to this model.
SDK/SAS representation and module capability gates remain unresolved.

Follow-up: output2-timeline-review.md adds an independently tested sample-clock
timeline which consumes blocks without a waiter. This adapter is not yet wired
to that timeline; its 200us/150us policies remain fixtures.
