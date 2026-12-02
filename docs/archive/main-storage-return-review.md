# Main storage continuation and idle metadata review

The `-GuNeutralInput` profile supplies an explicitly declared neutral virtual
test source at17502, then parks SoundMain106 on its actual COModule4000 wait
and selects Main100's existing timer at17684. This is separate from live host
input. No native code runs inside the input event; CPU/main-RAM/VRAM and thread
timers remain unchanged. The packet stays unread for an actual game reader.

`-MainSecondMetadata` runs the original missing-PARAM.SFO branch, native scan
loop, path builder and string routines. The second path is
`ms0:/PSP/SAVEDATA/ULUS10560Install/PAC1.BIN`. It performs a real host metadata
query through the configured local Memory Stick root. This root currently has
neither installation file, so the actual result is80010002. The profile guards
its reviewed first-missing-file route instead of forcing either file absent.
Its second result comes from the backend; success field publication is also
covered by independent fixture tests.

The service's explicit idle policy extends its existing ready-peer timing:
when no peer is ready, safe preflight stages the exact result/return context
without advancing virtual time. Main waits until18684. Its1000us duration is
an existing diagnostic I/O policy, not measured PSP disk or instruction timing.
The default service binding still requires a ready peer. A ready peer continues
to use the original handoff path; invalid scheduling state is refused before
query publication. Callback/interrupt policy and checked guest-memory/path rules
remain enforced. No synthetic files or substitute success results are added.

Native checks independently predict the missing branch, cleared status byte,
loop registers, filename selection, complete path-builder frame and second
Getstat entry. They compare complete CPU/main-RAM/VRAM before the service,
then account for the actual backend result and fields. Other blocked threads,
unread input and stalled GPU records remain preserved. The corpus is unchanged:
254 AOT routines and217 import wrappers. PSP services and scheduler behavior
are host implementations; the guest CPU bodies execute compiled native code.
There is no CPU interpreter/JIT fallback, renderer or GPU stall advancement.

Reproduce from the project root with the user's own verified USA disc:

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -MainSecondMetadata -IsoPath '<own ISO path>'
```

The script expects native exit10 for its checked diagnostic boundary. This is
not a runnable-game success code. Private evidence stays under ignored
`local/reports/`: `gu-neutral-input-corrected.log`,
`storage-metadata-idle-tests-corrected.log`, and `main-second-metadata-first.log`.
Standalone tests cover present/missing idle results, earlier timers, external
events, exact fields/private bytes and27 atomic refusal cases in total.

Recorded checker failures: duplicate snapshot variable in the neutral-input
profile; an optional ready-thread ID incorrectly set to0 instead of cleared in
the new storage test fixture. Both were corrected and complete native/fixture
runs passed afterward. Neither fix changes guest instructions or file results.

The `-MainStorageReturn` extension resumes Main's actual saved context at18684,
then checks the complete missing-second-file scan return and request-flag
cleanup. The retained FAT-ready byte is1, and the stored device handle is-1;
this takes a write-protection query before the storage unlock. Its actual ABI
is device `ms0:`, command02425824, no input, a four-byte output at the caller's
stack, PC08A2F948/RA088FED10. The current FFIV service refuses this operation;
the request's full CPU/main-RAM/VRAM and other blocked threads are checked at
entry and after refusal. The output is untouched and no lock release is claimed.

An initial route prediction assumed the retained FAT-ready byte was0 and
expected the unlock first. It failed a guard before further native execution.
Inspection of the actual byte and the earlier capacity check showed that the
native capacity continuation had set it to1. The corrected prediction follows
the original branch to the device query; no guest state is patched to choose it.

The pinned framework's VCS host handles this command at
`profiles/vcs/host/vcs_profile.cpp:8805`, validating a four-byte output and
writing a virtual writable-state result. This is not bound by the FFIV service.
[PPSSPP's implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceIo.cpp)
and [Jpcsp's local filesystem implementation](https://github.com/jpcsp/jpcsp/blob/master/src/jpcsp/HLE/VFS/local/LocalVirtualFileSystem.java)
also identify it as the write-protection query. Inspected2026-11-27; these are
implementation references, not proof of complete PSP hardware behavior.
The next implementation needs a deliberate, documented virtual device policy,
valid output/state handling, atomic refusals and native continuation checks.
It must not silently claim arbitrary host folder permissions are writable.

The full `-MainStorageReturn` script passed all prerequisites and the native
checkpoint (exit10), recorded in `local/reports/main-storage-return-first.log`.
The final request has SP09FDF9E0; virtual time remains18684, SoundMain waits on
COModule4000, display109 waits until33367 and DevModule102 until41684. The
neutral input record remains unread and the GE list remains stalled.

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -MainStorageReturn -IsoPath '<own ISO path>'
```
