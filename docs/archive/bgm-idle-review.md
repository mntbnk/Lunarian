# Actual Bgm0 idle handler and sleep — 2026-11-14

`scripts/Build-BgmIdleProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain and derives a separate 170-routine corpus. It adds the complete
inspected 0x64-byte idle handler at 0x08929E1C through its return delay slot at
0x08929E7C. The 169-routine checkpoint retains its untranslated-handler stop.

Actual game code enters through the processing routine's existing table-driven
call. The idle handler acquires the worker's existing kernel mutex. Worker+32
is zero, so the conditional flag-writing branch for state 3 is not taken.
The handler releases the mutex and calls the existing worker sleep wrapper.
This adds a third real lock/unlock pair during Bgm0 processing. Total kernel
mutex counts rise from two startup pairs to five; both objects end unlocked
with owner 0xFFFFFFFF, and every used heap payload remains unchanged.

The sleep wrapper obtains UID 0x107, finds Bgm0's game-owned row 0x08ACA3B0
and sets its byte at 0x08ACA3CC from zero to one. Bgm0 has no pending callback;
Disc's separate notification remains queued. The established SleepThreadCB
service stages a sleep switch to Bgm1 0x108. There is no new HLE function,
invented work result or host replacement for the idle handler.

The staged continuation has PC/RA 0x089327C8 and SP initial Bgm0 SP minus 96
(0x09FBBE50 for this profile). The entire live CPU is checked, including all
unchanged floating/vector state. The full Bgm0 stack is checked against the
entry, processor, idle-handler and sleep-wrapper saves plus residual mutex
frames. All used heap payloads are compared byte-for-byte. Heap accounting
remains 119 blocks/102272 used bytes; this path allocates nothing.

After native frames unwind, the scheduler commits the eleventh switch, ninth
blocking switch: Bgm0 0x107 -> Bgm1 0x108. Eight full paused stacks/contexts
are checked. Bgm0, Decode and Data sleep; earlier timed/vblank and Disc waits
remain pending. Only Background 0x101 remains ready. Virtual time is zero,
timer serial remains four, and no timer, media event or notification completes.

This checkpoint deliberately ends immediately after the handoff. Bgm1's entry
0x08932EB8 is already translated; its full CPU must match its untouched initial
context and its owned argument must still contain channel one. No Bgm1
instruction runs here. The runtime retains the preceding wait-stop reason
until another run begins; it is not a missing-function stop at Bgm1. The
diagnostic executable's expected incomplete-milestone exit remains 10.

Only the actual initial empty-work/state-zero path has executed. State-3 flag
handling, populated-work processing, post-wake continuation and Bgm1 behavior
remain untested. Existing bounded PSP memory, scheduling, synchronization and
media emulation remain necessary. There is no interpreter/JIT fallback,
mounted/readable disc0:, activation completion, guest asset read, audio,
rendering, title screen, gameplay or saves. Game files and generated bodies
stay outside Git. Nothing is published.

Next: execute Bgm1's already translated entry on its actual channel-one
argument, following any differences while preserving all eight paused threads.
