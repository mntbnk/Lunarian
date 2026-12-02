# Host metadata and native timed wait — 2026-11-16

Follow-up: `-WorkerInit` now executes the flag setter and native VFPU setup,
reaching initializer0x0891E60C while retaining all waits. The200-unit profile
below remains reproducible. See the [worker review](worker-init-review.md).

Reproduce: `scripts/Build-AvcodecLoadProbe.ps1 -StorageMetadata -IsoPath
'<your ISO path>'`. It retains200 AOT units/217 wrappers and the prior frozen
Getstat checkpoint before enabling the new service. Outputs remain ignored.

StorageMetadata maps bounded ASCII ms0:/ paths under local/memstick. It rejects
traversal, Windows device/stream names, trailing-name aliases, reparse points
and unsupported path forms. Windows metadata handles verify final path
containment before exposing file information. File/directory attributes, size
and creation/access/modification timestamps come from the actual host object.
FAT-style mode projects the readonly flag; timestamps use Windows local-time
conversion with microseconds. Guest stat writes cover64 bytes and preserve the
24 private bytes of the88-byte structure. Missing host paths return0x80010002
without changing the output. Other host errors remain explicit unsupported stops.

ABI reference: [PSPSDK stat definition](https://github.com/pspdev/pspsdk/blob/master/src/user/pspiofilemgr_stat.h).
Inspected pinned PPSSPP [sceIo.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceIo.cpp)
for FAT mode/private-byte behavior and its1000us Getstat delay, and
[error definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/ErrorCodes.h)
for the missing-file result. No implementation copied/linked;1000us is a
reference policy, not measured PSP timing. Full errno, Unicode, root-volume
stat, ACL parity, asynchronous file IO and save behavior remain unsupported.

StorageMetadataServices validates complete guest buffers and aliases, then
uses the shared timed-result scheduler. It preflights scheduling before host
lookup/publication. Existing files publish actual fields; missing files retain
all RAM. The caller's result stays parked until its deadline.

The actual installation PARAM.SFO is missing in the backing directory. Native
Getstat prepares80010002 and parks user_main UID100 until17684. SoundMain is
still due16800 and DevModule41684; no clock jump occurs. Ready worker109 resumes
at0893294C, passes its real device/decode getters and stops at untranslated
0892B02C, RA0893297C, SP09FABEA0. Full predicted CPU/RAM, saved contexts and
pending timers pass. The caller has not yet executed its missing-file branch.

Evidence: local/reports/storage-metadata-native-final.log; initial native run
also passed in storage-metadata-native-first.log. Focused Test-StorageMetadata
covers actual file/directory/missing/readonly cases, fixed leap-day timestamps
and microseconds, untouched private bytes, delayed success/error results and20
path/buffer/scheduler refusal cases. Utility/capacity/callback regressions pass
in the same build. Full unchanged audio chain not rerun.

Initial test access denied creation of the junction fixture. A separately
approved operation created both ends inside the ignored test directory; tests
then passed, including actual reparse rejection. No files were deleted/moved.
Fixtures contain generated test data, not game/save contents.

Next: inspect/translate worker helper0892B02C and subsequent real requirements.
Preserve earlier timers when eventually resuming the metadata caller. Game CPU
remains AOT without interpreter/JIT fallback; PSP memory/kernel/device timing
remains modeled. No host content read/write or save implementation added;
metadata-only access and generated fixture writes are the scope. Nothing published.
