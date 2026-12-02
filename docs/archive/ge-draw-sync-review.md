# Bounded DrawSync and native GU return — 2026-11-27

`scripts/Build-AvcodecLoadProbe.ps1 -GuDrawSync -IsoPath '<own ISO>'` adds a
completed-work DrawSync contract to the previous 244-routine/217-wrapper profile.
It does not add drawing or a renderer. Both synchronization calls explicitly
use DiagnosticSynchronousNoCharge: no GPU cycles or asynchronous queue timing
are modeled.

The contract validates every retained list before returning completion. Waiting
mode zero requires the supported non-interrupt, dispatch-enabled context and
retires completed lists; polling mode one preserves them. Retired list records
remain as diagnostic history, but subsequent ListSync refuses their IDs. This
host does not yet recycle retired IDs, so its diagnostic capacity remains 16
submissions. Unsupported modes, context/timing, and incomplete work stop before
any list is retired. The empty idle queue also completes without inventing work.

Retirement is important: the inspected pinned primary
[GPUCommon DrawSync implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/GPU/GPUCommon.cpp)
marks completed slots unavailable on the waiting path when completion has been
reached. A constant zero handler would omit that state change. Reference behavior
was used independently; no implementation source was copied or linked.

The narrow native binding admits only started/current worker 0x109, the existing
safe-call guard, PC 0x08A2F680, RA 0x08A0EA38 and SP 0x09FABE40. Table/counter
ownership survives observer destruction. It calls the real state contract and
changes only v0, retired-list metadata and its host call counter. All guest RAM,
VRAM and the rest of the CPU context must stay intact across the service.

The game's original continuation sets its GU initialization marker at
0x08AF6180 to one, returns zero, restores its saved registers/stack and resumes
the caller at 0x0891EA24. That caller prepares the next configuration helper at
0x08A0EA9C (RA 0x0891EA3C). The marker describes completion of this state-only
initialization path; it does not prove graphics rendering works. Observers
predict and check those original stores/restores without performing them.

The standalone suite tests actual synthetic list processing before draw polling
and waiting, validation of multiple lists before any retirement, retired-ID
refusal, idle empty queues, and unchanged registers/full CPU/main-RAM/VRAM.
The first standalone build passed with misleading-indentation warnings in two
test lines; the independent statements were split onto separate lines before
the full build. Receipt: local/reports/ge-draw-sync-contract.log.

General active-list waits, stall/callback processing, command transfers, nonempty
palette loads, rendering and display presentation remain unsupported. CPU
execution stays AOT with no interpreter/JIT fallback; GE command processing and
these services are PSP hardware/service compatibility work.

The full native checkpoint passed at missing function 0x08A0EA9C, RA 0x0891EA3C,
restored SP 0x09FABE70, UID 0x109. The original marker store, return value,
register restoration and caller arguments matched the independent prediction.
DrawSync entry/return and final complete CPU/main-RAM/VRAM, list retirement and
all earlier heap/object/worker proofs passed. Time remained 16684 us with
deadlines 16800/17684/41684 unchanged. The full prerequisite/contract suites
passed without the earlier test indentation warnings. Evidence:
local/reports/gu-draw-sync-first.log. No native compile/runtime failure occurred.
Headers compile with/without macros; no new routine or framework patch was
needed. Next: inspect/recompile the configuration helper at 0x08A0EA9C and check
its actual command-buffer requirements.
