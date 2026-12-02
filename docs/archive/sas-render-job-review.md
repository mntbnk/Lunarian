# Exclusive render completion model — 2026-11-15

Follow-up: [render-wrapper resume probe](sas-render-resume-review.md) now executes
the actual lower FFIV wrappers around this component using explicit test resume.
Outer mutex callers and PSP scheduling remain unimplemented.

Added a diagnostic prepare/complete/cancel component for real backend sound
work. It is not bound to either PSP render import and is not a scheduler.
Normal boot never creates these jobs. Its purpose is to test an atomic output/
voice/result boundary before implementing the caller wait/resume contract from
the [render audit](sas-render-contract-review.md).

Preparation validates the bound runtime, registered core, active source
ownership, output extent/layout/grain, default effect state, output/core
overlap and explicit caller/deadline fields. It snapshots main RAM, complete
host cores and CPU bits, renders a staged mixer into private RAM and retains
the resulting output/voice state. No caller RAM, core state or result is
published. Only after successful preparation does it acquire a serial-numbered
exclusive lease on the adapter. All existing adapter handlers explicitly stop
while that lease is pending; no PSP busy error or successful wait is invented.

Completion requires the same caller token, a reached test deadline, the same
lease and unchanged CPU, main RAM and full core map. It commits the checked
output range, staged core and v0=0, releasing the lease. The fixed-size core
assignment is checked at compile time to be nonthrowing. Refusals leave the
job pending without publishing anything. Explicit cancellation or destruction
discards staged work and releases its own lease; completion cannot repeat.
An adapter also records its bound runtime to reject cross-runtime jobs.

Limits are intentional and substantial:

- Caller ID/generation, dispatch/interrupt flags, held-lock bytes and deadline
  are explicit test fixtures. The component does not query a PSP thread,
  authenticate lock ownership, estimate real latency, wait or resume a thread.
  It leaves the runtime's stopped state/program counter unchanged.
- One exclusive job blocks all adapter services, including queries. There is
  no concurrent voice/control activity, Media Engine queue or multi-job model.
- Full main-RAM snapshots make this diagnostic implementation expensive. They
  are comparison guards, not write watches. External writes/changes restored
  to the same values (ABA) are not detected. No guest execution or external
  mutation is permitted during a job. VRAM is not snapshotted; sources/output
  are restricted to main RAM. This cannot be used as a general scheduler yet.
- Only adapter-owned active VAG sources are admitted. Existing unity-pitch,
  decoding and envelope limits remain. Effects must be at the modeled default;
  stereo wet-send refusal still applies. Output overlap with actual scheduler/
  mutex structures needs caller integration; a synthetic held-lock fixture is
  only checked for preservation outside the output range.

Tests initialize the real host service model through its handlers and use
synthetic encoded data. They do not execute a newly recompiled caller. Checks
cover private preparation, real decoded samples/source advancement at commit,
input mixing with actual preexisting samples, exact output range/canaries,
saved CPU bits with only v0 changed, and unchanged held-lock fixture bytes.
Early/wrong owner/generation/dispatch, CPU NaN-bit changes, source/output/lock
RAM changes, core changes, stale lease and duplicate jobs/completions refuse.
All four handler families refuse unchanged during the lease. Cancel/destructor,
invalid core overlap/alias/range/grain, source/output overlap, interrupt/dispatch,
zero owner, deadline, cross-runtime, serial overflow, effects, unowned source
and malformed predictor paths are covered. The pending/decode failures do not
partly commit output or voice state.

Initial and strengthened tests passed without warnings:
local/reports/sas-render-job-first-run.log and sas-render-job-probe.log.
Existing 46-case wrapper, guarded host-core/playback, default-policy adapter
and guarded missing-layout regressions pass in sas-render-job-wrapper-regression.log,
sas-render-job-adapter.log and sas-render-job-gated.log. The full build chain
now includes Test-SasRenderJob.ps1; no full old corpus rebuild for this isolated
unlinked component.

Normal boot still stops at unavailable AVCODEC (expected exit 10), preserving
CPU/RAM, pending requests and held semaphore: sas-render-job-native.log. Corpus
remains 190 routines and no normal sound adapter/module provider is enabled.
No rendered frame/title screen/in-game audio or Windows sound output claimed.
Game code stays native AOT with host PSP service models, no interpreter/JIT
fallback. Assets/generated code stay ignored; nothing published.

Next: connect a reviewed job boundary to actual caller lock/render/unlock/
height-query execution, then implement explicit scheduler completion/resume and
Media Engine timing rules. The exclusive fixture model must not silently be
treated as that implementation. Genuine codec/module support is still needed.
