# Actual Data empty-list mutex and sleep path — 2026-11-14

`scripts/Build-DataIdleProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain, then derives a separate 166-routine AOT corpus. It adds the
inspected Data pending-work routine at 0x088FB1F0, size 0x158 through its final
return/delay slot before the separate loop at 0x088FB348. The 165-routine mode
retains its exact untranslated-processing checkpoint.

On the actual startup state, the first record's work-list pointer is zero.
Game code locks Data's mutex, follows the empty-list branch, stores the boolean
"no progress" result at root+16, unlocks the mutex and calls the existing AOT
worker sleep wrapper. The root byte changes from its constructor value zero to
one. That byte's broader role is not assumed beyond the inspected store.
No record was queued/consumed, filesystem result supplied or host idle result
invented. This step adds no HLE replacement.

Native checks require the Data mutex to be unlocked again, with its original
kind/name/work-area/UID 0x2006 and count/owner/attribute fields intact. Root,
records, pools, links, serial IDs, bitmap words and every allocation payload
that existed before Data startup remain checked. The heap stays at 119 blocks/
102272 used bytes; the idle branch makes no further allocation.

The real sleep wrapper obtains UID 0x105, matches Data's game-owned row at
0x08ACA310 and sets byte 0x08ACA32C from zero to one. It calls the existing
SleepThreadCB service. Data owns no pending callbacks, so Disc's separate
notification remains queued rather than being consumed by this sleep.

The staged Data continuation is PC/RA 0x089327C8, SP 0x09FC6680. The entry,
processing and sleep-wrapper frames, saved returns/registers, UID lookup and
active argument/callee/vector state are checked. After native frames unwind,
the scheduler commits the tenth switch (eighth blocking switch), Data 0x105 ->
Bgm0 0x107. The actual switch is appended to the validated history.

The final stop is immediate: No recompiled function registered at 0x08932EB8.
Bgm0's entire initial CPU is unchanged; none of its instructions has executed.
Selecting this thread does not establish music playback or audio service support.

There are seven blocked threads and seven preserved full stacks/contexts. Only
Background 0x101 and Bgm1 0x108 remain ready. Data and Decode sleep indefinitely;
the earlier SoundMain delay, three vblank waits and Disc UMD wait remain pending.
Disc's count-1/argument-0x32 notification and 4000-us activation record are intact,
activated remains false and virtual time remains zero. No timer, callback,
media event or guest file operation completes.

Only the empty-list branch has executed. Populated-record filters, virtual
calls, completion/consumption logic and progress/delay behavior remain untested,
with untranslated callees stopping if reached. Existing bounded PSP memory,
synchronization, scheduling and media models remain necessary. There is no
interpreter/JIT fallback, readable/mounted disc0:, activation completion, game
asset read, rendered output, audio, title screen, gameplay or saves.

Next: inspect/translate Bgm0's actual entry and follow its startup calls while
preserving the seven blocked continuations and pending media requirements.
