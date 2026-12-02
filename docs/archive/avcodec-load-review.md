# AVCODEC load state and main continuation — 2026-11-16

Follow-up: `-MainProcess` now selects a separate192-routine continuation that
executes the processing body and reaches its missing tail helper. The default
191-routine profile below remains reproducible. See the
[main-processing review](main-process-review.md).

`scripts/Build-AvcodecLoadProbe.ps1 -IsoPath '<your ISO path>'` now runs a
191-routine boot-continuation profile. It validates the known ISO and ELF hashes,
runs the utility state/timing tests, regenerates from the preceding 190-routine
CSV plus one complete getter, builds the native host and checks its exact stop.
Prerequisites are the existing framework build and DevResume corpus; the script
does not rerun the entire earlier investigation/audio chain.

## Load contract and evidence

The loader now has explicit enable_avcodec_load_state opt-in for module 0x300.
This implements the bounded HLE load-time contract identified in the
[gate review](module-load-gate-review.md): own loaded/dependency state, no guest
allocation or decoder initialization, and a delayed caller result. Evidence is
the pinned PPSSPP
[utility implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceUtility.cpp)
and [JPEG load notification](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceJpeg.cpp),
rechecked this step. This is an HLE load-state model; it does not execute the
PSP firmware module or establish hardware timing parity. No reference code was
copied or linked.

The implementation uses the loader's actual loaded set and shared scheduler,
not a synthetic backend whose initializer returns success. No decoder inventory
is substituted for a module. No Audiocodec, Videocodec, JPEG, ATRAC or SAS media
API is registered by this option. Their independent unsupported calls remain
explicit stops. Tests verify an ATRAC import and module 0x301 still stop after
0x300 loads. A backend and the built-in 0x300 contract cannot both be configured.
The option also cannot bypass missing load timing.

In the new native profile all previous checks first pass at their unchanged
unavailable-module boundary. The new continuation then binds this 0x300 contract
and retries the actual import wrapper. Load state becomes present, with exactly
one request/load and no provider object or guest-memory change. This records
load-time state, not completion of the game's pending request.

The actual DevModule CPU is parked at RA 0x0891D848 until reference-policy time
41684 (16684 + 25000us). Its saved context changes only v0 and PC. All main RAM
and every other saved thread context match the pre-load snapshot. The semaphore
remains held and the game's request slots remain pending. The scheduler stages
its handoff until native frames unwind, then selects user_main UID 0x100 at
0x088F0EE0. Timer order increments 83 to84; SoundMain's earlier deadline16800 is
retained. No virtual time is advanced to skip other work.

## Recompiled continuation

The first exploratory run of the unchanged 190 units stopped at missing getter
0x088F6A84 (main RA 0x088F0EE8). The getter is exactly four instructions/16 bytes:
load the pointer stored at global 0x08AC9670, return its first object pointer,
including the return delay-slot load. The following instruction starts a new
stack-frame function; no body is truncated. It is now generated as
main_root_object_get, using original relocated code, without a host replacement.

With 191 units, the real main continuation calls the getter, gets the already
allocated object, passes it to processing routine 0x088F74CC and stops because
that routine is not translated. Expected CPU is checked in full, including the
object in v0/a0, RA0x088F0EF0, unchanged SP0x09FDFA00 and exact PC. All RAM still
matches the pre-load snapshot. Time remains16684. DevModule has not yet resumed
from its wait, and SoundMain is still due16800. Module loads301/302 have not been
completed or advertised.

## Validation and next step

`local/reports/avcodec-load-final.log` records successful regeneration (191
game routines/217 wrappers), build, preceding checks and the exact new native
boundary. `avcodec-load-contract-final.log` records the expanded warning-enabled
state/timing tests. Existing duplicate, concurrent-caller, earlier-timer and
refusal tests pass, including the concrete built-in load-state path.

The first outer PowerShell wrapper misclassified the native probe's expected
exit10 as failure after the build script had already accepted it. Inspection
confirmed the expected stop, and the wrapper was corrected to respect the
script's own exit validation. No game success or runtime failure was concealed.
The older unavailable-mode behavior remains covered by the rebuilt native
profile before it enters the new continuation; the full unchanged audio chain
was not rerun.

Next: inspect the complete processing body at 0x088F74CC and its real service
requirements, translate it if supported, and continue the running main thread.
Only advance timers through explicit scheduler/event boundaries; the loader
must not jump over SoundMain to finish early. Review 0x301/0x302 separately when
their load-time contracts are reached.

PSP memory, threads, timers and hardware/services remain host models. Game CPU
execution remains AOT without interpreter/JIT fallback. Game inputs, generated
bodies, binaries and logs remain ignored. Nothing was published.
