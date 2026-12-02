# Actual outer render callers — 2026-11-15

Follow-up: [exclusive idle adapter](sas-idle-render-review.md) adds real host
thread waiting/event-expiry/resume transitions to this probe. Latency remains
an explicit test policy; multi-thread/events and calibrated timing are missing.

The isolated guarded probe now executes the two real outer FFIV functions at
08A212E0 and 08A213AC around staged render/mix completion. Actual game code
runs the control helper's inactive-row paths, acquires a registered lightweight
mutex, calls the lower render wrapper, then unlocks, queries heights, copies
them to two manager rows and restores its return frame. No normal render
provider, scheduler completion or Windows output was enabled.

Build-SasOuterRenderProbe.ps1 hash-checks the private executable and generates
three manual units: the existing 0x700 API cluster, the 0x1B8 outer-caller pair,
and the 0x1F8 control helper at 08A22494. All three generated entry bodies are
processed by the existing scalar-memory guard. Generated game code remains
private. This expands isolated probe coverage, not the main 190-routine corpus.

The outer functions import ordinary sceKernelLockLwMutex, NID BEA46419. The
existing service only bound LockLwMutexCB, 1FC64E09. The
[PSP library NID records](https://pspdev.github.io/psplibdoc/modules/usersystemlib.prx_Kernel_Library.html)
identify both names. Added the ordinary import to the same narrow uncontended
ownership implementation, with real work-area count/owner updates. It shares
the existing explicit timeout/contention refusals; no wait queue, callback
delivery or timed-wait implementation is claimed. No reference code copied.

Fixtures are explicit: current-thread callback returns 0x123; the real create
handler initializes the actual manager mutex at 08AF7F24. Manager state is
seeded valid, row count is two, both control rows have their active byte clear,
and the remaining table bytes are poisoned. A real service-owned VAG voice
uses synthetic encoded samples. Thus the control helper really loops/skips,
but active-control interpolation/update callees are neither exercised nor
replaced with fake implementations. Manager initialization in normal boot is
not established by this fixture. Timing/caller generation/resume remain the
same explicit exclusive-job test policy, not PSP thread scheduling.

For plain and with-mix calls, tests verify:

- Before completion the actual lock handler has acquired one count for the
  registered owner, no unlock has happened, and the caller busy field remains
  set. Full RAM matches exact outer/helper/inner saved-stack and lock writes;
  no output or mixer advancement has been published.
- Real decoded/input-mixed samples and voice advancement commit while the lock
  stays held. Completion does not release the mutex or clear the busy field.
- Explicit dispatch to the reviewed inner saved RA runs the recompiled return
  sequence and outer instructions. They clear busy, unlock once, query all 32
  actual envelope heights into the stack and copy two 0x68-stride row heights.
  Full RAM matches those exact changes; table poison and unrelated bytes stay
  intact. SP/RA and callee-saved registers restore, and no second render occurs.
- The plain caller's invalid-manager guard returns -1 without lock/render.
  A positive control sends the actual outer prologue stack into the opaque core
  and proves its guard traps before a RAM write or service invocation.

Initial and strengthened runs passed without warnings:
local/reports/sas-outer-render-first-run.log and sas-outer-render-probe.log.
The latter also runs existing lightweight-mutex tests plus ordinary-import
acquire/unlock, unchanged timeout refusal and unchanged contention refusal.
The standalone staged-job regression passes in sas-outer-render-job-regression.log.
The full build chain now runs the outer probe. No full old corpus rebuild for
this isolated addition; the new service binding is validated by the dedicated
mutex tests and the actual outer callers.

The existing normal executable baseline still stops at unavailable AVCODEC
(expected exit 10), preserving CPU/RAM, requests and held semaphore:
sas-outer-render-native.log. It was not rebuilt as a full corpus for this step.
No title screen, in-game sound or frame is claimed. Game code is native AOT;
PSP services remain host models without interpreter/JIT fallback. Assets and
generated code remain ignored; nothing published.

Next: replace fixture-driven completion/resume with a reviewed scheduler
contract and explicit Media Engine timing. Active manager control rows,
contention and concurrent operations still need their own evidence. Genuine
codec/module support remains required for normal boot.
