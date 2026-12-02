# Exclusive ATRAC wait/resume integration — 2026-11-15

AtracIdleDecode now connects the staged decoder job to the existing modeled
thread registry and diagnostic virtual clock. An isolated test binds DecodeData
through a generated PSP import trampoline, waits without publishing output,
then publishes real PCM and restores the saved caller at event expiry.
The normal game host still has no ATRAC binding or module provider.

The reproduction entry is scripts/Test-AtracIdleDecode.ps1 after private
sample preparation. It checks the pinned main ELF hash and generates 217
import wrappers with zero manual game-body units. The test executes actual
generated CreateThread/StartThread import trampolines against ThreadServices,
which allocates a real modeled ID/stack and initializes/starts its worker.
Bootstrap activation and entering the DecodeData import are explicit host
test actions. The worker entry and final return callback are fixtures; no
recompiled FFIV audio caller body is exercised by this suite.

The worker requests the already supported VFPU thread attribute, explicitly
enabling ThreadServices' VFPU capability. FPU/VFPU NaN payloads are then used
to test preservation. The decoder is preloaded through the real direct host
interface, not a successful fake SetData import. Only the isolated DecodeData
handler is bound for this test. The new registry metadata getters are read-only
and supply ID/channel/block/next-sample information to a latency callback.

Both a positive latency and a stable policy identity are mandatory. There is
no default. Tests supply 400 microseconds and identity 17; these are fixtures,
not a PSP measurement or an estimate suitable for the 333-MHz boot request.
Unknown/zero/overflowing delay, absent identity and policy exceptions refuse
before a job or event is installed. Policy/dispatch/callback hooks are expected
to describe the single-thread test context without modifying it.

Request requires exactly one started running thread, correct runtime UID and
switch generation, a checked caller return/stack, enabled dispatch/waits,
known clear callback state, and no ready thread, competing idle wait or pending
handoff. It snapshots the thread and allocates metadata before acquiring the
decode lease. Success marks the worker not running, saves its import context,
assigns its deadline/event order and stops with a pending-decode reason.
CPU results, main RAM, playback cursor and virtual time remain unchanged.

The driver must resume after Runtime::run unwinds. It verifies its job serial,
exact saved thread fields/context, unchanged start clock/event serial, stopped
reason, runtime UID/generation, continued exclusivity and matching policy
identity. Removing the latency or identity callback prevents resume/cancel;
changed/unknown/throwing identities also refuse. The policy owner must change
its identity when changing policy semantics; closure mutation is not inferred.
The underlying job additionally requires unchanged CPU and all main RAM.

On success, job completion publishes actual staged PCM/metadata and v0; the
driver sets PC to the saved RA, restores a running worker/context, clears its
wait deadline and restores its prior timer order. Virtual time becomes the
event deadline, and the driver's completion and existing idle-resume counters
advance. DelayThread and expired-delay counters do not advance: this is a
separate diagnostic decode event, not a fabricated DelayThread call. The event
serial remains spent. Returning to caller code still needs explicit host
dispatch; tests perform that dispatch and observe the return callback once.

Cancel of an intact wait drops staged output and restores the running import
context without output, cursor, result or time publication. Retry is possible.
Destructor performs this cancellation when the wait remains valid. If external
thread identity or wait metadata no longer matches, cancel/resume refuse;
destruction reports an unresolved-wait stop rather than claiming recovery.
The thread's wait metadata is deliberately not rewritten in that case. The
job lease is discarded on destruction, but this does not repair a changed
scheduler or make the thread runnable. Restore valid external metadata before
normal cancellation; arbitrary switched-context recovery remains unsupported.
Runtime, thread registry and captured policy data must outlive pending cleanup.

A repeated host request while already stopped preserves the original pending
event/stop reason. Executing a reentrant import during the exclusive wait stops
explicitly. This is not a reentrant/multi-thread decoder implementation, and
the adapter must not be driven concurrently with other guest execution.

All four private samples pass positive wait/expiry/output/caller-return and
cancel/retry/destructor tests. Guard scenarios use the short archive sample
and cover 21 request refusals, including missing/invalid policies, overflow,
callbacks, competing scheduler state, unknown owner, stack, stopped-start state,
unaligned output, thrown policies and invalid RA. Resume tests cover callbacks,
dispatch, thread priority/FPU context, event serial/time, policy removal/change/
exception, changed r8 and encoded RAM, a ready-queue change and a host duplicate
request. Refusals preserve output, caller, cursor and event time.

Successful output is compared with exact full main RAM from an independently
loaded direct decoder, and full CPU bits except the intended v0/PC change.
Thread context, cursor, event counters and explicit caller dispatch are checked.
An EOF import waits before publishing ALL_DATA_DECODED, zero sample count and
finish one, preserving PCM and remaining output. A changed-UID test confirms
that destructor cleanup reports its unresolved state rather than hiding it.

Initial compilation failed because a capturing return callback was supplied
where the framework requires a plain function pointer. Replaced it with a
noncapturing fixture callback/counter; no game/service behavior changed.
The next test stopped at the existing thread-attribute gate because the test
had not enabled VFPU threads. Enabled that implemented capability explicitly;
did not weaken the gate. Failures are retained in local/reports/
atrac-idle-decode-first-run.log, -fixed-run.log and -diagnostic.log. The enabled
run passed, followed by stronger exact-output/EOF/policy checks. Final results:
atrac-idle-decode-final.log, without compiler warnings. Previous staged-job and
complete direct-interface suites also pass in atrac-idle-decode-job-regression.log
and atrac-idle-decode-interface-regression.log.

The full build chain includes the new suite. The existing normal executable
was rerun separately: atrac-idle-decode-native-baseline.log, expected exit ten
at unavailable AVCODEC, full CPU/RAM and held semaphore intact. Main corpus
remains 190 game routines; this suite adds import wrappers only. No unchanged
full corpus rebuild, title/frame, gameplay, saves or in-game audio demonstrated.
PSP services/thread records remain host models; no CPU interpreter/JIT fallback.
Private sources/generated wrappers/binaries stay ignored; nothing published.

Next: validate the actual FFIV decoder caller and a real ATRAC latency/shared
Media Engine policy. The exclusive diagnostic path refuses the normal game's
multi-thread/event environment. SetData and module-load timing remain separate
missing pieces, as do cached-loop parity, eager cache costs, ATRAC3 fallback,
Windows output and the rest of the title-screen requirements. The 222-MHz SAS
estimate remains inapplicable to the actual 333/333/166 boot request.

Follow-up (2026-11-15): the complete native FFIV grain caller and its real
config/copy/fill helpers now pass isolated decode/wait/resume, cached grain,
ring wrap and genuine EOF tests on four samples. Manager initialization and
400us delay remain fixtures; no normal binding/provider or title progress
claimed. See [native caller review](atrac-caller-review.md).