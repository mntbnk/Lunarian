# Actual Decode readiness and empty-list sleep — 2026-11-14

`scripts/Build-DecodeIdleProbe.ps1 -IsoPath '<your ISO path>'` runs the complete
preceding regression chain, then derives a separate 160-routine AOT corpus.
It adds three inspected game routines:

| Diagnostic label | Address | Bytes |
| --- | --- | --- |
| Decode object-ready test | 0x088FB8D8 | 0x1C |
| Decode object getter | 0x088FB8F4 | 0x0C |
| Decode pending-work routine | 0x088FBAD8 | 0x108 |

The final routine ends at its return/delay slot before the separate loop at
0x088FBBE0. Labels describe inspected behavior, not recovered debug symbols or
a particular supported codec. Existing 157-routine checks remain unchanged for
their original untranslated-readiness endpoint.

The actual ready helper tests the nonzero pointer created by game code; its
return lets the worker call the actual getter and pass that object to the
pending-work routine. No host readiness value or synthetic object is supplied.
The object's list at +36 is empty, its pool bitmap remains zero and the work
routine's local progress flag remains zero. It executes the existing AOT sleep
wrapper, which looks up the current thread ID and sets the game-owned sleep flag
before calling the existing SleepThreadCB service.

Native execution reaches a staged sleep continuation at PC/RA 0x089327C8,
SP 0x09FC8E80, UID 0x104. The three live frames (entry, work routine, sleep
wrapper), saved registers/returns and actual argument registers are checked.
The real UID lookup selects row 3 at 0x08ACA2F0, containing UID 0x104, and sets
its byte flag at 0x08ACA30C from zero to one. The next Data row's flag remains
zero. The initial test incorrectly assumed a creation-order-derived row 4;
the native trace exposed that assertion error. Only the checks were corrected,
using the actual UID-bearing row; no game memory was patched.

The existing deferred scheduler commits the ninth switch (seventh blocking
switch), Decode 0x104 -> Data 0x105. Decode genuinely sleeps with no deadline,
preserving its complete continuation. The next stop is immediate:
No recompiled function registered at 0x08932B54. Data's full initial context is
unchanged and none of its instructions has run.

There are now six blocked threads and six preserved full stacks/contexts.
The ready queue is Background 0x101 and Bgm workers 0x107/0x108. Disc's non-CB
UMD wait and its count-1/argument-0x32 notification remain intact. SoundMain's
210-us delay, three 16684-us vblank waits and 4000-us pending activation record
are unchanged. Virtual time stays zero; no activation/expiry/callback completion
or guest file operation occurs.

The heap remains 106 manager blocks/92224 used bytes. Registration links,
object/pool/serial/vtable fields, every pre-Decode allocation payload, restored
manager flags, live vector/callee state and all paused frames remain checked.
No new HLE service or fallback was added; actual game AOT code reaches the
previously modeled owner-specific callback-enabled sleep. Decode has no pending
callbacks of its own; Disc's notification is neither delivered nor discarded.

Only the empty-list path has executed. Populated-record iteration, record
completion, virtual calls, the progress/delay branch and decoding algorithms
remain untested, with untranslated callees stopping if reached. No record has
been decoded. There is no readable/mounted disc0:, activation completion, game
asset read, audio, rendered output, title screen, gameplay, saves or interpreter/
JIT fallback. Next: inspect/translate Data's actual entry and initializer while
preserving the six blocked continuations and pending media requirements.
