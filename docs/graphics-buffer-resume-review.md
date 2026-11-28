# Cursor commit, buffer configuration and ready-peer display wait

Both new continuation profiles select321 AOT bodies/217 import wrappers.
Original cursor setter08A0F450 (0x10 bytes including its delay slot) commits
context4's cursor to aligned+12. Existing original graphics configuration then
calls the already recompiled draw/display helpers.

The draw helper appends D2000003,9D000200,9C000000 to the actual command buffer,
so it now contains six original words and context cursor=aligned+24. It stores
format3/480x272 in the five GU contexts and retains depth offset110000 and
stride512. Since that depth buffer already exists, its automatic depth/MULT
branch is not taken; HI/LO are preserved. Display configuration enters the
actual sceDisplaySetMode stub08A2F6A0 with0/480/272, RA08A0EFC4, at time50050.

Main100 is ready. The previous display service supported only the last-running-
thread path and atomically refused this call. `-GraphicsBufferResume` retains
that bounded behavior, requiring exact final CPU/RAM/VRAM and the actual service
refusal without pretending the mode request returned successfully.

## Ready-peer service extension

`DisplayModeServices` now has an explicit `allow_ready_peer` capability, false
by default. The latest `-DisplayModePeerWait` profile enables it before binding.
When another thread is ready, the service reuses the existing strict timed-result
preflight and wait-staging API. With no ready peer it preserves its existing
idle path. Both paths use the existing diagnostic next-vblank deadline policy;
this change does not establish hardware timing accuracy or add a renderer.

The actual repeated request now stages Wait{109,08A0EFC4,66734}, retains its
mode metadata, and posts a delayed handoff from109 to ready Main100. The owner
context is saved with its result and resume PC for later execution. Time remains
50050, Main has not yet been selected, no timer is committed, and the display
request has not completed. The earlier input50868 and loader66684 remain ahead
of the display deadline66734. The next native action must commit the handoff
after the current native frames have unwound, then execute Main's original code.
No wait completion, mode-return epilogue or following configuration is claimed.

`GraphicsBufferResumeChecks` independently predicts six original entry contexts
and complete RAM images: setter, configuration wrapper, draw buffer, display
buffer, display configuration and mode stub. The stopping HLE result is checked
after native unwind because Runtime intentionally skips its normal post-import
hook for stopping handlers. Refusal and supported-wait profiles each require
their exact result, stop reason, mode state and pending state.

The outer arena check retains exact heap/accounting, but permits precisely one
additional timed-result request and the explicitly verified pending handoff in
the supported profile. All saved contexts stay identical except109, whose full
expected saved context is checked. Timer serial, expired waits, completed
handoffs/switches and idle resumes remain unchanged. Heap partition, object/
arena publication, released manager lock, current framebuffer04088000, input,
SoundMain semaphore and complete GE register/list state remain checked.
There is no new GE submission or pixel write.

## Tests, failures and reproduction

New `scripts/Test-DisplayModePeer.ps1` tests the stateful service separately:
exact request/result/owner snapshot, real Main handoff, an earlier external
event horizon preventing a timer jump, loader66684 before display66734, owner
wake and exactly-once completion. Eighteen atomic refusals cover disabled
capability, IRQ/callback state, bad dimensions/return address, malformed ready
queues, invalid peers/timers, pending request and scheduling limits. Full CPU,
RAM/VRAM, saved-context and request-state comparisons pass. The old idle display
suite also passes. Both use existing PSP thread/interrupt/timing models, not
Windows display-mode changes or a fabricated scheduler result.

First native `graphics-buffer-resume-first.log` and diagnostic
`graphics-buffer-resume-diagnostic.log` failed because my prediction omitted
the draw helper's original V0=9D000000 temporary. Source08A0F134 confirms the
LUI; only the expectation was corrected. `graphics-buffer-resume-corrected.log`
then failed the expected result count because a stopping handler has no normal
post-import notification. Inspecting Runtime's guard corrected the observer to
verify that result after unwind, without weakening CPU/RAM/state assertions.
`graphics-buffer-refusal-verified.log` passes at the real idle-only service gap.

New service tests pass in `display-mode-peer-first.log`; compiler indentation
warnings in that test source were cleaned, and `display-mode-peer-clean.log`
passes without those warnings. `display-mode-idle-regression.log` records the
older suite. `display-mode-peer-native-first.log` passes the first native staged-
wait run with the capability enabled. All these private receipts remain ignored
under `local/reports`; no guest instruction/data patch forced progress.

Reproduce the focused tests with `scripts/Test-DisplayModePeer.ps1`. Reproduce
the latest complete profile with `scripts/Build-AvcodecLoadProbe.ps1
-DisplayModePeerWait -IsoPath <your-ISO-path>`. It includes previous suites,
24 angle cases,18 tangent inputs/AOT butterfly fixture, nine matrix/cursor cases,
the new display-peer suite, fresh321-body generation/compilation and actual
native execution. All prerequisite suites, isolated cases, the new ready-peer
suite, fresh321-body/217-wrapper generation and compilation, and actual native
staged-wait verification pass in `local/reports/display-mode-peer-full.log`.
Expected diagnostic exit10 denotes the checked staged wait, not gameplay.

The CPU path remains AOT with fixed native VFPU helpers. PSP memory, services,
interrupt masking, timing and GE state are still host models. No interpreter/
JIT fallback, host rendering or framebuffer presentation was added. The reviewed
external framework patch remains unchanged; game/generated assets stay ignored.
