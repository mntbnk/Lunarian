# Idle semaphore wait and real signal wake — 2026-11-27

`-GuIdleSemaphore` uses the same254 AOT routines/217 wrappers and opts into a
last-running-thread semaphore wait. The binary-semaphore service already owns
the count/FIFO queue; ThreadServices now stages that waiter when no peer is
ready, without granting a token, advancing time or resuming the call.

The new pending record retains worker/resource IDs and the exact native return
context. Guards reject inconsistent thread/timer/ready state, callbacks, disabled
interrupts and duplicate/unconsumed waits. Other scheduling entry points refuse
this pending state until the idle arbiter handles it. Timer commit parks the
owner with waiting_semaphore set and selects only a real due peer; it allocates
no semaphore timer and preserves other deadlines. An external event at/before
that timer prevents the commit. SignalSema subsequently removes the FIFO head
and grants its token through the existing priority-wake path. No release is
invented, and semaphore timeouts/cancellation/priority queues remain unsupported.

Test-IdleSemaphore creates a real synthetic binary semaphore with count0,
stages its wait, checks an earlier external-event guard, parks at the17684 peer
timer, signals through the real HLE and verifies original-context priority
resumption. Full CPU/main-RAM/VRAM, eight atomic refusals and corrupt-resource
commit refusal pass. A follow-up covers a preexisting FIFO waiter receiving the
first signal. Initial tests exposed preexisting name-parser indentation and a
fixture aggregate-initializer warning; these were corrected before full build.

The native profile passes at staged SoundMain wait: PC/RA0x089321B4,
SP0x09FC3E50, UID0x106, resource4000 (`COModule`), v0 prepared as zero only in
the saved continuation. Queue/block count grow once, resource count stays zero,
and native code does not continue into its critical section. The existing input
event17502 blocks a jump to the17684 timer; time stays16800. Display worker109
remains parked until33367 and module-loader102 until41684. Other saved contexts,
all RAM/VRAM and stalled GE state pass. Evidence:
local/reports/gu-idle-semaphore-first.log and idle-semaphore-tests-first.log.

Staging and timer commit are separate, as in the existing idle-delay engine:
the semaphore queue retains the request immediately; its scheduler wait flag is
committed after native unwind when the next runnable worker is selected. The
next task is delivering the17502 input event and then selecting the17684 peer.
Live host input is separate from a deterministic, explicitly neutral test source.
No GPU stall advancement, renderer, interpreter/JIT fallback or publication.
