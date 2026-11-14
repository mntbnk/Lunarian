# Actual UMD callback and continued sleep — 2026-11-15

`scripts/Build-UmdCallbackSleepProbe.ps1 -IsoPath '<your ISO path>'` runs the
preceding regression chain and derives a separate 189-routine corpus. Its one
new seed is the complete UMD callback at 0x08902140, size 0x94, through return
delay 0x089021D0. The next getter at 0x089021D4 remains a separate earlier seed.
Earlier modes retain their exact stops and untranslated-callback checks.

The entire callback was inspected. It stores its notification argument, updates
two flag bytes from the argument's bits and returns zero, without calling a
service or using stack storage. At Disc's actual SleepThreadCB boundary, queued
callback 0x3003 belongs to UID 0x103 with count one, argument 0x32 and common
argument zero. Its actual recompiled body writes 0x08AC97B4=0x32 and bytes
0x08AC97B8/0x08AC97B9=1. The host does not assign those game flags.

The existing CallbackDispatch transfers that notification into its visible
in-flight record, calls the AOT body in the owning thread with a separate
bounded stack area, checks its zero return, and restores every CPU register,
FPR/vector bit and control. The existing stateless callback-return hook is
reused. The callback remains registered; its consumed notification count and
argument become zero, and its ownership list remains intact.

A new bounded CallbackSleepContinuation arms only at an unwound, running-owner
SleepThreadCB pending-callback stop. It requires no wake credits, no ready
competitor and no pending wait/handoff. After delivery it requires the exact
restored CPU/identity, unchanged virtual time, an eligible owner and no further
pending callbacks. It re-enters the actual import wrapper, whose existing HLE
handler stages sleep. The expected full context differs only in v0=0 and PC
equal to the original return address. It does not return the game caller from
sleep or invent a wakeup.

This follows the callback-enabled nature of the
[PSPSDK sleep contract](https://pspdev.github.io/pspsdk/group__ThreadMan.html).
Reference inspection of
[PPSSPP's sleep and callback-return handling](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
also confirms that callback delivery must preserve sleep/wake-credit semantics.
No PPSSPP code is copied or linked.

At time 4000 the restored Disc continuation is PC/RA 0x089327C8,
SP 0x09FCB680. Its sleep is staged without time progression or a thread switch.
Only the existing validated scheduler then commits Disc sleeping and expires
SoundMain's real deadline at 4200. This is the fifteenth handoff/thirteenth
blocking switch. SoundMain receives its complete saved context, executes its
real state-two polling and stages its next delay at 4410/order 24. This intermediate
stop is `Idle delay pending`, PC 0x0892D978, SP 0x09FC3EA0, UID 0x106.
At that intermediate checkpoint the next delay has not expired or been
committed to the timer list yet.

All ten full guest stacks are byte-identical to the pre-callback snapshot;
the callback is a leaf. Every prior heap payload is preserved and the complete
manager partition remains 131 blocks/496368 used bytes. The Disc root, mutex,
records and buffers remain checked by the preceding checkpoint. Disc's saved
context is its exact successful sleep continuation. Eight other paused contexts
are unchanged; SoundMain returns to the same full polling continuation. The
three vblank waits still remain at 16684 with original orders 2/3/4 at this stage. DevModule retains
two wake credits. The scheduler expires one delay, bringing expired delays to
20, with no vblank expiry; timer serial remains 23 while the new delay is staged.

Host/guest mutex checks remain in force, and SoundMain then has 64 matched
semaphore acquire/release pairs, no blocks/wakes and no request completion.
Activation remains complete and no replacement, eject, guest file handle,
asset data or audio completion is fabricated.

The final extension advances only through actual scheduler deadlines. SoundMain
self-resumes and runs its real polling body 59 further times at 4410 through
16590, preserving its full continuation on every cycle. Its next 16800 delay
is then committed, while the earlier three vblank waits expire together at
16684. Deadline/FIFO/priority selection restores DevModule UID 0x102, PC
0x08932CFC. User_main 0x100 and MyThread-Main 0x109 are ready in that order;
SoundMain stays delayed to 16800/order 83 and Disc remains asleep.

Final counters are 16 handoffs, 14 blocking switches, 79 expired delays and
three expired vblank waits, with timer serial 83 and 241 matched semaphore
pairs. All ten stacks, all stored CPU contexts (apart from Disc's checked new
sleep continuation), all old heap payloads and callback effects remain checked.
The final explicit diagnostic stop is `First vblank selected; DevModule
continuation not executed`. No DevModule instruction runs after that selection,
and no rendered frame is implied. The focused extension also passed on its
first run: `local/reports/umd-callback-vblank-check.log`.

`test-callback-sleep.cpp` uses synthetic callbacks, the existing dispatcher and
the real sleep HLE handler to test delivery/return, exact wait staging and
one-shot continuation. Ten read-only refusal cases cover pending notifications,
changed clock/CPU/identity, an unsupported body stop, interrupt gating, stopped
owner, wake credit, ready competitor and missing callback-state provider. Wrong
import/wake-credit arming and an unexpected import re-entry failure are also
required to remain explicit. Synthetic fixture bodies are not game code.

Focused continuation tests and native execution passed on their first runs:
`local/reports/umd-callback-sleep-check.log`. Native exit 10 means this incomplete
milestone after all assertions; it is never title-screen success.

Scope remains deliberately narrow: this is an explicit harness continuation
after native frames unwind, not a general asynchronous callback-wait engine.
Callbacks arriving after an owner is already sleeping, nested waits/callbacks,
elapsed callbacks, nonzero-return deletion, wake-credit/ready-competitor paths
and general callback lifecycle remain unsupported by this continuation. Earlier
service failures remain visible unless this checked mode handles this exact
observed path. Other notification-bit patterns are not claimed tested.

Next: inspect and execute the selected DevModule continuation, preserve the two
other newly ready contexts, and identify the next real code/service requirement.
Initial inspection shows its 0x08932CFC branch loops to 0x08932CE4 and calls
0x0891D510 then 0x0891D784 before waiting for another vblank. Actual queued
device-request handling from this new state has not executed; no completion
is assigned by the host.

PSP memory, scheduling, synchronization, UMD and callback ABI behavior still use
bounded host models. All game routines here are AOT compiled; there is no
interpreter/JIT fallback. Guest asset IO, audio output, rendering, title screen,
gameplay and saves remain absent. Game dumps/assets and generated bodies stay
outside Git. Nothing is published.

The complete preceding regression chain, expanded continuation tests (including
unexpected import re-entry failure) and final first-vblank checkpoint pass:
`local/reports/umd-callback-sleep-probe.log`. Old modes retain their exact
untranslated-body or unsupported-service stops. Final native mode checks the
selected DevModule context, 241 semaphore pairs and explicit before-execution
boundary. No compilation or native execution failure occurred. Whitespace
review and tracked-game-file audit pass. Nothing is published.