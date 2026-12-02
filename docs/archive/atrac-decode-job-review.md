# Staged ATRAC decode completion — 2026-11-15

AtracDecodeJob now separates preparation from publication for the existing
checked direct decoder interface. Preparing a real PCM chunk leaves guest
RAM, CPU result registers and live playback position unchanged. Completion
publishes the staged output only after its explicit deadline and caller/state
checks pass. This is an isolated diagnostic boundary, not a bound PSP service,
thread wait/resume implementation or Media Engine scheduler.

Preparation requires the adapter's own runtime memory, a loaded ID, no other
pending job in that registry, a usable caller thread/generation tuple and a
future deadline. Dispatch-disabled and interrupt contexts refuse. Caller IDs
and times are supplied diagnostic policy inputs; they are not validated against
ThreadServices by this layer. Tests use now 100 and deadline 500 as fixtures,
not measured or estimated PSP timing. No default latency was introduced.

The job snapshots all main RAM and every CPU bit, forks private playback
cursors over immutable shared PCM and runs the already tested checked
transfer in scratch RAM. Output range, alias, source-overlap, allocation,
render and conversion failures occur before the lease is acquired. Successful
preparation records a monotonically increasing registry token; failed prepares
spend no token, and cancellation does not reuse one.

An exclusive diagnostic lease blocks allocation, release, source replacement,
loop changes, direct decode and guest-writing queries across both slots.
Diagnostic allocated/position/loop inspection remains available. Refusals are
host exceptions, not invented PSP busy results. Exclusivity is per adapter
registry, not global coordination with other ATRAC registries or SAS/ME work.
The shared state is private, and no interface method can modify its slots
while the lease is pending.

Completion requires the same caller tuple, the deadline reached, the same
lease token, unchanged CPU and exact unchanged main RAM. CPU checks include
arguments, stack, PC, HI/LO, FPU NaN payloads, VFPU and control bits. RAM checks
cover encoded source, output, metadata and unrelated main RAM. These are
snapshot guards: transient changes restored before completion (ABA) are not
detected, and no write-watch, concurrent memory protection or VRAM snapshot
is installed. Supported sources and outputs are main RAM only.

Successful completion copies actual staged PCM and sample/finish/remaining
outputs, moves the prepared cursor into its slot and changes v0 only. PC and
other CPU bits remain untouched. A staged ALL_DATA_DECODED result writes zero
count and finish one, preserves PCM and remaining output, and publishes that
error in v0. Late completion is accepted once all other guards pass. There
is no virtual clock advance or automatic guest continuation; an eventual
scheduler must supply and validate those separately.

Cancel and destructor release the diagnostic lease and discard staged output
without publishing RAM, result, playback or time changes. They do not undo
someone else's changed CPU/RAM. After a refused completion the job remains
pending, allowing correction of the external test state or explicit cancel.
Shared registry/cache ownership lets the adapter facade be destroyed while
the job remains valid. Runtime/GuestMemory must outlive the job. Cancellation
is not modeled PSP thread cancellation or general fault recovery.

AtracBufferInterface now holds its registry in private shared ownership and
enforces the pending lease through all operational methods. The previous
direct interface behavior is otherwise unchanged and its full four-sample
regression passes. Copying the facade remains disabled. No ID layout change,
new codec, PCM quantization change, HLE binding or module provider is added.

Test-AtracDecodeJob.ps1 builds and tests all four existing private samples.
Checks include invisible successful/EOF preparation; invalid contexts, bad/
no-data IDs, invalid output and foreign runtime; second prepare/competing job;
all blocked operations including peer-slot access; early and wrong-caller
completion; changed result/argument/stack/PC, HI/LO, FPU/VFPU/control state and
four distinct RAM regions. Every refusal checks complete CPU/RAM preservation
relative to the attempted call and retains the correct pending state.

Further checks cover cancel, destructor, retry with a fresh token, preserving
external changes on cancel, exact full-RAM success compared with the direct
decoder, v0-only CPU publication, rejected double completion, staged EOF write
sets and completion after facade destruction. The latter exercises actual
owned decoder state; no synthetic successful codec supplies the output.

The first build/tests passed without warnings:
local/reports/atrac-decode-job-first-run.log. Stronger argument/stack, token,
alias, peer-slot and cancel checks pass in atrac-decode-job-final.log.
Previous full signed-output/interface tests pass in
atrac-decode-job-interface-regression.log. The full build chain now includes
the new job suite after private sample preparation and the direct-interface
suite. Assets, scratch/generated data and executables remain ignored.

The unchanged normal executable was rerun separately:
atrac-decode-job-native-baseline.log, expected exit ten at unavailable AVCODEC,
full CPU/RAM and held semaphore checks intact. Main AOT corpus remains 190;
no full unchanged corpus rebuild. No title screen/frame, in-game audio,
gameplay or saves demonstrated. Existing host PSP service modeling remains;
no CPU interpreter/JIT fallback was introduced. Nothing published.

Next: connect a narrowly validated thread wait/resume path and a real latency/
shared-ME policy before binding DecodeData. SetData preparation/completion,
module-load timing, 333-MHz clock handling and wider concurrent scheduling
remain unresolved. The earlier 222-MHz SAS policy cannot supply these times.
Cached loop-seam parity, eager decode/cache costs and missing ATRAC3 still
limit the underlying interface as described in the previous reviews.

Follow-up (2026-11-15): an isolated DecodeData import now waits/resumes through
modeled thread records and generated import trampolines, publishing checked
real PCM only at event completion. Delay/identity are fixtures; the normal
multi-thread game remains unsupported. SetData/module timing and real latency/
shared-ME policy remain missing. See [idle decode review](atrac-idle-decode-review.md).