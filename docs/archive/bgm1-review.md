# Actual Bgm1 channel-one startup and sleep — 2026-11-14

`scripts/Build-Bgm1Probe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain, then regenerates the same 170-routine corpus for --bgm1.
No new game routine or PSP service is added. This step executes a second real
thread through already translated code; it is not additional translation coverage.

After Bgm0 sleeps, Bgm1 UID 0x108 starts at 0x08932EB8 with its own copied word
containing channel one. Actual code reads that word and looks up its separate
224-byte worker through global 0x08ACA06C. Its worker channel is one, its work
flag and state word are zero, and its idle descriptor is the already inspected
first table entry targeting 0x08929E1C. The test requires that actual state;
it does not supply a worker, branch result or idle return value.

Bgm1 performs three lock/unlock pairs through its own kernel mutex and enters
the actual sleep wrapper. It obtains UID 0x108, finds row 0x08ACA3D0 and sets
byte 0x08ACA3EC from zero to one. The staged continuation is PC/RA 0x089327C8,
SP initial Bgm1 SP minus 96 (0x09FB3E50 for this profile). Channel-dependent
registers and stack saves are checked: in particular the processor's channel
and channel+6 locals, the wrapper's row pointer and UID, and the row-search count.
The entire live CPU and full Bgm1 stack are compared, including unchanged
floating/vector state and residual mutex frames. All used heap payloads remain
byte-identical, including Bgm0's worker; accounting stays 119 blocks/102272 bytes.

The shared diagnostic checker now accepts channel zero or one, retaining exact
earlier channel-zero checks. Channel one is currently accepted only for the full
processing/idle checkpoint; no untested partial checkpoint is implied.
Both workers together perform six lock/unlock pairs; including the two startup
pairs, kernel counters are eight locks/eight unlocks. Both mutexes end unlocked
with owner 0xFFFFFFFF. Existing uncontended mutex HLE remains necessary.

After native frames unwind, the scheduler commits the twelfth switch, tenth
blocking switch, Bgm1 0x108 -> Background 0x101. It attempts Background's
untranslated entry and stops immediately: No recompiled function registered at
0x08932B1C. Background's entire CPU matches its untouched initial context.
No Background instruction executes, and the ready queue is empty.

Nine blocked full stacks/contexts are preserved: user_main, DevModule, Disc,
Decode, Data, SoundMain, Main, Bgm0 and Bgm1. Both Bgm workers, Decode and Data
sleep; earlier delay/vblank/Disc waits remain pending. Exact timed deadlines
(SoundMain 210 us, the three vblank waits 16684 us), timer ordering and Disc's
0x20 wait mask remain checked. Virtual time stays zero,
timer serial remains four, the UMD notification remains queued and activation
has not completed. No event or guest file operation is fabricated to wake them.

Only the initial empty-work/state-zero paths have executed. Queued work,
state-3 flag handling, post-wake continuation, audio decoding/mixing/output and
Background behavior remain untested. There is no interpreter/JIT fallback,
mounted/readable disc0:, activation completion, guest asset read, rendering,
title screen, gameplay or saves. Game files and generated bodies stay outside
Git, and nothing is published.

Next: inspect/translate Background's 0x38-byte entry and its startup helpers,
starting with 0x08931B10, while preserving all nine blocked continuations.
