# Native input-update call boundary — 2026-11-16

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -ControllerInput -IsoPath
'<your ISO path>'`. This implies SystemPreferences and its earlier profiles,
generates 211 unique game routines and 217 wrappers, and keeps output under
ignored local/controller-input-native. No sampling HLE is registered.

## Inspected code and native path

Inspected the complete original function at0x0891DCFC through its return delay
slot at0x0891E2BC: 0x5C4 bytes. It ends immediately before the separate preference
helper at0x0891E2C0. Its only external calls are the existing configuration
function0x0891DBCC and Read/Peek wrappers0x08A2F6D8/0x08A2F6E0. Other branches
perform native button remapping, analog calculations, edge/repeat bookkeeping
and table-mask updates; compiling those branches does not verify their behavior.

The actual constructor path passes object0x08B83B70 and argument1. The function
allocates a176-byte frame, saves s0..s7/fp/ra, stores its mask table pointer,
copies the old button halfword and selects ReadBufferPositive with count8.
The zero-argument path would select PeekBufferPositive; it is not exercised here.
The sample buffer is the first128 bytes of the frame, separate from the saved
table pointer and registers. No input-derived calculation has executed yet.

The earlier preference checkpoint is now checked by read-only dispatch/chained
entry observers before the new routine executes. Expected results are computed
from the pre-execution CPU/RAM snapshot. Full RAM and CPU comparisons include
the entire sample buffer, stack frame, floating-point and VFPU state. The old
210-routine profile still stops before this function.

Verified stop: missing sceCtrlReadBufferPositive, PC0x08A2F6D8,
RA0x0891DE10, SP0x09FABDB0, UID0x109, count8. The object remains unpublished.
Time16684, saved thread contexts and deadlines16800/17684/41684 are unchanged.

## Sampling requirements

Inspected [PSPSDK's controller ABI](https://pspdev.github.io/pspsdk/pspctrl_8h_source.html)
and pinned PPSSPP [sceCtrl.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp):
buffer consumption, blocking reads, peeks, initialization, latch/sample updates,
and vblank/timer paths. These establish a reference model, not hardware parity.
No reference implementation was copied or linked.

Each PSP sample is16 bytes with timestamp, button bits and analog bytes. A
read consumes available samples and can return fewer than requested; when empty,
the reference suspends the reader until sampling wakes it. Peek preserves the
read head. Cycle0 samples on vblank; positive cycles use periodic sampling.
The reference also seeds its initial ring with released/centered state. We have
not treated that initialization policy as evidence of actual PC input or silently
inserted samples into this game run.

The current host advances a diagnostic virtual clock and thread deadlines but
has no controller event source, sampling queue, controller wait kind or wakeup
delivery. A future backend must share state with sampling configuration, handle
input events at explicit virtual sample times, preserve unread/peek semantics,
and join scheduling without skipping earlier thread timers. It needs an explicit
initialization policy and must be attached before the relevant sample events;
there is no trustworthy historical input to reconstruct at this checkpoint.
Keyboard/controller disconnection and focus behavior also need explicit policy.
Returning eight empty records or unconditional success would hide these gaps.

No interpreter/JIT fallback, renderer or controller support is added by this
increment. Original game instructions run as native code; PSP memory, scheduling
and the already-supported services still use host models. Next: implement and
test the sample queue and timing/wait contract before binding the read import.

## Verification record

The first native run reached the intended missing read, but its assertion
expected the NID spelling instead of the framework's resolved symbol name.
Corrected the expected stop name and split stop/CPU/RAM assertions for clearer
failure reporting. No game code, HLE return or sampled data was changed.
The corrected native run passes all exact CPU/RAM checks.
Evidence: local/reports/controller-input-native-first.log and
controller-input-native-final.log. The earlier 210-unit preference profile is
also rebuilt with the shared-check changes: controller-input-preferences-regression.log.
Existing utility, capacity, metadata, callback, controller-config and preference
service suites run as prerequisites. The unchanged full audio suite is not rerun.
