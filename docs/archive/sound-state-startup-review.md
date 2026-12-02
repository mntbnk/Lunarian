# Native sound-state update — 2026-11-22

## Reproduce

`scripts/Build-AvcodecLoadProbe.ps1 -SoundStateUpdate -IsoPath '<own ISO>'`
adds the complete original update at 0x08926FAC (0x6D4 bytes). The 218-routine
profile implies the earlier manager/input prerequisites and uses ignored
local/sound-state-update-native/. It retains 217 import wrappers and checks
the original executable and disc hashes before generating code.

`-SoundSelection` adds the original selection helper for a 219-routine profile
in local/sound-selection-native/. It implies SoundStateUpdate and preserves
the earlier helper-entry checkpoint using read-only observation hooks.

## Independent first checkpoint

The update ends with its return delay slot at 0x0892767C. The adjacent function
beginning at 0x08927680 is excluded. Its first path makes a 96-byte frame,
saves F20/F22/F24/F26, S0 through S7, FP and RA, moves the secondary object into
S4, and calls 0x0892F52C with the secondary object's first word as its argument.
The expected values are derived from the inspected original instructions.
The check requires the previous sound-state entry to match whole CPU/RAM,
then predicts the exact stack stores and complete context at the helper.
It does not execute a substitute implementation for any missing callee.

## Helper inspection

The first helper at 0x0892F52C has a complete 0x164-byte body through the return
delay slot at 0x0892F68C. It reads the selection root at 0x08ACA1B0. With no
root, the original branch restores the registers and returns; it does not
manufacture a selected record. With a root, it traverses containers and compares
record values using several further helpers. That nonempty route needs separate
coverage and its missing dependencies must continue to stop explicitly.

The stronger profile requires the actual root to be zero before execution.
It predicts the helper's 48-byte frame effects (F20, S0 through S7 and RA),
checks all saved values in RAM and requires the restored CPU to match at the
next original call. The caller passes the actual secondary object to
0x08926D00. Expected memory is kept separate for each observed boundary, so
the eventual result cannot silently substitute for an intermediate prediction.

The following helper at 0x08926D00 spans 0x2AC bytes, ending at 0x08926FA8.
It creates an 80-byte frame and first calls 0x08A28DCC with the frame address
and zero. Later paths inspect and reconcile record containers. Its disassembly
is retained privately in local/reports/sound-state-reconcile-disassembly.txt.
It is not included by either new profile. Its first callee, 0x08A28DCC,
constructs a temporary list and spans 0x148 bytes through 0x08A28F10. Inspection
shows that even its zero-count path attempts to create a sentinel node using
the game's allocator; it must not be replaced with a zero-filled success.
Next work must account for actual allocation/heap changes and cleanup.

## Boundaries

Only recompiled guest routines execute. Existing PSP memory, service and timing
models remain; no interpreter/JIT fallback or new service implementation is
introduced. The input source is still the declared virtual initialization
record, with live Windows input separate. Active audio playback and nonempty
record processing are not established by these startup checkpoints.

## Evidence

The 218-routine run passed at PC 0x0892F52C, RA 0x08926FF4, SP 0x09FABE00,
UID 0x109. Its actual input was 0x08B14498, and the selection root was zero.
The log is local/reports/sound-state-update-first.log. All original input,
manager, full CPU/RAM, saved-context and deadline checks passed. Time stayed
16684 us with deadlines 16800, 17684 and 41684 us retained.

The 219-routine run also passed: PC 0x08926D00, RA 0x08926FFC, SP 0x09FABE00,
UID 0x109, with the same timing and saved contexts. Its helper-entry checkpoint,
all 48-byte frame effects and restored whole CPU/RAM passed. Evidence is
local/reports/sound-selection-first.log. Both builds ran the existing utility,
storage-capacity/metadata, controller configuration/preferences, seven
controller sample/scheduler/read/wait suites and keyboard-state prerequisites.
No new compile/runtime failure occurred. Shared host-service and scheduler
implementations were unchanged, so unrelated audio suites were not rerun.
