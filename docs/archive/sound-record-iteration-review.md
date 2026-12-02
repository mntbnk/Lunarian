# Native zero-cursor record iteration — 2026-11-27

Reproduce the 230-routine profile with
`scripts/Build-AvcodecLoadProbe.ps1 -SoundRecordIteration -IsoPath '<own ISO>'`.
It adds the complete original iterator 0x08A2B6B4/0x64 through its return delay
slot at 0x08A2B714, excluding the next function at 0x08A2B718. The build retains
217 import wrappers, pinned input hashes and earlier startup prerequisites.
Generated code/reports stay in ignored local/ folders.

The actual container cursor is zero. The original routine saves RA in its
16-byte frame, reads the zero cursor, takes its empty branch and returns zero.
It does not call the nonempty cursor predicate/accessor helpers. Those helpers
remain unsupported where they are absent; the checker never manufactures an
empty return or changes cursor/record data.

The earlier second-container checkpoint is retained as an exact CPU/RAM entry
check before iteration. An independent prediction includes the iterator's
stack save, its defined register effects, and the caller's original zero-result
branch to a third container update. The third pass has its own baseline and
call counts rather than reusing the second pass's frame/register expectations.
All three passes preserve the previous real allocation, free, heap-header,
old-payload, mutex and scheduler checks.

The third empty-container update uses six link getters, one cursor reset and
one link setter, then the caller requests the collection-presence predicate at
0x08927A00. The predicate's inspected complete body is 0x28 bytes and checks
the root at 0x08AC9D98 and its first word. The adjacent getter at 0x08927A28 is
0x10 bytes, including its memory load in the return delay slot. These are
separate original functions; initialized collections must not be treated as
absent to skip their update.

The SoundCollectionRoute switch adds those two complete routines for a
232-routine profile in local/sound-collection-route-native/. It implies the
iteration profile. The checker requires the actual collection root and object
to exist, retains the predicate-entry CPU/RAM checkpoint, predicts the getter
entry independently and then checks the exact argument/context at the original
collection update 0x08927E20. No guest object is replaced or zeroed.

The inspected collection update spans 0x2F4 bytes, ending with the return delay
slot at 0x08928110. The separate loop at 0x08928114 is excluded. Its first
call is 0x08931F54 with the collection's synchronization object. It then
processes several collection containers. This update is not included by the
new profiles; its real state and synchronization path need verification next.

No interpreter/JIT fallback, new host service, live keyboard integration or
framework patch is introduced. Nonzero-cursor iteration, real records and
active playback remain unverified by this empty startup route.

The 230-routine run passed at PC 0x08927A00, RA 0x08927628, SP 0x09FABE00,
UID 0x109. Trace: local/reports/sound-record-iteration-first.log. The exact
iterator-entry, third-container-entry and final whole CPU/RAM predictions
passed, along with the existing heap release and mutex checks. Time stayed
16684 us; deadlines 16800, 17684 and 41684 us and all saved contexts were
retained.

The 232-routine run also passed: PC 0x08927E20, RA 0x08927640,
SP 0x09FABE00, UID 0x109. The real collection root was 0x08B17D00 and its
object 0x08B17D20. Predicate/getter entry observations and final whole CPU/RAM
matched their independent predictions, with no memory writes from either
accessor. Trace: local/reports/sound-collection-route-first.log. Heap restoration,
old payloads, all earlier checkpoints, virtual time and saved contexts passed.

Both builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Standalone checker headers
passed `-Wall -Wextra -Wpedantic` without diagnostics. No new compile/runtime
failure occurred. Shared services, scheduler and framework code were unchanged.
No game assets were tracked or anything published. Next: the original collection
update's synchronization and container operations; its lock wrapper is already
in the corpus, but its new service effects still need explicit verification.
