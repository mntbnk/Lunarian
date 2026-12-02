# Native sound manager continuation — 2026-11-22

## Reproduce

Run `scripts/Build-AvcodecLoadProbe.ps1 -ControllerManager -IsoPath '<own ISO>'`
for the 216-routine getter checkpoint, or `-ControllerManagerUpdate` for the
217-routine update checkpoint. The switches imply the earlier startup profiles.
Each retains 217 import wrappers, checks the pinned executable/disc hashes and
uses a separate ignored output folder under local/. No input window is opened.

## Code inspected and scope

The original getter at 0x08928ABC loads global 0x08AC9DA8, then returns its first
word. Its complete 0x10-byte body includes a memory load in the return delay
slot. The global points to the existing 16-byte root at 0x08B16C30; the returned
manager is 0x08B17CC0. Earlier sound-pool checks independently verify this root,
its allocated manager and the empty list at manager+0x24.

The next routine, 0x08928ACC, traverses that list. Its complete body is 0xC0
bytes, ending with the return delay slot at 0x08928B88. The separate loop at
0x08928B8C is excluded. Nonempty paths call a record predicate, a pool operation
and indirect record methods. These dependencies are not fabricated or treated
as successful. The observed empty-list path skips those calls and returns.

After that return, the caller executes the previously compiled secondary
getter at 0x08926844. This accessor is now exercised, rather than merely compiled.
It returns the real secondary object at 0x08B14490. Execution then reaches the
next untranslated update at 0x08926FAC.

## Checks and limits

The getter checkpoint predicts every CPU register and all RAM at the original
update entry. The stronger profile observes and checks that same entry without
altering execution, requires the actual list to be empty, and independently
predicts the four stack saves made by the updater. All remaining RAM must stay
unchanged. Saved registers, floating-point/VFPU state and the caller's next
arguments are checked as part of the complete CPU comparison.

The existing startup-record publication, original input calculations, object
predicates, saved thread contexts and virtual deadlines remain checked. No
game fields, list links or return values are overwritten to select this path.
This verifies an empty sound-record list during startup, not active playback
or the updater's nonempty branches. Live keyboard sampling remains separate.
PSP memory, kernel services and time still use the existing host models;
execution uses recompiled routines with no interpreter/JIT fallback.

The next secondary update is substantially larger: inspection finds a complete
body from 0x08926FAC through its return delay slot at 0x0892767C (0x6D4 bytes).
It begins with a 96-byte stack frame and calls 0x0892F52C, then 0x08926D00,
before traversing record containers. Those calls and their actual state need
inspection and independent predictions before extending the native profile.
The disassembly stays in ignored local/reports/secondary-update-disassembly.txt.

## Evidence

The getter run passed at 0x08928ACC, RA 0x0891E418, SP 0x09FABE60, UID 0x109.
Its trace is local/reports/controller-manager-first.log. The stronger run also
passed: PC 0x08926FAC, RA 0x0891E428, SP 0x09FABE60, UID 0x109. Its trace is
local/reports/controller-manager-update-first.log. Full CPU/RAM, stack saves,
thread contexts and retained deadlines passed. Time stayed 16684 us; pending
deadlines stayed 16800, 17684 and 41684 us. The controller object's global
remains unpublished, as expected for this unfinished constructor.

Both builds passed their utility-module, storage-capacity/metadata, controller
configuration, virtual-preference, seven controller sample/scheduler/read/wait
suites and pure keyboard-state prerequisites. No shared service or scheduler
implementation changed. No new build/runtime failure occurred in this increment.
Active-record processing and playback are still untested by these checkpoints.
