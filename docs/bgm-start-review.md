# Actual Bgm0 entry and channel lookup — 2026-11-14

`scripts/Build-BgmStartProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain and builds a separate 168-routine corpus. It adds the inspected
0x50-byte thread entry at 0x08932EB8 and 0x18-byte lookup at 0x08929088.
The earlier 166-routine checkpoint still stops before any Bgm0 instruction.

The entry saves its return address and s0 in a 16-byte frame. Its non-null
argument pointer is the independent copy created by the earlier StartThread
call. The copied word is channel zero. Actual game code reads that word, calls
the lookup and obtains the existing 224-byte sound-worker object through
global 0x08ACA068. The lookup reads a table; it creates no object and starts
no audio. The entry passes that real pointer to 0x0892A78C.

Execution stops before the untranslated processing body, with PC 0x0892A78C,
RA 0x08932EE4 and SP 16 bytes below the initial Bgm0 SP. The test compares the
entire live CPU against the inspected entry/lookup effects, including all
unchanged floating/vector state. It compares the entire Bgm0 stack, permitting
only the two actual saved words, and every existing used heap payload.
The heap still has 119 blocks/102272 used bytes. The saved initial thread
context remains unchanged because this segment invokes no scheduling service.

The tenth switch remains Data 0x105 -> Bgm0 0x107. All seven paused full stacks
and CPU contexts remain checked. Background 0x101 and Bgm1 0x108 stay ready;
the earlier delay/vblank/Disc waits and Disc notification remain pending.
Virtual time is zero and activation has not completed.

Only channel zero's non-null-argument entry/lookup path has executed. The null
argument return, processing loop, exit helper 0x08928FEC and Bgm1 execution
remain untested. Initial inspection of the processing body shows additional
helper calls; the first helper uses a table-driven indirect call. These calls
are not replaced with success.
No audio request, mixing, decoding or playback is established by this step.

The existing bounded PSP scheduling, memory, synchronization and media service
models remain necessary. There is no interpreter/JIT fallback, new HLE service,
mounted/readable disc0:, activation completion, guest asset read, rendering,
audio, title screen, gameplay or saves. Generated bodies and game files stay
outside Git. Nothing is published.

Next: inspect the complete 0x0892A78C routine and its first called helper,
0x08931F54, before extending this execution checkpoint.
