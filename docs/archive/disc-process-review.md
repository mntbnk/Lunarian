# Actual Disc processing reaches callback-enabled sleep — 2026-11-15

`scripts/Build-DiscProcessProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain and derives a separate 188-routine corpus. Three inspected
complete seeds are added: existence check 0x088FC08C/0x1C, accessor
0x088FC0A8/0xC, and virtual processing routine 0x088FD5AC/0x440. Its final return
delay is 0x088FD9E8; the next prologue at 0x088FD9EC is excluded. Earlier modes
retain their exact original stops.

The existence check returns one for the actual published root and the accessor
returns that root. Disc's caller reads the descriptor at vtable+8 (0x08AF1FE4),
with adjustment zero and target 0x088FD5AC, then makes the actual indirect call.
Both raw jump tables were inspected: eight entries at 0x08A6A898 and ten at
0x08A6A8B8, all aligned in-body block starts. The observed empty-state path
does not exercise their nonempty state cases or the file/device helper paths.

The processor locks/unlocks the existing object mutex, finds no active work
and calls the existing worker sleep wrapper 0x0893276C. That wrapper finds Disc's
metadata row 0x08ACA2D0, sets row+28 to one and calls import 0x08A2F820,
ThreadManForUser NID 0x82826F70 (sceKernelSleepThreadCB). This is callback-enabled
sleep. It must service callbacks; see the primary
[PSPSDK contract](https://pspdev.github.io/pspsdk/group__ThreadMan.html).

The first native test exposed this real limitation: the existing service stops
with `SleepThreadCB callback delivery unimplemented` because UMD callback 0x3003
is pending. An initial test expectation incorrectly assumed an idle-sleep stop;
the service was not modified to meet that assumption. Exact stop checks now
require the actual unsupported service and unchanged notification. A later
test caught another expectation error: s4 is one, set by the branch delay slot
at 0x088FD7B8; tracing that instruction corrected the assertion. The generated
game instructions and host service behavior were not changed for either fix.

Exact checkpoint: PC 0x08A2F820, RA 0x089327C8, SP 0x09FCB680, UID 0x103.
The sleep service has not returned or enrolled a wait. v0 still holds the
GetThreadId result 0x103; live s0 is the metadata row, s1/s4 one and s2/s3 zero.
The wrapper saved root/return 0x088FD990, processor saved caller registers
s0–s4/return 0x08932C3C, and entry saved return 0x09FCB6C0 remain checked.
Live s5–s7, GP/FP, FPR/vector bits and controls stay preserved. Residual
constructor frames are reused by the processing/wrapper frames and are not
mistakenly compared with their earlier values. A full active-stack byte
comparison is not claimed.

The published object, constructor fields, two record serials/vtables, two
actual buffers and alignment markers, unlocked mutex host/guest identity and
complete manager partition still pass: 131 blocks/496368 used bytes. Every
older used payload remains byte-identical. Nine other blocked full stacks and
contexts, exact deadlines/order, the stored pre-wait Disc context and pending
UMD notification remain unchanged. Game UMD flags remain zero because that
callback has not executed.

Disc remains running with no pending handoff, idle sleep or delay. Time is
4000, SoundMain deadline 4200/order 23, handoffs 14 and blocking switches 12.
A direct scheduler-resume attempt from this unsupported stop is refused with
CPU, current thread, time and pending callback preserved. This is an explicit
guard against skipping the missing callback support, not a successful sleep.

Focused native assertions pass: `local/reports/disc-process-check.log`. Native
exit 10 means this incomplete execution checkpoint, never title-screen
success. The build script accepts only that status after all assertions pass.
The initial failed expectation is also recorded in the work log.

Next: inspect the complete UMD callback at 0x08902140 and integrate tested
callback delivery/return with SleepThreadCB, preserving its wait semantics and
all other contexts. Do not discard the notification, set game readiness flags
from the host or turn this into an ordinary sleep to get past the stop.

Reference review of PPSSPP's `__KernelSleepThread` and
`__KernelSleepEndCallback` also shows that callback return must preserve sleep
and wake-credit behavior; delivering a callback alone does not justify a fake
successful return from the wait. See its
[thread implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp).
This was reference inspection only; no PPSSPP code was copied or linked.

No new PSP service is implemented here. Memory, scheduling, synchronization
and UMD services still use bounded host models. No interpreter/JIT fallback
is involved. There are still no guest asset reads, audio, rendering, title
screen, gameplay or saves. Game files/generated bodies stay outside Git;
nothing is published.

The complete preceding regression chain and new checkpoint pass:
`local/reports/disc-process-probe.log`. Earlier constructor/buffer/publication
stops remain exact. New mode-specific host mutex and final-stop checks also
pass. No host service behavior was relaxed; the unsupported callback stop is
required by the test. Whitespace review and tracked-game-file audit pass.