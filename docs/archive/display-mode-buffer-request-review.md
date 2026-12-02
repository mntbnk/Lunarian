# Resumed display branch and deferred framebuffer request

Date: 2026-11-28. The `-DisplayModeBufferRequest` profile extends the ATRAC
load/display-wake checkpoint using the same321 AOT bodies/217 import wrappers.
No service behavior, game routine, interpreter/JIT or framework patch is added.

At virtual66734 display109 resumes its original08A0EFC4 continuation, with Main100
ready, input67552 next and DevModule102 parked until91684. Its original branch
reads the enabled-display flag and calls the actual framebuffer import08A2F6B0,
RA08A0F010, with address04088000, stride512, RGBA8888 and deferred sync1.
Complete source-derived entry/result CPU/FPU/VFPU/control predictions match.
The original branch has no RAM stores, and complete RAM/VRAM remain unchanged.

The existing framebuffer service accepts that request and queues it for83417.
Requests advances1->2. The already visible framebuffer remains04088000 with its
single earlier latch. This is another request for the same buffer, not newly
rendered content or a Windows presentation. No display-mode counters, GE
register/list state, semaphore token, input record or virtual time changes.
Every saved context, shared allocation and scheduler counter is checked.

This profile deliberately pauses in a diagnostic post-import observer after
the real successful service effect. `Display framebuffer request checkpoint`
is an instrumentation stop, not a missing service, PSP wait or game-generated
termination. The generated import wrapper checks `!rt.stopped()` before setting
PC to RA; therefore the stopped CPU remains at the import with result0 and the
original RA. Its following wrapper return and native epilogues have not run.

Do not resume this snapshot by re-entering the import or patching PC. A longer
profile must replay from the actual08A0EFC4 continuation with this observer pause
disabled, so the successful framebuffer request executes exactly once. Then
predict the actual stack restoration, five context dimension/format stores and
following GU writes against active context4. Preserve ready Main, input67552,
pending framebuffer83417 and loader91684; no direct timer jump is justified.

First fresh host build/native verification passed with expected diagnostic
exit10 in `local/reports/display-mode-buffer-request-first.log`. No compiler
or native assertion failure occurred. Reproduce the complete build with:

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -DisplayModeBufferRequest -IsoPath '<your ISO path>'
```

The complete reproduction passes all prerequisite suites, including25 ATRAC
refusals,24 angle cases,18 tangent inputs/AOT butterfly fixture, nine matrix/
cursor cases and18 display-peer refusals. Fresh321-body/217-wrapper generation,
compilation and actual native checks pass with expected exit10 in
`local/reports/display-mode-buffer-request-full.log`. Framework diff matches
its reviewed patch, tracked-asset audit is empty, and nothing is published.

PSP memory, display state, services, interrupts and timing remain host models.
CPU execution remains selected AOT with fixed native VFPU helpers and no
interpreter/JIT fallback. Private game/generated files and receipts stay ignored.
