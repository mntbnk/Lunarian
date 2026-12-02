# Explicit sample-clock Output2 timeline — 2026-11-16

Re-inspected the actual pinned
[audio-event implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/__sceAudio.cpp).
It uses 64-frame updates at 44100 Hz, schedules the next update relative to its
original phase when late, and can restart the SRC phase when starting idle
playback. Other mixer/DMA activity can suppress that restart. Its event period
is rounded to CPU cycles and recalculated on clock changes. These reference
observations do not establish PSP hardware timing or the game's completed
CPU-clock configuration.

The new code deliberately implements an explicit ideal sample-clock profile,
not that cycle-rounded event system. Output2BlockClock expresses one 64-frame
period as 640000/441 microseconds. Each deadline is calculated from anchor plus
the rational total for its ordinal, rounded upward only at the microsecond
boundary. Repeatedly adding rounded 1452us periods would accumulate error;
this clock does not. Checked quotient/remainder arithmetic avoids overflowing
the multiplication at long horizons. Epoch/index/deadline/frame tokens reject
stale events within a clock/timeline, including across idle restarts.

Output2Timeline privately owns the existing tested descriptor channel and clock
so direct outside queue mutations cannot desynchronize them. It exposes:

- Reservation and guarded idle release.
- Submit(volume, pointer, caller, now), which arms the first block on an idle
  start. A second submission and busy result preserve the existing phase.
- next(), which reports the exact scheduled event.
- tick(event, now), which consumes at most one 64-frame block at a due event
  and returns owned accumulator samples with that event's original timestamp.
- Completion-receipt pickup, using the existing channel's caller/ticket guards.

The controller rejects time going backward, stale/early ticks and submissions
at or after an unserviced deadline. Due events must be serviced first; late
events are processed individually rather than skipped or reanchored to now.
Guest samples are read at service time, not reconstructed historically. When
the queue drains the clock disarms; a later idle start creates a fresh phase.
No empty-queue samples are fabricated.

Submission/consumption is staged on private channel/clock candidates before
publication. A failed arm, stale event, unsupported queue operation or inability
to represent the next deadline cannot leave an armed descriptor, partially
consume a buffer or advance phase. A release cannot discard an active queue or
unacknowledged wait. No guest RAM writes are performed by the timeline.

This is a standalone host model using synthetic PCM. Tests explicitly service
ticks while there is no waiter; there is no running native game CPU or automatic
event dispatcher involved. The previous Output2Idle adapter remains separate
and still uses its fixture policies. The timeline is not wired into ThreadServices,
Runtime instruction accounting or any normal HLE binding.

The fixed profile omits CPU-cycle truncation, clock changes, host call cost,
other mixer channels sharing phase, resampling, underrun/device behavior,
multi-thread ownership and Windows output. Treating its exact rational math as
measured hardware compatibility would be incorrect. Tokens are not global
cross-instance authentication; a future scheduler must retain queue ownership.
Caller tuples still need to come from validated thread context in that adapter.

Test-Output2Timeline.ps1 verifies 4410 consecutive rational deadlines and exact
640000us periods every 441 blocks. A queue test consumes the first 192 frames
in three ticks before a second submission, verifies the phase is retained,
changes an unread guest sample and completes the first descriptor at tick eight.
The second descriptor is serviced late without losing/repeating PCM or changing
scheduled phase. Other tests cover busy submissions, stale epochs, idle restart,
strict event/submission ordering, early/backward calls and atomic arm/next-event
overflow refusal. Full guest RAM remains unchanged apart from the test's
explicit source mutation. No wall-clock sleep or device is used.

Initial and final tests pass without compiler warnings:
local/reports/output2-timeline-first.log and output2-timeline-final.log. Existing
exclusive import waits, descriptor behavior and native reserve/SDK/SAS-refusal
regressions still pass: output2-timeline-idle-regression.log and
output2-timeline-sdk-regression.log. The main module build includes this suite;
the unchanged full build chain was not rerun. No new dependency installed.

Normal boot remains at expected AVCODEC exit ten with full CPU/RAM/semaphore
intact: output2-timeline-native-baseline.log. Main corpus190, worker202 and
reserve/SDK3 probes remain separate. This turn adds no game-body translation,
title/frame, gameplay, saves, normal audio submission or Windows playback.
Host PSP service/hardware models are still required; no CPU interpreter/JIT
fallback. Private files/generated code remain ignored; nothing published.

Next: integrate this explicit profile with actual instruction/event boundaries
and a validated caller wait, then handle shared/multi-thread audio ownership.
The SDK/SAS representation and normal module capability gates remain unresolved.

Follow-up: output2-timed-idle-review.md connects this timeline to an isolated
validated worker and block-by-block waits. Native instruction accounting and
normal multi-thread output remain unconnected.
