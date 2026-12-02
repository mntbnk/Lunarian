# Controller configuration and native preference query — 2026-11-16

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -ControllerUpdate -IsoPath
'<your ISO path>'`. This generates210 unique AOT routines/217 wrappers. The
208-unit `-ControllerConfig` stops before the update body. Both retain earlier
profiles and separate ignored output folders. Known input hashes and corpus
uniqueness are checked before build.

## Bounded configuration services

Inspected [PSPSDK controller declarations](https://github.com/pspdev/pspsdk/blob/master/src/ctrl/pspctrl.h),
pinned PPSSPP [sceCtrl.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp)
including initialization, and [error definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/ErrorCodes.h).
No reference implementation copied or linked. Hardware parity remains unproved.

ControllerConfigServices retains mode, cycle and idle thresholds in handler-owned
state. Its explicit reference start profile is digital mode0, cycle0 and
thresholds-1/-1. Setting mode0/1 returns the prior mode. Invalid modes return
0x80000107. Cycle values outside0 or5555..20000 return0x800001FE; valid nonzero
cycles stop because periodic sampling is unavailable. The observed cycle-zero
configuration returns its previous value. Threshold values-1..128 are retained;
other values return0x800001FE. Invalid requests do not change configuration.

These handlers configure state only. No input samples, vblank/periodic sampler,
PC device integration or idle/power event generation is supplied. ReadBuffer/
PeekBuffer remain unbound and stop explicitly. This avoids claiming an input
backend exists from successful configuration calls alone.

## Original game continuation

Added complete field setters0x0891DBAC/0x10 and0x0891DBBC/0x10 for the208-unit
profile. They return the old halfword and store the original argument. The
210-unit profile also adds update0x0891E348/0x1B8 and preference helper
0x0891E2C0/0x88. Sizes include return delay slots and end before separate functions.
Unprovided calls in their later branches remain explicit stops.

After the prior frozen constructor checkpoint, the real game requests mode1,
cycle0 and idle thresholds100/-1. Read-only post-import observers verify exact
result registers and RAM after all three calls. The retained state matches.
Original reset code clears its fields, sets the halfwords at offsets34/36 to
16/1 and the mask at0E to03F0, then restores its frame. Whole predicted CPU/RAM
checks include FPR12's zero value, native byte-fill results and preserved VFPU
state. No host field edits or substitute game return values are used.

Read-only dispatch/chained-call observers verify the complete208-unit update
entry before executing it. Native code then queries PSP language/button
preferences through sceImpose::0x24FD7BCF. Pinned
[sceImpose.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceImpose.cpp)
identifies this as sceImposeGetLanguageMode. The service remains unbound, with
both output words untouched. Exact210-unit stop: PC0x08A2F640, RA0x0891E2E4,
SP0x09FABE40, UID0x109. All stack/register writes match independent predictions.

Object global0x08AC9CD8 remains zero; construction is unfinished. Saved contexts,
time16684 and SoundMain16800/metadata17684/DevModule41684 deadlines are retained.

## Verification and next work

Focused warning-enabled service tests pass: previous returns, state retention,
range errors, full CPU/RAM preservation, periodic/polling refusal and lifetime
after the facade is destroyed. Repeat with scripts/Test-ControllerConfig.ps1.
Evidence: local/reports/controller-config-first.log.

The208-unit native build passed on its first run:
controller-config-native-first.log. The first extended build failed on a syntax
error in a new expected-buffer check; corrected that expression without changing
guest behavior. Corrected210-unit build/native checks pass:
controller-update-final.log. Prior206-unit constructor profile was rebuilt and
passes its original missing-sampling-mode checkpoint:
controller-config-constructor-regression.log. Logs are under local/reports.
Utility/capacity/metadata/callback suites also pass; full unchanged audio chain
not rerun. No dependency or framework patch changed.

Next: implement explicit PSP language/confirmation-button configuration, then
continue the original update and remaining constructor path. Do not publish the
object early or invent controller samples. PSP service, memory and timer behavior
remains modeled. CPU code executes AOT without interpreter/JIT fallback. Private
inputs, generated code, logs, binaries and storage remain ignored; nothing published.
