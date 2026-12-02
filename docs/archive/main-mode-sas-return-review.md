# Main's display-wait handoff and the SASCORE loader return

Date: 2026-11-28. This continuation reuses the existing 321 AOT bodies and
217 import wrappers. No new game body, service success path, interpreter or JIT
is added. Two opt-in checkpoints extend the previous staged display wait.

## Original Main continuation

`-MainAfterModeWait` commits the actual pending display109 -> Main100 handoff
after native execution has unwound. The existing scheduler parks display109
until66734 and selects Main's exact saved CPU context at088F0EE0. Time remains
50050; no RAM/VRAM or saved context changes during that handoff. The display-mode
request remains pending, and DevModule's earlier66684 deadline remains intact.

Main executes its original third management loop. The loop counter advances
2->3, four native manager lock/unlock pairs complete, the storage path executes,
and seven live-worker status queries return their existing800201A4 result. Main
then requests its next vblank at66734. Complete final CPU/FPU/VFPU/control state
and RAM/VRAM match source-derived predictions; the only net RAM change is the
loop counter. Entry contexts, original route, query order, lock targets/results,
saved contexts and scheduler accounting are checked independently. Released
native lock objects and unchanged framebuffer/GE state remain checked.

At this checkpoint Main's vblank is staged, display109 is already delayed,
and the earlier controller event50868 prevents a timer jump. Receipt:
`local/reports/main-after-mode-wait-first.log`. This first native run passed.

## Earlier input and actual SASCORE return

`-SascoreReturn` includes the previous checkpoint. It explicitly supplies the
next neutral diagnostic input at50868; this is declared test input, not host
controller polling or a reconstructed historical key. The three unread records
17502/34185/50868 retain zero buttons and centered axes. The next sample deadline
is67552. No guest input reader consumes these records in this continuation.

The existing idle scheduler commits Main's vblank and selects the real
DevModule102 timer at66684, before both Main/display66734 and input67552.
It restores the exact loader context at0891D848 with the previously delayed
SASCORE result0. No saved CPU context or guest RAM/VRAM is changed by arbitration.
Timer serial, one newly committed vblank, one expired ordinary delay and the
actual handoff/idle counters are checked exactly.

Original loader code follows its existing success branch, advances index1->2,
reads the real pending flag, and calls original module mapper0891D32C.
That mapper reads302 from the original module table. The actual utility-load
import08A2F420 receives302 with return address0891D848. Both mapper and import
entry contexts match complete source-derived CPU predictions. This path has no
stores; complete RAM/VRAM remain identical.

The host stops at `Utility module backend unavailable: 0x00000302`.
It does not return a fabricated module ID/result, allocate substitute resources,
claim ATRAC3PLUS loaded, initialize audio or execute beyond that import.
The module registry still contains only300/301, loads2, attempts4 and
unavailable2. Those attempts include the earlier explicitly checked unavailable
SASCORE request before its opt-in load-state retry; this is a diagnostic history,
not four successful module loads.

Main remains on vblank66734, display109 remains on its ordinary mode wait66734,
and SoundMain remains on the contended COModule semaphore4000 with no token
granted. The mode request has not completed. Framebuffer metadata still selects
04088000/stride512/RGBA8888 with one earlier latch; no new GE list, rendering or
Windows presentation occurs. All saved contexts, input, semaphore and complete
GE register/list state are checked by the composed host.

## Reproduction, limitations and next work

Run from the project directory:

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -SascoreReturn -IsoPath '<your ISO path>'
```

Use `-MainAfterModeWait` for the earlier staged-Main-vblank checkpoint.
The fast development run `local/reports/sascore-return-first.log` passed with
native diagnostic exit10. The complete reproduction regenerates all321 bodies,
recompiles the host and game code, and runs the prerequisite service/CPU suites
before checking the actual native stop. Exit10 denotes the verified diagnostic
boundary, not playable compatibility. Game data, generated code and receipts
remain ignored under `local/`. The reviewed framework patch is unchanged.

The complete `-SascoreReturn` reproduction passed all prerequisite suites,
24 angle cases,18 tangent inputs plus the AOT butterfly fixture, nine
matrix/cursor cases, and the ready-peer display suite including18 refusals.
Fresh321-body/217-wrapper generation, compilation and native checks passed
with expected exit10 in `local/reports/sascore-return-full.log`. No failed
compiler or native assertion run occurred in this batch. The tracked-asset
audit is empty, and the external framework diff matches its reviewed patch.

The next dependency is302's actual load-time contract. The earlier
[module-load review](module-load-gate-review.md) records its reference0x8000
allocation and ATRAC load/version notification. Reusing300/301's ownership-only
contract would omit these requirements. The existing isolated decoder does not
supply this module contract or a complete guest ATRAC API. Review allocation
ownership/lifetime, version effects and scheduling before enabling it; keep
unsupported subsequent media APIs explicit.

CPU execution remains native AOT, including fixed native VFPU semantic helpers.
PSP memory, services, interrupts, controller buffering, virtual timing and GE
state still use host models. The bounded timing policy is not measured PSP
hardware latency. No interpreter/JIT fallback or new hardware model is added.
