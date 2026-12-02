# Utility-module timed results — 2026-11-16

Follow-up: the [0x300 load-state continuation](avcodec-load-review.md) now uses
this scheduler binding on the actual DevModule import. Main resumes while the
loader is parked and reaches its next untranslated processing routine. Other
media/module services remain separate capabilities; historical results below
describe the earlier timing-integration step.

UtilityModuleServices can now bind load results to the existing shared thread
scheduler with an explicitly supplied duration. This is the next implementation
step from [the gate review](module-load-gate-review.md); the default binding
still refuses unavailable completion timing.

ThreadServices::request_timed_result parks a result in the caller's saved
context, returns to its actual RA, and stages a delay handoff. Other guest
threads run only after Runtime::run returns and complete_handoff commits the
transition. The ordinary timer engine makes the caller eligible at its deadline;
priority selection still determines when it actually runs. No host sleep,
immediate caller continuation, guest argument rewriting or DelayThread overhead
is used. DelayThread's existing timing behavior is unchanged.

Read-only preflight validates the current/ready threads, ready queue, interrupt
and callback state, timer ownership/order, existing deadlines, enabled policies
and overflow. A second ready thread is required; this helper rejects idle-only
states. It does not introduce a second idle engine or guess callback behavior.
Unknown stops still cannot advance time through the existing scheduler.

bind_timed(rt, threads, duration) uses that preflight before initializing a
provider. For successful initialization the module becomes loaded while its
caller's result is parked, matching the inspected reference's load-before-delay
ordering. A second caller therefore gets a delayed already-loaded result without
reinitializing. Duplicate counts describe accepted requests, not resumed callers.
Dependency/unsupported-ID/backend errors still stop explicitly under this
bounded diagnostic contract; no unimplemented guest error policy is added.

The scheduler must outlive its runtime handlers, as it does for other thread
services. Module state/providers remain owned by the handler capture. Provider
initializers must perform their own truthful load-time initialization; no real
game module provider was added here. An initializer's host side effects are not
automatically rolled back after failure. Guest loaded state is never published
for a failed initializer.

## Evidence

`scripts/Test-UtilityModules.ps1` now builds/runs the old state-contract tests
and new timed integration tests with warnings enabled. Final output:
`local/reports/module-timed-wait-final.log`; all pass without compiler warnings.
The new tests use explicitly synthetic providers and worker bodies, and real
ThreadServices/Runtime dispatch. They demonstrate:

- At virtual time 16684, a 25000us load parks until 41684. Its argument registers,
  floating-point bits, VFPU controls and guest RAM remain preserved.
- A separate SoundMain-shaped timer at 16800 expires and runs first. The loader
  stays parked. It does not run one microsecond before its deadline.
- A later duplicate request waits until 66684 and returns 0x80111102 without
  another initialization.
- Concurrent load/duplicate callers both wait until 41684, retain independent
  results and resume under normal priority selection; initialization occurs once.
- Twelve invalid scheduler cases preserve CPU/RAM, ready queue, clock/timer
  accounting and uninitialized provider/module state. Cases include callbacks,
  disabled interrupts/switches, overflow, missing/duplicate ready entries,
  conflicting thread state, invalid RA and already-due/disallowed timers.
- Initialization failure does not park or load a module; zero configured delay
  is rejected.

25000us is the explicit PPSSPP reference policy identified in the previous
review, not a measured PSP latency. Tests intentionally service each relevant
clock boundary. Automatic instruction accounting, event-boundary selection and
arbitrary asynchronous completion have not been implemented by this helper.

The freshly rebuilt normal module host additionally runs read-only preflight on
the actual DevModule CPU/thread state, retaining SoundMain's earlier timer. It
passes without committing a wait or load and without changing CPU/RAM. Existing
startup, allocator, semaphore and worker checks still pass; expected exit10.
Evidence: `local/reports/module-timed-wait-native.log`. The game corpus remains
190 routines. No synthetic provider is installed in this host.

Existing thread-delay, vblank, idle-delay and idle-sleep suites were rebuilt and
run; all pass. The unchanged full audio regression chain was not rerun.

## Next work

Implement and review the bounded 0x300 load-time provider, then connect this
timed loader to the actual DevModule continuation. Preserve intervening thread
timers and stop at the next genuine unsupported service/function. Module 0x301
and 0x302 load-time state/resources still require separate review, including
ATRAC allocation/version behavior. Later media operations remain explicit
capabilities; load success will not certify decoding or playback.

PSP thread/timer/memory and hardware/service behavior remain modeled on the
host. Game CPU code remains AOT with no interpreter or JIT fallback. Game files,
generated bodies, binaries and logs stay ignored; nothing was published.
