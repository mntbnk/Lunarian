# Main-loop idle vblank and simultaneous timer selection

`-MainLoopWait` adds original getter088F0CD8 (12bytes), reads the actual clear
loop flag, and follows the original loop into seven worker-status queries and
its next vblank wait. Full CPU/main-RAM/VRAM checks cover getter/group entries,
all helper arguments/frames, real active-thread results800201A4, group return
and the exact wait boundary. The corpus is255 AOT routines/217 import wrappers.

`-MainIdleVblank` explicitly enables the idle vblank policy. Its existing
checked idle-timer record now carries a vblank kind. Staging saves the real
zero result/return context and deadline33367 without advancing time, allocating
a committed timer, releasing peers or incrementing committed wait counts.
Commit uses the common idle arbiter, honors earlier/equal external events and
preserves timer FIFO/priority rules. Vblank wait/expiry statistics are distinct
from ordinary delay statistics. The policy defaults off; old ready-peer vblank
behavior and earlier diagnostic profiles remain available.

Tests cover exact stage CPU/RAM/VRAM, saved context, coincident display/vblank
timers, FIFO versus priority winners, an earlier timer, retained semaphore and
later timer, separate accounting, external-event refusal, nine atomic unsafe
stage refusals and disabling the policy before commit. The native probe verifies
all seven real worker queries and the original Main100 vblank request, stages
it at18684 and arbitrates the two real33367 deadlines. Actual priorities select
display109 atPC08A0EFC4; Main100 stays ready with saved PC088F0EE0. All saved
contexts, full RAM/VRAM, loader41684, SoundMain4000, input and stalled GE survive.
The selected native continuation is not executed by this profile.

This remains a diagnostic60000/1001 display cadence, not PSP instruction-cycle
or GPU timing accuracy. A timer expiry does not render a frame or advance a GE
stall. Display-mode completion is tracked separately from selecting its worker.
The service emulates PSP scheduling; the guest routines execute native AOT code
without CPU interpreter/JIT fallback. Assets and private results remain ignored.

```powershell
./scripts/Test-IdleVblank.ps1
./scripts/Build-AvcodecLoadProbe.ps1 -MainIdleVblank -IsoPath '<own ISO path>'
```

Initial passing private receipts: `local/reports/idle-vblank-tests-first.log`,
`main-loop-wait-first.log` and `main-idle-vblank-first.log`. Full-script evidence
and subsequent display-return work are recorded in the investigation log.

The complete `-MainIdleVblank` reproducible build and native run subsequently
passed, receipt `local/reports/main-idle-vblank-full.log`. All prerequisites,
including the existing delay/display/controller service suites, passed with the
tagged idle timer change. No prior diagnostic behavior was replaced.

`-DisplayReturn` then completes the actual display-mode wait once at the
selected UID109 context and executes its original continuation. The guard reads
the actual global display-enable value0, so the original branch does not call
framebuffer publication. The native configuration restores its frame; the
display-buffer routine writes the same actual format/width/height into its five
contexts, restores its frame and returns to the caller. A full independent
CPU/main-RAM/VRAM prediction passes at next uncompiled depth-buffer helper
08A0F5EC, RA0891E820, base00110000 and stride512. This is neither a fabricated
frame nor a framebuffer success result. Display-mode completion count is1;
repeated completion is refused. Main remains ready, sample unread and GE
registers/lists unchanged. Initial receipt `local/reports/display-return-first.log`.

Critical review added three more atomic commit refusals: a callback queued on
another blocked worker after stage, a deadline that no longer matches the next
diagnostic vblank phase, and an existing timer order beyond the committed serial.
The common arbiter now rechecks all callbacks and timer orders for a staged
vblank, and its deadline must remain the next phase. Together with disabling
the policy, these are four commit refusals, alongside nine stage refusals.
Independent receipt `local/reports/idle-vblank-review-guards.log` passes.

Next reviewed original body is depth-buffer writer08A0F5EC,84bytes through its
return delay slot. Its real caller supplies base00110000/stride512. It should
write two command words and replace the previous automatic depth address in GU
state, while the GE list stays stalled. The next implementation must compare
those original effects and command pointer movement, then inspect its actual
next caller; it must not treat command emission as GPU execution or rendering.

Final `-DisplayReturn` full reproducible build, every prerequisite suite and
native checkpoint passed (exit10): `local/reports/display-return-full.log`.
This includes the three review-added commit guards above. Its last native
boundary is the uncompiled depth-buffer helper, not a running frame or game.

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -DisplayReturn -IsoPath '<own ISO path>'
```
