# Recompiled render wrapper completion/resume — 2026-11-15

Follow-up: [outer caller probe](sas-outer-render-review.md) now exercises the real
lock/render/unlock/height-copy functions with explicit manager/thread/timing
fixtures. Active control rows and PSP scheduling remain unsupported.

An isolated guarded probe now connects the actual FFIV render and render-with-
mix wrappers to the diagnostic staged job. It executes real game init/source/
key setup, stops at each render import, completes real decoded/mixed output,
and explicitly dispatches the reviewed saved return address through the actual
AOT epilogue. A subsequent actual game height-query wrapper observes the
advanced envelope. No normal-game render provider or scheduler was installed.

The probe uses the same guarded generated unit and compile-only host-core
opt-in as earlier tests. It installs its two render handlers only in its own
runtime. Accepted continuations are the two reviewed import PCs/return PCs,
with the known 16-byte wrapper frame and saved probe return. An output buffer
overlapping that frame refuses before preparation. This is deliberately not
generic caller discovery or protection of arbitrary outer caller stacks.

Caller ID/generation, test clock/deadline and resume dispatch are explicit
fixtures. Encoded audio is synthetic. The job computes real samples and returns
success only after a valid completion; no render result or output is mocked.
The generated import stub leaves PC at the import on stop. Completion changes
only v0, then the harness dispatches the checked saved RA. It does not reenter
the import or guess a general resumable program counter. The existing exclusive
snapshot/no-intervening-mutation limits still apply. There is no timer, thread
switch, Media Engine queue, automatic scheduler resume or Windows playback.

Checks cover both wrappers:

- Real init wrapper sets grain 64 and the game flag; real source/key handlers
  prepare the VAG voice with explicit envelope/gains.
- At stop, full CPU equals the import snapshot. Core map and all RAM remain
  unchanged apart from the exact saved-RA stack word.
- Early completion refuses without changing that boundary. Completion publishes
  real output and voice time with only v0 changed in CPU. Plain rendering shows
  modeled startup/sample values; mix rendering combines actual preexisting
  samples with requested gains, producing 16884 in both tested channels.
- Resumed AOT epilogues restore SP/RA, preserve HI/LO and FPU/VFPU bits, return
  zero once, and do not submit a second job. Exact full-RAM changes are checked.
- The real height wrapper reports the completed voice's maximum envelope.
- Aligned output/frame overlap, unreviewed direct-import continuation and late
  malformed-predictor preparation refuse without a job/result or partial output/
  core mutation. Exact import CPU and expected RAM are checked on refusals.

The first run passed both successful render paths but failed its overlap test:
the chosen stack address was not 64-byte aligned, so FFIV's wrapper returned its
address error before reaching the handler. Changed the fixture to an aligned
buffer spanning the saved frame. No render implementation change was needed.
Failure retained: local/reports/sas-render-resume-first-run.log. Strengthened
final run passes without warnings: sas-render-resume-probe.log. Existing 46-case
wrapper/host-core/playback tests pass as part of that run; standalone job tests
pass in sas-render-resume-job-regression.log. Default adapter/layout policy did
not change. Full build chain includes this probe through Build-SasHostCoreProbe;
no full old corpus rebuild for isolated unlinked work.

Normal baseline still refuses unavailable AVCODEC with expected exit 10 and
preserved CPU/RAM, pending requests and held semaphore: sas-render-resume-native.log.
Main corpus remains 190 routines; no module provider or normal sound adapter
enabled. No in-game audio, rendered frame or title-screen advance. Game code is
native AOT with host PSP services, no interpreter/JIT fallback. Assets/generated
game code remain ignored; nothing published.

Next: execute and validate the actual outer lock/render/unlock/height-copy
callers, then connect explicit scheduler wait/completion/resume. The lower
wrapper test must not be treated as proof of that missing integration.
