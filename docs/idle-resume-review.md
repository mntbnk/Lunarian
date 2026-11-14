# Last-thread sleep and first idle timer resume — 2026-11-14

`scripts/Build-IdleResumeProbe.ps1 -IsoPath '<your ISO path>'` runs the previous
regression chain, independent idle-scheduler tests and --idle-resume with the
same 178-routine corpus. No game body is added. This step extends the project's
PSP thread-service model; it is not a new capability supplied by the framework.

## Service transition

Last-thread sleep is opt-in. With one running thread, no ready thread, valid
switch prerequisites and SleepThreadCB's existing owner/callback checks passed,
the service stages an `Idle sleep pending` boundary. It stores the successful
sleep continuation (v0 zero, PC the import's return address), but does not change
running/sleeping states, time or thread identity inside the native guest frame.
Older modes leave this feature disabled and retain their exact refusal stop.

After Runtime::run unwinds, resume_idle_at_next_timer validates the staged
continuation and the complete thread/timer state. It finds the earliest future
thread deadline, gathers simultaneous expiries in timer order, then selects
priority with timer order breaking equal-priority ties. A later high-priority
timer does not expire early. The commit parks the sleeping parent, expires only
the due timer group and restores the selected thread's full saved CPU. No
interpreter/JIT or host sleep loop is involved.

The API accepts the next external-event deadline as a horizon. It refuses to
cross or coincide with that event, so unsupported media completion is not
silently skipped. Unknown-code stops, interrupt-disabled boundaries, pending
callbacks, changed contexts, invalid timer state, missing timers and invalid
resume PCs refuse without advancing time or committing a transition. The older
manual virtual-clock API also refuses while idle sleep is staged.

This remains bounded diagnostic timing. It adds last-thread **sleep** handling;
last-thread delay/vblank, general callback delivery, host asynchronous event
integration and CPU-cycle timing are not established. There is no general
automatic event loop. Native callers must invoke the commit only after frames
unwind and must provide the earliest outstanding external-event horizon.

## Actual startup execution

The probe first validates the earlier Background empty-queue refusal. It then
enables idle sleep and retries only the refused import at 0x08A2F820. The earlier
refusal had not changed the service's thread context, staged a handoff or
returned success. Guest queue processing and the thread-row flag store are not
re-executed. The new call stages Background's real continuation at 0x089327C8.

The earliest pending thread timer is SoundMain 0x106's existing 210-us delay.
The supplied UMD activation horizon is 4000 us, so the timer may expire first.
The thirteenth switch, eleventh blocking switch, commits Background 0x101's
sleep and selects SoundMain. Full CPU comparison requires its saved context at
0x0892D978 before execution. Exactly one delay expires; no vblank wait expires.
Virtual time becomes 210, while timer serial remains four.

Actual recompiled code resumes after DelayThread, restores its processor frame,
returns to the SoundMain loop and dispatches its existing state two. It stops
before untranslated 0x0892C46C, with RA 0x0892D910, SP 0x09FC3EA0 and the real
sound object as argument. Its state word remains two. This is an untranslated
routine stop, not a claim that the state-two body or audio processing works.

Nine blocked full stacks/contexts remain: Background replaces the now-running
SoundMain in that set. User_main, DevModule and Main retain their 16684-us
vblank deadlines and timer ordering; Disc retains its 0x20 wait. All five
sleepers remain asleep. The UMD activation record is still 4000, activated is
false and notification count/argument remain one/0x32. No media, callback or
file operation completes. All 125 used/free manager blocks and 102560 used
bytes remain checked, and every used payload is unchanged across Sound's
resumed execution. Both mutex service registries remain consistent.

## Evidence and remaining work

Independent tests exercise native-frame unwinding, exact full-CPU preservation
including floating/vector NaN bits, earliest expiry, simultaneous delay/vblank
expiry, FIFO/priority selection, opt-in refusal, external horizons including a
tie, wrong stop reason, interrupts, callbacks, context changes, malformed timer
states, no timers, invalid PC and duplicate commit refusal. The synthetic guest
function exists only in the service test, never as a game replacement.

The focused game probe and full-chain logs are local/reports/idle-resume-check.log
and local/reports/idle-resume-probe.log. Next: inspect 0x0892C46C and its actual
requirements before translating the state-two path. Later media/vblank event
delivery and general idle scheduling remain incomplete. No mounted/readable
disc0:, activation completion, guest asset read, audio, rendering, title screen,
gameplay or saves. Game files/generated bodies remain outside Git; nothing is
published.
