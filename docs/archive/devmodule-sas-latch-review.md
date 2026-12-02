# DevModule's next load and the first native framebuffer latch

The continuation uses the same283 AOT bodies/217 import wrappers. Actual
DevModule resumes0891D848 at41684 after its earlier AVCODEC load. Its original
success branch advances the request index0->1, reads that slot's real flag and
runs original mapper0891D32C. The next call at08A2F420/RA0891D848 requests301
(SASCORE). Full helper/import CPU predictions, complete RAM/VRAM and saved
contexts match; this short original path has no stores. Without an enabled load
contract it stops at the real unsupported service and does not publish a result.
`local/reports/devmodule-return-discovery.log` is explicitly exploratory and
deliberately throws without a prediction claim.

The [primary PPSSPP utility implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUtility.cpp)
was inspected for301's load requirements. Its module entry has zero allocation,
no dependencies and no load notification callback. Its HLE loader retains the
loaded-module entry and applies a25000us result delay. This supports a bounded
load-state contract; it does not establish SAS synthesis or guest-core layout
compatibility. That delay is a reference policy, not measured PSP timing.

The new opt-in contract retains301 in the existing module registry without a
dummy backend, guest allocation, SAS-core initialization or API registration.
Other unsupported modules still stop. Duplicates retain their delayed
already-loaded result. The original300 registry is now explicitly passed through
the diagnostic checks, so adding301 preserves its ownership and counters.
Normal utility timing can also stage the last running thread via the scheduler's
existing validated idle-result path. It cannot bypass pending waits, invalid
contexts, callbacks or earlier timers. No extra DelayThread overhead is added.

Native retry at the stopped301 import retains loaded{300,301} and stages
DevModule102 until66684, still at41684. The diagnostic records one unsupported
attempt before enabling the contract and retrying the same import: attempts3,
loads2, unavailable1. No guest error return was consumed or patched. Full CPU,
RAM/VRAM, saved contexts, timing counters, SoundMain semaphore and GPU state pass.
Receipt: `sas-module-load-first.log`. The module's post-load body has not resumed.

The next event is the already queued framebuffer/vblank50050, before input50868
and loader66684. An ordinary timer jump with the framebuffer deadline as its
external limit correctly refuses. A new joint operation asks the existing idle
scheduler to validate the complete timer plan, then publishes the pending buffer
in its pre-commit event callback before releasing the two vblank waiters. Earlier
timers, coincident external events, invalid LCD state or unsafe scheduler state
refuse without publishing either buffer metadata or timer/CPU changes. This uses
the scheduler's existing priority/FIFO selection; no game instructions execute
between latch and waiter release.

In the native path framebuffer04088000/stride512/RGBA8888 becomes the retained
current buffer at50050. Main100 and display109 expire their real vblank waits;
display109 wins and its exact saved CPU at0891EAB4 is selected, with Main ready.
DevModule parks until66684. The real RAM and VRAM bytes remain unchanged. The
selected display continuation is not executed by this profile. This is a display
metadata latch, with no renderer, host window or image presentation. Pending
input50868 and the contended SoundMain semaphore are preserved.

`Test-UtilityModules.ps1` covers the new contract, delayed duplicate, missing
timing, provider conflicts, absence of SAS-core APIs and10 atomic idle scheduling
refusals, plus all existing module/provider/timing regressions.
`Test-DisplayFramebuffer.ps1` adds the joint latch, actual idle park/timer release,
priority/FIFO selection, unchanged pixels and8 atomic refusal cases. These unit
runs and both fast native checks passed on their first checked runs. Private
receipts: `sas-module-load-tests-first.log`, `framebuffer-latch-tests-first.log`
and `framebuffer-latch-first.log`.

Reproduce the combined profile with
`scripts/Build-AvcodecLoadProbe.ps1 -FramebufferLatch -IsoPath <your-ISO-path>`.
Earlier `-DevModuleReturn` and `-SasModuleLoad` boundaries remain available.
The full combined profile passes all prerequisite suites, fresh283-body/217-wrapper
generation and compilation, and actual native diagnostic exit10. Receipt:
`local/reports/framebuffer-latch-full.log`. Exit10 denotes the verified boundary,
not gameplay or a displayed image.
CPU execution stays AOT; module ownership, timed waits, GPU registers and display
metadata remain host models of PSP services/hardware. No interpreter or JIT was
added. SAS playback, guest-core layout, general display IRQ delivery and nonempty
GU callback execution remain separate unsupported requirements.

Next original instruction0891EAB4 calls missing graphics-object routine0891E908.
Its inspected body sets VRAM-related object fields, queries EDRAM and allocates
another object. Its code and dependencies must be recompiled and checked before
claiming that initialization completes. Private disassembly is retained under
`local/reports/display-next-object-update-inspection.txt`.
