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
