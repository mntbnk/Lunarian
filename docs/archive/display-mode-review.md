# Display-mode state and required vblank wait — 2026-11-27

`-GuDisplayWait` retains the same254-routine/217-wrapper corpus and binds a
narrow stateful sceDisplaySetMode. It accepts LCD mode0,480×272, retains that
configuration and stages the caller's result for the next diagnostic vblank.
It does not return through native game code before the wait completes, present
a framebuffer, or claim that rendering works.

The pinned primary [sceDisplay source](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceDisplay.cpp)
validates these parameters and includes an implicit vblank wait on success.
No source was copied or linked. The existing60000/1001-Hz diagnostic phase gives
deadline33367 at current time16684; this is a declared virtual timing policy,
not a measured PSP service cost or host wall-clock sleep.

ThreadServices now supports an exact-duration idle HLE result, separate from
DelayThread's duration rounding. It validates the actual current worker,
interrupt/return context, all existing timers/orders, callback absence and
idle scheduling availability before saving v0=0 and the native return PC.
The pending idle record is committed only by the existing timer/event arbiter
after native unwind. This uses the generic timed-result representation; exact
PSP kernel wait-type reporting remains unsupported. No clock advance occurs
merely because the display request was staged.

DisplayModeServices tracks the waiting owner, deadline and return PC. Host-side
completion is allowed only when the scheduler actually selects that owner's
matching continuation at/after its deadline. Unsupported mode/size, scheduling
state or duplicate requests stop explicitly instead of supplying fake errors
or premature completion. Framebuffer submission and presentation remain unbound.

Test-DisplayMode processes the real timer state machine in synthetic fixtures:
the earlier16800 timer wins ahead of the17502 external event and33367 display
deadline; external events cannot be skipped; an isolated owner completes at33367
exactly once. Full CPU/main-RAM/VRAM and refusal atomicity pass. Initial test
compilation reported one indentation warning, corrected before full native build.
Evidence: local/reports/display-mode-tests-first.log and the full native log.

The native full build passes at staged wait: PC/RA08A0EFC4 SP09FABE30 UID109,
mode retained, requests1/completions0, deadline33367. Full CPU/main-RAM/VRAM and
all earlier proofs pass. Only the display owner's saved continuation changes;
other saved contexts, clock16684 and deadlines16800/17502/17684/41684 remain
unchanged. Evidence: local/reports/gu-display-wait-first.log. No native runtime
or compile failure. Next commit the wait through the arbiter and execute the
earlier SoundMain continuation before processing later input/display events.

## Native timer handoff and contended module gate

`-GuDisplayAudio` commits the display worker's staged wait through the existing
idle arbiter. The16800 SoundMain deadline wins ahead of input17502 and display
33367. Worker109 is genuinely parked until33367, its saved display continuation
is preserved, and SoundMain resumes from its original AOT context. This does
not skip to the display deadline or run the blocked display caller.

The first attempt incorrectly expected the earlier four-poll idle pattern.
Actual game code takes a new path and requests semaphore0x4000 (`COModule`),
whose count is zero and whose waiters remain unchanged. The scheduler has no
ready peer and currently cannot park a last running thread on a semaphore, so
the request is explicitly refused. No release/token or owner was invented.
The failure identified a missing scheduling path, not a reason to force the
old polling behavior. Receipt: gu-display-audio-first.log.

Read-only observation captures the actual lock entry0x08932194 with sync object
0x08B0A5E0. Its member semaphore ID is4000. An independent prediction checks
the native16-byte frame, two register saves, argument setup and complete
CPU/main-RAM/VRAM at the WaitSema import0x08A2F808, RA0x089321B4, SP0x09FC3E50.
Before that lock, SoundMain's writes are bounded to its own stack; all other
main RAM is unchanged. This is an exact local lock prediction plus bounded
caller-stack verification, not a claim that every intermediate caller register
was independently predicted. Other saved contexts, prior stalled GE state,
mode state and later deadlines remain intact.

A first observation filter incorrectly treated the parent pointer0x08B0A570
as the lock subobject, so it missed the entry. The corrected observer resolves
the actual argument's semaphore member instead of guessing that address.
No game instructions or service results changed. Trace-mode experiments stopped
in earlier constructor-observation checks and were not used as evidence for
this phase. The normal-dispatch diagnostic replay passed at the supported
refusal boundary: local/reports/gu-display-audio-checked.log.

The final state is time16800, SoundMain at its unsupported idle-semaphore wait,
display deadline33367, input17502, main/storage17684 and module-loader41684.
The semaphore request is not committed: no waiter is added and no block count
increments. The display wait is committed and remains incomplete. No input
sample is manufactured. Next: implement idle semaphore parking/wake and service
the earlier input event before advancing later deadlines. Rendering and GPU
stall advancement remain unsupported.

The final reproducible `Build-AvcodecLoadProbe.ps1 -GuDisplayAudio` run passes
all prerequisite suites and this exact native refusal boundary. Timer serial,
delay/expiry/selection counters advance once; no unsupported semaphore wait or
display completion is committed. Evidence:
local/reports/gu-display-audio-final.log. No game-code or runtime behavior was
altered to fit the initial polling/filter assumptions; only their checks were
corrected to the observed and independently inspected native lock path.
