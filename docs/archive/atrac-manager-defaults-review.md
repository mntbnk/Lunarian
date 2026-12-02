# Manager defaults and native 512-frame refills — 2026-11-15

Tracing outward established a concrete correction to the previous isolated
configuration: constructor 0892BF90 writes 512 into the shared manager's first
word and 2048 into its second. Those are the fields used by the decoded-grain
caller for request size and ring stride. The earlier 64/256 test values were
fixtures, not the constructor defaults. They remain useful small-case coverage;
new tests now use the observed 512/2048 values as well.
These are the constructor's initial stores. The subsequent context review also
confirms them after full native manager construction at the boot thread-argument
checkpoint; later gameplay configuration remains unverified. See
atrac-manager-context-review.md.

The global getter at 0892DBA8 reads 08ACA178. Inspection found the store at
0892C3BC, after initializer code allocates 0x8BE8 bytes and invokes constructor
0892BF90 at 0892C3AC. Other references include teardown/availability paths.
The getter has many callers across the executable; this is shared manager
state, not a proved audio-only object or a recovered original class name.
The caller/default interpretation comes from the inspected uses of those two
fields, not from inventing a guest firmware structure.

The sole direct grain-caller site remains 0892BD48, inside complete outer
routine 0892BB30–0892BE40. Its audio path acquires an object lock, checks source/
control flags and chooses processing paths, including non-ATRAC channel work.
After the grain call it may stop/clear a source, unlock and enter post-decode
routine 0892B818, followed by source/context status helpers. The post-decode
routine itself includes locking, source registry/control queries, ring index/
counter updates and floating-point/channel processing. It cannot be replaced
with successful no-ops merely to claim the outer routine returns. These larger
paths are inspected and reproduced as private disassembly, not executed here.

Build-AtracCallerProbe.ps1 now generates a fifth complete guarded AOT unit,
the 0x368-byte manager constructor. A prefix test supplies a reserved poisoned
object and executes the actual constructor, which writes 512/2048 and its real
stack/FPU-save prologue. It then genuinely stops at 089319DC, the allocator
manager lock absent from this probe's function table. Full RAM is compared
against only those two stores and exact prologue words. No allocation success,
initialized manager, global publication or returned constructor is fabricated.

This is deliberately a narrow probe boundary: manager lock/allocation helpers
already exist in the separate canonical boot corpus. The stop is not a new
normal-boot regression or proof that the framework cannot translate them.
Executing the complete constructor would require the proper allocator/lock
state and its remaining initializer/helper graph. Normal boot is still at
AVCODEC. The two actual stored values are read back and fed into a separate
caller fixture; the constructor's incomplete object is not presented as ready.

The new probe-atrac-default-grain.cpp exercises the complete native grain caller
with that 512-frame request and 2048-byte ring stride. Thread creation/start,
ID preload and explicit event timing follow the earlier isolated model. The
source and object initialization are still fixtures, and the delay is still
400 microseconds, not measured PSP latency or a 333-MHz timing model.

Both initial ring indices run two complete native invocations on each of four
private sources: 16 additional returned grain calls producing 1024 stereo
frames per context. They exercise native partial-copy/refill paths inside one
call and cached samples across calls, with actual import stops and continuation
dispatch for each decode. The observed event counts and residual frames are:

| Source | First/second call decode events | First/second call leftovers |
| --- | --- | --- |
| Menu | 1 / 1 | 433 / 1969 |
| PAC1 alignment 376 | 2 / 0 | 1692 / 1180 |
| PAC1 alignment 560 | 1 / 0 | 1168 / 656 |
| PAC1 alignment 744 | 1 / 0 | 527 / 15 |

The counts are identical for both starting ring indices. In particular, the
376-byte alignment source's short first valid chunk causes two separate real
decode waits during the first native invocation. The menu source consumes a
cached prefix on its second call before requesting another decoded frame.
Neither path was covered by the smaller 64-frame request.

An independent direct-decoder stream provides expected byte slices. At each
import stop, the test computes how much of the requested grain should already
have been copied and compares full RAM: real saved stack, old working PCM,
partial ring prefix, zeroed exhausted cursor/availability and retained local
metadata. It checks the native remaining-request/destination registers too.
Completion is compared with exact scratch-RAM decoder output and saved CPU,
then original game instructions resume. Final full-RAM checks cover complete
ring grains, latest working frame, stack locals and leftover accounting.

Backend positions and event counts/time are checked against the independent
decoder stream. Real epilogues preserve callee/GP/FPU/VFPU state; HI/LO are
checked against the native ring-stride product. No host helper replaces the
game's copy, fill, getter or refill loop. These observations still do not
establish general request sizes, all error/loop seams, outer manager control,
normal source loading or full PSP compatibility.

First expanded build and all cases passed without warnings:
local/reports/atrac-manager-defaults-first-run.log. Final run passes after
feeding actual constructor output into the fixture:
atrac-manager-defaults-final.log. The full script also reruns prior 64-frame,
budget/EOF/ring and opaque-SAS-access checks; none were removed. Caller maps
now also pin the constructor's explicit call at 0892C3AC. Generated units,
disassembly and all private audio remain ignored; no new dependency installed.

The unchanged normal binary was rerun separately:
atrac-manager-defaults-native-baseline.log, expected exit ten at unavailable
AVCODEC with full CPU/RAM and held semaphore intact. Main corpus remains 190
game routines; the five-unit audio probe is separate. No unchanged full corpus
rebuild, title/frame, gameplay, saves or in-game audio output claimed. Host PSP
service emulation remains; no CPU interpreter/JIT fallback was introduced.
Nothing published.

Follow-up: the real manager initialization/allocator context was already tested
by the canonical boot harness; its reuse is now covered in
atrac-manager-context-review.md. Next review the outer source-processing helpers
and normal source loading before enabling that path. Real latency/
shared-ME scheduling, SetData/module timing, normal multi-thread operation,
cached-loop parity, ATRAC3 fallback and Windows audio output remain missing.
The optional 222-MHz SAS estimate still does not apply to the 333/333/166 boot
request.
