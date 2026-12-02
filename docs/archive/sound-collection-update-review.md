# Native collection update and locking — 2026-11-27

`scripts/Build-AvcodecLoadProbe.ps1 -SoundCollectionUpdate -IsoPath '<own ISO>'`
adds the complete original update 0x08927E20/0x2F4. The 233-routine profile
retains 217 import wrappers and earlier prerequisites. It checks the original
executable/disc hashes and writes generated code to ignored
local/sound-collection-update-native/. The return delay slot at 0x08928110 is
included; the adjacent loop at 0x08928114 is excluded.

The previous collection-entry checkpoint still compares independently predicted
whole CPU/RAM before this routine executes. The update saves six registers and
RA in a 32-byte frame and locks its synchronization object through the existing
0x08931F54 dispatch wrapper. The object's type-2 descriptor selects the existing
0x089323DC lightweight-mutex method. The checker requires this real descriptor,
object/workarea relationship, registered UID 0x2005 and initially idle state.
No object, method pointer or lock state is changed to obtain this route.

The new checker predicts the update, wrapper and method stack stores and the
complete CPU/RAM immediately before the actual Kernel_Library lock import.
The existing host service publishes count 1 and owner UID 0x109; every other
byte and register must match its prediction. After the original method increments
the object's nesting count, the caller reaches 0x08A2BED0 with its real third
container as argument. Another complete CPU/RAM comparison covers that boundary.

The earlier manager-mutex checks remain separate and still require both
allocation/free lock/unlock pairs. This collection acquisition has its own
expected workarea, caller, import count and pre/post observations. Unexpected
additional service calls still fail. Existing host services, scheduler and
framework implementations are unchanged.

The collection lock intentionally remains held at this incomplete update
boundary. This does not establish that the update releases it correctly, that
contended waits work, or that active records/audio playback work. Existing PSP
memory, kernel and timing models remain host implementations, and no
interpreter/JIT or live-input fallback is introduced.

The first requested container-clear routine has a complete 0xA0-byte body at
0x08A2BED0, ending with its return delay slot at 0x08A2BF6C. The following
loop at 0x08A2BF70 is separate. Its sentinel/record state must be checked before
extending execution; nonempty paths call the native allocator and pool helpers.

`-SoundCollectionClear` adds that complete routine for a 234-routine profile
under local/sound-collection-clear-native/. It implies SoundCollectionUpdate.
The actual third container has a nonzero sentinel with a zero record link and
zero count. The checker retains the preceding exact clear-entry checkpoint,
predicts the four register saves in its 16-byte frame and the defined empty
stores, then requires complete CPU/RAM at the next original container operation
0x08A2C230. The persistent sentinel remains allocated; this routine does not
perform the temporary-list destructor's sentinel release.

Both new profiles require the collection's workarea count/owner and its object
nesting count to remain 1/UID0x109/1 at their final checkpoint. Exact RAM
comparison rejects unrelated heap, global, stack or workarea changes. The
collection lock is modeled by the existing PSP service implementation; this
does not introduce a Windows mutex, parallel guest execution or contended waits.

## Evidence

The 233 run passed at PC 0x08A2BED0, RA 0x08927E54, SP 0x09FABDE0,
UID 0x109. The actual sync object was 0x08B18500, workarea 0x08B18518,
descriptor type 2 and method 0x089323DC. One original wrapper call, one indirect
method call and one Kernel_Library lock import passed complete entry/publication
CPU/RAM checks. The original method's nesting update and caller's next argument
also passed. Evidence: local/reports/sound-collection-update-first.log.

The 234 run passed at PC 0x08A2C230, RA 0x08927E5C, SP 0x09FABDE0,
UID 0x109. Its third container was 0x08B18270 with sentinel 0x08B182C0.
The retained clear-entry checkpoint and final complete CPU/RAM prediction
passed, including stack saves, empty stores, restored registers, next argument
and the still-held collection mutex. Evidence:
local/reports/sound-collection-clear-first.log. Existing real temporary-list
free/heap-header checks, old payloads, all saved contexts and time 16684 us with
deadlines 16800/17684/41684 us remained checked and passed.

Both full builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Standalone checker headers
passed `-Wall -Wextra -Wpedantic` without diagnostics. No new native compile or
runtime failure occurred; shared service/scheduler/framework code was unchanged.

The next container routine spans 0x08A2C230/0xC8, ending with its return delay
slot at 0x08A2C2F4. The loop at 0x08A2C2F8 is separate. Its actual record links
and removal paths need inspection before extending execution. Active record
removal, lock release and playback remain unverified by the current boundary.
