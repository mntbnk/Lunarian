# Initial callback-enabled vblank continuation — 2026-11-14

`scripts/Build-CallbackWaitProbe.ps1` rebuilds/runs the 21 regular boot modes,
their service tests, the separate callback-body probe and callback dispatcher
tests, then builds a distinct 150-routine corpus. It adds the full Main entry
at 0x08932904, size 0x218 through its final return before Background entry.
Generated code and all game inputs remain ignored under local/.

The new `--callback-wait` mode first reaches the same original pending-callback
stop and checks the established startup state. A continuation record captures
the running owner, full CPU context, runtime identity, virtual time and next
vblank deadline. The already-tested driver executes both actual callbacks,
checks their zero returns and game-memory effects, and restores the complete
interrupted CPU. This happens before any synthetic heap/mutex tests.

Only with no remaining pending callbacks, unchanged context/owner/time and no
pending handoff does the continuation re-enter the actual AOT vblank import
wrapper. Its existing handler stages a real wait and unwinds. The driver then
completes that deferred switch using the existing scheduler. The caller does
not return past the wait: user_main's next PC/result are saved until expiry.
The expected parent context is derived from the original interrupted context
with only PC set to RA and v0 set to zero.

Reference review: [PPSSPP sceDisplay.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceDisplay.cpp),
`sceDisplayWaitVblankStartCB` and `__DisplayWaitForVblanks`, enroll a callback-
enabled wait; callback return does not satisfy a vblank. That reference also
accounts for syscall execution time and near-boundary extra-frame behavior.
Our existing diagnostic profile has no execution-cycle accounting, is at
virtual time zero and rejects any time change across callback delivery. Its
deadline remains 16684 microseconds. This bounded zero-elapsed path does not
implement general PSP wait/callback timing. No implementation source was copied.

Observed transition:

| Thread | State after continuation |
| --- | --- |
| user_main, UID 0x100 | Waiting vblank until 16684, timer order 3 |
| DevModule, UID 0x102 | Prior vblank wait until 16684, timer order 2 |
| SoundMain, UID 0x106 | Prior delay until 210, timer order 1 |
| MyThread-Main, UID 0x109 | Running actual recompiled prologue |

The sixth switch is 0x100 -> 0x109, a vblank wait; it is the fourth blocking
switch. The remaining ready queue is 0x101/0x103/0x104/0x105/0x107/0x108.
The virtual clock remains zero; no delay or vblank expires, no display event
fires, and no framebuffer is produced.

Main saves s0-s3 and RA in its real 32-byte stack frame, then calls
sceKernelChangeCurrentThreadAttr with a0=0 and a1=0x4000. That import is missing:
PC 0x08A2F780, RA 0x08932928, SP 0x09FABEA0, K0 0x09FABF00, UID 0x109.
The probe requires this exact stop, every CPU register/vector/control value
expected after that prologue, and the actual saved stack values. Main is now
executing, but its FPU-control setup and later VFPU instructions have not run.
No attribute-change success or compatibility is claimed.

Postchecks also require all three paused full stacks/contexts unchanged, both
callback notifications cleared by their actual completed bodies, their precise
game-memory effects, all three timer records, ready/running/wait states and the
101-block/57872-byte startup heap partition and object graphs. Continuation tests
cover real wait-handler enrollment, blocking/switching without expiry, one-shot
use and read-only refusal for pending notifications, clock/context/owner changes,
callback failure, disabled-interrupt profile and wrong import boundary.

Remaining limits: this is a diagnostic running-owner path with two explicitly
selected startup callbacks, not automatic general callback dispatch. Already-
waiting owners, nested waits/callbacks, deletion, cross-module GP, elapsed
callback accounting and near-frame-boundary timing remain unsupported. The
standard boot and separate callback-body modes retain their older checkpoints.
PSP thread, memory, synchronization, callback and virtual display timing services
still use bounded host models. Game code uses AOT translation with no interpreter
or JIT fallback. Audio, rendering, title screen, gameplay and saves remain absent.

Next: review and implement only the actually requested thread-attribute change,
then inspect the next executed game routine/service. Do not enable it by
returning success without updating/validating thread state.
