# Last-runnable timed waits reach the earlier UMD event — 2026-11-14

`scripts/Build-IdleDelayProbe.ps1 -IsoPath '<your ISO path>'` runs the previous
regression chain, independent timed-idle tests and --idle-delay with the same
180-routine corpus. No game body is added. This extends the project's bounded
PSP scheduling/time model, rather than adding framework or interpreter support.

## Timed idle transition

Last-runnable delay is a separate opt-in from last-runnable sleep. Existing
delay duration/rounding and callback checks remain in force. With no ready
thread and valid switch prerequisites, the service stages the real successful
continuation plus a deadline and prospective timer order, then stops at
`Idle delay pending`. No time, deadline in the thread record, timer serial or
delay counter commits inside the native game frame.

After frames unwind, the idle commit considers both existing thread timers and
the staged parent's timer. It chooses the earliest deadline and priority/FIFO
order among simultaneous expiries. An earlier other-thread timer can wake that
thread while the parent remains delayed. If the parent's own timer expires
first, the same guest thread resumes with its full saved CPU. That interval is
counted as an idle resume, not a handoff between two guest threads.

Commit installs the parent's timer and advances the timer serial/delay count;
if that timer expires immediately at the chosen boundary, expiry clears its
thread deadline again. Invalid state, arithmetic overflow and external-event
horizons remain strict. No commit crosses or coincides with an earlier external
event. Sleep-only and older diagnostic profiles retain their exact behavior.
Last-thread vblank and external media-event delivery remain incomplete.

## Actual SoundMain execution

The probe first validates the preceding state-two polling/refused delay. It
then enables timed idle and retries only the refused DelayThreadCB import.
The already executed polling code is not rerun before accepting that request.
Its 100-us argument uses the established 210-us diagnostic duration, giving a
deadline of 420 from current virtual time 210.

After committing that timer, actual recompiled code resumes at 0x0892D978,
returns through the processor and polls the same three device requests again.
They are still incomplete, so state two remains and another delay is staged.
A bounded loop repeats this actual path for eighteen additional timer expiries,
at 420, 630, ... 3990 us. It is not a host-supplied polling or completion loop.

At 3990 the next staged sound delay is 4200, but the pending UMD activation
record is 4000. The commit API refuses before changing any state because the
external event must be handled first. Time does NOT advance to 4000 or 4200,
and activation is NOT completed. The stop remains `Idle delay pending`, with
the next request staged and SoundMain still logically running. Its next timer
is not installed in the thread record until an event-aware commit can proceed.

There are nineteen committed/expired sound delays total, including the first
startup delay. Timer serial is 22, idle resumes 19 including Background's first
sleep transition, and actual guest-thread handoffs remain thirteen/eleven
blocking handoffs. Same-thread timer resumes are not recorded as extra switches.
The three request predicates have run nineteen times: semaphore counters are
61 acquires/61 signals (four startup pairs plus 57 polling pairs), count one,
no waiters, blocks or wakes. No request completes and SoundMain stays in state two.

Every timed resume compares the entire restored CPU with its staged continuation.
The full SoundMain stack is unchanged across these iterations. All nine other
blocked full stacks/contexts, exact vblank deadlines/order and Disc's 0x20 wait
remain intact. The notification is still count one/argument 0x32 and activation
remains pending at 4000. Every used heap payload is unchanged; accounting stays
125 manager blocks/102560 used bytes. Existing mutex checks still pass.

## Independent checks and limits

Tests cover deferred native-frame unwinding, self resume, earlier other-thread
expiry, equal-deadline priority/FIFO, exact CPU/NaN preservation, opt-in and
short-duration refusals, overflow, external horizon/tie refusal, wrong stop,
interrupts/callbacks, invalid staged order/deadline/context and duplicate commit.
Existing sleep-idle, delay and vblank tests also run. The synthetic test bodies
are confined to service tests, never registered as game replacements.

This is deterministic diagnostic time, without CPU-cycle accounting or a general
event engine. Requests, jobs and media are not fabricated to move startup along.
The next missing behavior is handling the pending UMD activation event at 4000
while a timed wait is staged, preserving its real callback/drive-wait contract.
Do not bypass that event to reach a later thread timer.

There is no interpreter/JIT fallback, mounted/readable disc0:, activation
completion, guest asset read, audio, rendering, title screen, gameplay or saves.
Game files/generated bodies stay outside Git; nothing is published.
