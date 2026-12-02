# Exclusive sound-event scheduler adapter — 2026-11-15

Follow-up: [unity VAG reference timing](sas-vag-timing-review.md) adds an opt-in
222 MHz estimate and pending policy-identity guard. The original 400us fixture
mode remains; real game clock provenance and shared-event timing are missing.

Added an isolated adapter between the staged sound job and ThreadServices. It
models one waiting thread and one sound completion event with no competing
thread/event execution. The outer AOT caller probe now has an --idle mode that
uses these actual host scheduler transitions instead of handing a fixture
continuation directly to job.complete. Normal boot does not bind this adapter.

The adapter derives the owner from ThreadServices.current_id and verifies the
runtime thread UID and switch generation. It requires one started running
thread, no ready queue/other thread/pending handoff or idle event, usable caller
stack/return address, the scheduler's dispatch hook, and no pending callback.
It requires a latency policy; the default is missing and explicitly refuses.
Null/zero policy results and deadline/order overflow also refuse unchanged.

After real backend preparation succeeds, it saves the import CPU context in
the thread record, marks running=false, records delay_until and an ordered
sound event, and stops native execution without publishing output/result or
advancing virtual time. The event is identified by this adapter's saved wait
and lease, not treated as a DelayThread syscall. It reuses the thread record's
deadline storage; it is not a general new ThreadServices wait kind.

After native frames unwind, explicit dispatcher polling calls resume. It checks
the waiting thread metadata/context, runtime identity/generation, event serial,
clock, dispatch/callback state and sound lease. The underlying job also checks
CPU/core/main RAM. On success it commits real output/voice time/result, advances
virtual_us to the event deadline, clears the wait, makes the same thread running
and sets PC to the saved import return address. The thread's saved context is
updated, idle-resume/sound counters advance, and ordinary DelayThread counters
do not. Runtime remains stopped until the outer dispatcher invokes run at that
checked PC. Duplicate completion refuses.

Explicit cancellation of an intact wait restores the running import context
without publishing sound/result or advancing time. The spent event serial is
not reused. Destruction cancels an intact pending wait. Runtime/thread storage
must outlive the adapter, and unsupported scheduler/ownership mutation must be
resolved before destruction; it refuses to overwrite a changed owner's state.
This is not general fault recovery. Snapshot/ABA and exclusive-memory limits
of SasRenderJob remain: no other guest/external execution is supported during
the job. Multiple threads, timer interleaving and a shared Media Engine queue
remain missing; the adapter rejects them rather than skipping their events.

Latency is deliberately NOT calibrated PSP behavior. The test supplies 400us,
and no default estimate is installed. This validates scheduler mechanics, not
audio duration, hardware timing, clock scaling or performance. Manager state
and two inactive control rows still remain explicit fixtures.

Evidence:

- The --idle AOT probe calls generated CreateThread/StartThread imports backed
  by the existing real host models, allocates/initializes the worker stack,
  activates that sole worker through the existing bootstrap operation and sets
  runtime identity. This is test-driven worker setup, not proof that normal
  FFIV startup reaches or creates this same worker.
- Actual outer render and mix callers hold a registered mutex while the worker
  is waiting. Completion advances virtual time by the explicit policy, restores
  the checked inner continuation, and recompiled code unlocks, queries/copies
  heights and returns. Full-RAM/stack/output and callee-save checks remain.
- Unit thread records separately test 16 request refusals: missing/null/zero
  timing policy, overflow, disabled dispatch, callback, queue, second thread,
  pending event, wrong UID, event serial exhaustion, disabled waits, bad stack,
  unstarted thread, unowned source and output/core overlap. CPU/core/RAM/clock
  and scheduler event state stay unchanged on refusal.
- Saved priority/CPU NaN bits, runtime CPU, event/sound serial and source-memory
  changes block completion; stale sound leases cannot cancel another owner.
  Restored diagnostic fixtures permit retry. Completion emits real VAG samples,
  and cancellation/destruction publish nothing. No mocked render success.

Initial behavior passed with pre-existing missing-field-initializer warnings
from DormantThread optional members. Made their empty initialization explicit;
the semantics are unchanged. Strengthened final runs pass without warnings:
local/reports/sas-idle-render-first-run.log and sas-idle-render-probe.log.
Existing lightweight mutex and staged-job logic are exercised in that run.
Existing scheduler idle delay/sleep tests pass in sas-idle-render-delay-regression.log
and sas-idle-render-sleep-regression.log. The outer build/full chain includes
both modes and the new unit tests; no old full corpus rebuild for isolated work.

The existing native executable baseline still refuses AVCODEC (expected exit
10), preserving CPU/RAM, requests and held semaphore: sas-idle-render-native.log.
It was not rebuilt as a full corpus. Main corpus remains 190 routines, no normal
sound adapter/module provider enabled. No title screen/frame/in-game sound or
Windows audio. Native AOT game code with host PSP service models, no interpreter/
JIT fallback. Assets/generated code stay ignored; nothing published.

Next: establish a supported latency/clock policy and competing event ordering
before widening beyond this exclusive idle case. Active manager control rows
and genuine codec/module services remain separate normal-boot requirements.
