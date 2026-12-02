# Last-thread controller reads — 2026-11-22

Run `scripts/Test-ControllerSamples.ps1`. Its seventh suite exercises empty
controller reads with no ready peer. ControllerInput also runs this suite.
The game controller backend remains disabled; fixtures are not game input.

## Explicit idle wait

ThreadServices now has opt-in allow_idle_controller and pending_idle_controller
state. When enabled, a validated empty read can retain its CPU and request even
when no peer is ready. The read HLE sets the saved return PC and stops at
Idle controller read pending. No timer is invented and no output record is
written. As with the existing idle sleep/delay paths, the owner remains marked
running only to identify the staged wait; guest code must remain stopped until
Runtime::run has unwound and an event handler resumes execution.

The opt-in defaults off. Preflight checks callback/IRQ permission, original
return PC, thread states, ready queue, timer deadlines and unique timer orders.
Other wait/switch/start/clock paths recognize the new pending state so they
cannot silently overlap it with a second idle operation. Multiple controller
readers, inconsistent states and unknown stops remain refusals.

## Earlier timers and actual sample events

The existing idle-timer resumer recognizes a staged idle controller read. Through
the sampling clock's deadline guard, it can expire a timer strictly before the
next sample: the reader becomes a distinct blocked controller waiter, the timer
thread runs, and the read request and complete saved CPU remain retained. The
reader receives no fabricated successful result. Ordinary sample/timer callbacks
cannot bypass controller-reader arbitration while this wait is staged.

The same joint event handler used for reader/timer ties now also accepts a staged
last-thread read. It publishes one supplied record at the real modeled sample
deadline, restores result1 and chooses between the reader and all due timers.
Reader-first equal-priority policy and timer FIFO are unchanged. With no due
timers the reader resumes itself, without a fictitious thread switch or timer
allocation. A controller-only wake therefore does not consume a timer-order
counter, including when that counter is already at its maximum.

## Verification

The native fixture issues the actual read HLE through Runtime::run and verifies
that staging preserves exact CPU/RAM and creates neither a ready-peer handoff
nor a timeout. A supplied record at17502 resumes its native continuation with
the expected bytes and return1. Priority tests exercise equal-time reader/timer
choices and multiple timer FIFO.

An earlier-event chain wakes a display waiter at16684 and a software timer at16800,
with no input inserted early. Both peers then issue actual delay requests; the
sample at17502 wakes the original reader, preserving peer deadlines66694/66810
and its original output address, count, stack, floating-point and VFPU state.
Twelve unsafe-stage and twenty invalid-event cases verify refusal without partial
state changes. Additional checks cover unknown stops, conflicting transitions,
unsupported callbacks and controller-only completion with maximum timer serial.

All seven focused suites, nine existing scheduler suites and the211-routine/
217-wrapper native startup regression pass. Evidence under local/reports:
controller-idle-initial-regression.log, controller-idle-read-first.log,
controller-idle-native-final.log and controller-idle-scheduler-regression.log.
The first focused run passed. Old scheduler suites retain some existing warnings
in unchanged files; focused suites compile with warnings enabled. Full unchanged
audio suites were not rerun.

## Next integration

A real input source and native startup binding are next; future wait cases
should be added when game execution demonstrates they are needed. Running-thread
delivery, sleep-only idle peers, multiple readers, cancellation/exit lifecycle,
negative/latch APIs, cycle-cost modeling and earlier non-timer external events
remain unsupported. Event owners must pass known external deadlines and serialize
host mutations across publication. No backend is newly enabled in the game,
fixture record inserted there, dependency, framework patch, interpreter/JIT
fallback or publication was added.
