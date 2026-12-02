# Bounded GE state-list processor — 2026-11-27

## Supported work

`scripts/Build-AvcodecLoadProbe.ps1 -GuStateList -IsoPath '<own ISO>'` enables a
state-only GE frontend alongside the existing EDRAM, event-flag and callback
registration services. It keeps the same 244 AOT routines and 217 import
wrappers. Game CPU execution remains AOT, without interpreter/JIT fallback.
The GE command stream is hardware work interpreted by this compatibility
frontend; it is not recompiled PSP CPU code.

GeStateListServices processes ordinary GE configuration-register writes,
BASE/OFFSET and derived vertex/index addresses, morph-weight command values,
and five matrix streams (bone/world/view/projection/texture). Matrix writes
retain their exact expanded float bits, advance the number register and reset
the data register's visible command value. The same payload written twice
affects two successive matrix elements. Unwritten matrix elements/registers
remain explicitly unknown, rather than being filled with pretend defaults.
CPU matrix-query alias behavior is not implemented or exposed.

The diagnostic cold-start address policy defines BASE and OFFSET as zero.
This is an explicit host policy, not a measured PSP power-on state. It matters
because the game writes vertex/index addresses before its own BASE command.
Other already-defined state persists between successful submissions. Valid
matrix slots are supported; reserved/out-of-range matrix data writes stop
instead of pretending complete hardware cursor/alias behavior.

Only no-stall, callback-ID -1, null-options submissions are accepted. The
frontend has no drawing/transfer/cache workload, so a zero-length palette load
copies no bytes, texture flush has no resident cache to invalidate, and texture
sync has no outstanding texture operations. These operations are counted;
nonzero palette loads and reserved flush/sync payloads stop explicitly.
Configuration writes alone do not validate their eventual rendering behavior.

A list completes only when a supported FINISH is immediately followed by END.
Nonzero FINISH tokens, unsupported control flow/SIGNAL, primitives, transfers,
unknown commands, bad addresses, an unterminated 4096-word budget, callback or
stall requests all stop. List-sync/draw-sync and all rendering remain unbound.

Successful submissions retain their start/next-PC, command count, FINISH and
completed state. IDs 0x35000000..0x3500000F are a bounded diagnostic allocation
policy; no hardware ID or capacity equivalence is claimed. This frontend is
synchronous: supported state commands really execute before the ID is returned,
with a memory barrier at publication. It does not mark an unprocessed list
complete, or supply synchronization success merely to advance startup.

The processor works on a private candidate state and publishes only after a
valid terminal pair. Refusals preserve registers, list IDs/objects and guest
CPU/RAM/VRAM. This transaction is a deliberate diagnostic policy: hardware may
already have executed a prefix before encountering a fault. Scheduler/GE cycle
charging and concurrent queued execution are not modeled, so diagnostic time
does not advance. This is not a cycle-accurate or asynchronous PSP GPU.

## Inspection and provenance

The actual local VCS frontend was inspected around execute_ge_list and
update_ge_transform_state. Its default path stores commands for future renderer
support; that is insufficient evidence for all FFIV state effects. In particular,
streaming matrices need more than retaining the last command. No VCS backend,
configuration, assets or generated code were imported.

Command meanings and side effects were independently cross-checked against
pinned primary sources:

- [PPSSPP command definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/GPU/ge_constants.h).
- [PPSSPP software GE implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/GPU/Software/SoftGpu.cpp), particularly matrix number/data writes, zero-block palette loads and texture flushing.
- [PPSSPP common GPU implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/GPU/GPUCommon.cpp) for execution architecture.

Reference behavior informs this independent implementation; no reference
implementation source was copied or linked. Broader renderer and hardware
behavior in those sources is not claimed here.

## Validation and remaining work

`scripts/Test-GeStateList.ps1` tests nonzero address/configuration effects,
streamed matrix bit patterns, identical repeated writes, preserved nonzero
unwritten tails, number masks, last valid slots/nonwrapping cursors, terminal
pair/lifecycle, empty palette/cache operations, mapped aliases and distinct IDs.
It also checks complete CPU/main-RAM/VRAM, atomic refusals for unsupported
commands/arguments/ranges/budgets/capacity, handler lifetime and unbound list
sync. Evidence: local/reports/ge-state-list-tests-first.log and
ge-state-list-tests-boundaries.log. The synthetic fixtures contain no game data.

One full build attempt failed before game-probe generation: overlapping test
builds targeted the same Windows executable, and the linker could not replace
the in-use output. Evidence: local/reports/gu-state-list-first.log. This was an
orchestration error, not a game execution result; subsequent builds must run
sequentially when they share output paths.

The sequential retry passed the full native checkpoint and prerequisite suites.
The actual private list consumed 212 words through 0x08AB53EC, with next PC
0x08AB53F0. All 212 distinct command-register images matched zero payloads,
except the five advanced matrix-number registers (one). Each matrix's first
element became zero, while its unwritten elements remained unknown. Derived
addresses stayed zero; one empty palette load, texture flush and texture sync
were observed. The retained list has a verified terminal pair and completed
state. No rendering command was accepted or executed.

The service entry/return matched complete CPU/main-RAM/VRAM expectations. The
original caller stored list ID 0x35000000 at 0x08AF6198 and called ListSync
with that ID and mode zero. Execution stopped at the expected missing import
03444EB4, PC 0x08A2F650, RA 0x08A0EA30, SP 0x09FABE40, worker UID 0x109.
Full final CPU/main-RAM/VRAM and all earlier heap/object/worker proofs passed.
Initialization flag 0x08AF6180 stayed zero. Diagnostic time remained 16684 us
and deadlines 16800/17684/41684 were preserved. Evidence:
local/reports/gu-state-list-retry.log. The accepted native exit code 10 is this
checked diagnostic stop, not normal game completion. No native runtime failure
occurred. Standalone headers pass with and without the new macros.

The next service after this initialization list is ListSync, followed by
DrawSync. They need state-derived results and an explicit timing/scheduling
contract before binding. Later lists will additionally require geometry,
textures, palette loading, rasterization, actual callback delivery, transfers
and display presentation. The VCS reuse assessment remains relevant; a complete
renderer has not been integrated by this change.

## Follow-up: completed-list synchronization contract

The read-only completed_sync_result helper is now tested separately. It returns
completion only for a retained, processed FINISH/END list. Mode zero requires
dispatch enabled and a non-interrupt context; mode one polls without those
waiting constraints. Unknown IDs, unsupported modes and incomplete records are
refused without changing the result output or retained state. This follows the
completed-list/context distinction in the pinned GPUCommon::ListSync reference
above; it does not implement waiting on active lists or PSP error codes.

Timing must explicitly select DiagnosticSynchronousNoCharge. Unknown timing
refuses the operation, so a future caller cannot accidentally interpret absent
timing as supported hardware behavior. This policy matches only the current
synchronous state-list diagnostic, not measured PSP service costs. The primary
sceGeListSync reference also has an approximate service-cycle charge; that has
not been adopted as a hardware measurement.

Tests process a real synthetic list before checking wait/poll, eight refusal
cases, polling in a non-waitable context and complete CPU/main-RAM/VRAM/retained
state preservation. The full state-list suite still passes. Evidence:
local/reports/ge-completed-sync-contract.log. No new build/runtime failure.

This increment does not bind the helper to game HLE, change the native corpus,
or advance the verified native stop. Next: verify the worker's actual waiting
context, bind the explicitly selected policy and check the original continuation
at DrawSync. No full native rebuild was needed for this unbound helper-only
increment; the last native receipt remains gu-state-list-retry.log.

## Follow-up: narrow native ListSync binding

`-GuListSync` selects the prior state-list corpus and explicitly enables the
DiagnosticSynchronousNoCharge policy for ListSync. Only the known ordinary
worker call site is admitted: current started worker 0x109, PC 0x08A2F650,
RA 0x08A0EA30 and SP 0x09FABE40. Actual ThreadServices state must have no pending
handoff/idle continuation and must pass its existing interrupt-enabled safe-call
guard. This host profile has no dispatch-suspension implementation or interrupt
delivery; it does not infer general interrupt-context support from a thread ID.
Other contexts stop rather than being silently accepted.

The bound service calls the tested read-only completed-list contract against
the actual retained list, then publishes its result with a memory barrier.
Its table/call counter are retained independently of observer lifetime. It
changes only v0 and that host counter. The diagnostic timing policy is explicit:
no service-cycle charge, timer movement or scheduling handoff is claimed. This
does not implement waiting for queued/running lists or general ListSync behavior.

Read-only observers check full CPU/main-RAM/VRAM at entry, return and the next
native boundary, and recheck all retained list/register effects. The expected
continuation is the game's original DrawSync call (B287BD61), PC 0x08A2F680,
RA 0x08A0EA38, same SP/worker, mode zero. DrawSync stays unbound.

The full native build/run passed at that exact DrawSync boundary, with one
ListSync request/return and one successful contract call. Complete CPU/main-RAM/
VRAM and retained graphics state matched, as did all earlier heap/object/worker
checks. Time remained 16684 us and deadlines 16800/17684/41684 were preserved.
The initialization flag remained zero. The build reran existing prerequisites
and the completed-list contract suite. Headers compile with/without the service
macros. Evidence: local/reports/gu-list-sync-first.log. No compilation/runtime
failure occurred. The 244-routine/217-wrapper corpus is unchanged. Next: a
state-derived DrawSync contract and native continuation, with the same explicit
diagnostic timing limits; no general GPU completion or rendering claim.
