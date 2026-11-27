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
