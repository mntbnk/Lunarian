# Native source setup and SetData wait — 2026-11-15

Build-AtracSetupProbe.ps1 translates seven complete guarded units from the
pinned main ELF: setup 0892A328 (1E4 bytes), mutex constructor 08931E08 (8C),
kernel constructor 0893202C (40), sync lock/unlock 08931F54/08931FBC (68 each),
and kernel lock/unlock 089320AC/089320F4 (48 each). Six helpers already exist in
the main corpus; this separate probe adds the previously unexecuted source
setup routine. The normal corpus remains 190 routines, with no normal provider
or new startup binding enabled. Generated code stays under ignored local/.

AtracIdleSetData connects the staged real loader to the same narrow exclusive
wait corridor used for decode. It requires a single started running worker,
known callback-clear state, enabled dispatch, valid stack/return address, no
competing queues/events, and explicit positive latency and policy identity.
There is no default latency. Preparation preserves RAM, CPU and the visible
track; after successful staging it saves the import context, marks the thread
waiting and stops native dispatch. Only after native stacks unwind can a
validated completion publish the track, set v0=0, return PC to saved RA and
advance virtual time. Exact saved thread metadata, caller generation, policy
identity, clock/serial, CPU and full RAM must still agree. No general event
queue or shared ME model is implemented.

The native probe creates and starts a modeled VFPU-enabled thread through real
import trampolines, uses the module's actual GP and constructs a fresh source
mutex through original constructor/dispatch code and KernelMutexServices.
It supplies an explicit zeroed source-record fixture, source bytes and lock
storage. This is not the normal game's allocation/source-loading path. Native
lock/unlock units use actual relocated dispatch tables; no fake successful
lock helper replaces them. The real lock remains held across the SetData wait
and is released by native code after completion.

The first run of setup deliberately leaves cache maintenance unbound. It stops
at 08A2F748 with the actual missing
UtilsForUser::sceKernelDcacheWritebackInvalidateRange import before decoder-ID
acquisition. The probe then explicitly enables a source-range-only coherent
RAM corridor: CPU, AOT and HLE use one RAM array, without separate dirty/stale
cache copies. The handler checks the exact source range and performs no RAM
or result writes. This is an explicit diagnostic memory-model assumption, not
a PSP cache implementation or a normal capability binding. Other cache ranges
and noncoherent hardware access are not supported by it.

The original routine then calls GetAtracID(1000), stores the actual allocated
ID at source record +AC and calls SetData with the real register ABI and return
address 0892A3B8. No preloaded track is supplied. The wait has a 700us policy
and identity 29, both fixtures. At the pending boundary, full CPU/RAM equal the
state captured immediately before staging; no caller continuation or clock
advance occurred and the new track is unavailable. Completion changes only
v0 and return PC before the original game continuation executes.

Five complete native calls exercise state +28 values 0→1→2→3→4→0:

- Load and complete the owned stereo ATRAC3+ buffer.
- Query whether a second buffer is needed (none for these complete buffers).
- Store inclusive sample/loop limits at +B8/+BC/+C0.
- Query next sample count, channel count and remaining frames into stack locals.
- Set field +24 to four and reset state +28 to zero.

Each call acquires/releases the actual modeled mutex. The zeroed fixture flags
select the branch without requesting looping. ATRAC3 WRONG_CODECTYPE fallback,
error recovery, streaming, nonzero control flags and normal source-record
creation are not established. This is source setup, not native audio playback.

All four private sources pass 20 full native calls total, five metadata queries
per source, one ID acquisition, one real load/wait and one cache-range call.
Tests check exact record/mutex contents, metadata and stack query values, all
callee-saved GPRs/GP, HI/LO and FPU/VFPU preservation. Whole RAM is checked
outside a 128-byte native stack scratch region; residue in that explicit stack
region is not asserted byte for byte. This is not general memory-safety proof.
Opaque SAS accesses remain guarded in every translated unit.

The short source additionally covers 23 rejected request contexts, stale policy,
callbacks/dispatch, changed thread/serial, changed source RAM/CPU, duplicate
request, and missing-policy resume/cancel refusal. Native cancellation leaves
the caller's lock held, CPU/RAM/result/time unchanged and spends the timer
serial; retry completes and the original continuation releases the lock.
Valid destruction cancels without fabricating a game return. Invalid policy
metadata at destruction reports an unresolved wait, leaves the thread/lock
halted and drops the owned staged candidate/lease; it does not pretend to
repair scheduler state. Runtime, ThreadServices and policy captures must
outlive cleanup.

Initial run: local/reports/atrac-setup-first.log. Guard expansion:
atrac-setup-guards.log. A stricter assertion initially expected the cache NID
as a numeric string, but the registry reports its known function name; corrected
to match that exact name while retaining the exact import PC check. Final run:
atrac-setup-final.log, all cases pass without compiler warnings. The staged-load
regressions also pass: atrac-setup-setdata-regression.log (expected deliberate
corrupt-packet errors remain labelled). Main module-contract build includes
this suite; the unchanged full build chain was not rerun.

Normal baseline: atrac-setup-native-baseline.log, expected exit ten at unavailable
AVCODEC with full CPU/RAM and semaphore preserved. No title/frame, gameplay,
saves or normal audio. PSP service and hardware models are still required;
there is no CPU interpreter/JIT fallback. Game data, generated code, executables
and logs remain ignored. Nothing published.

Next: follow actual source-record creation and handoff to playback, including
the outer processing/control path. Mixer coordination, shared-ME scheduling,
hardware-consistent load/error timing, cache assumptions and multi-thread source
ownership must be resolved before registering normal codec/module providers.
