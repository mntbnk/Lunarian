# Callback execution experiment — 2026-11-14

The regular boot probe still stops at user_main's callback-enabled vblank wait.
Owner UID 0x100 has pending memory-stick and power notifications. General
callback scheduling remains unsupported. A separate initial-running-owner
continuation now exists in [callback wait review](callback-wait-review.md);
the body-only experiment described here retains its original endpoint.

`scripts/Build-CallbackProbe.ps1` first rebuilds/runs all 21 earlier modes and
service tests. It derives a separate ignored corpus with three reviewed game
routines: memory-stick callback 0x088FE4C4 (0x84 bytes, including tail blocks),
power callback 0x088F0CE4 (0x28) and power-flags processor 0x088F7178 (0x6C).
This yields 149 game routines plus the existing import wrappers. The earlier
146-routine corpus and its exact failure checkpoints remain separate.

The callback entry convention and notification transfer were reviewed in
[PPSSPP's thread/callback implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
particularly `__KernelRunCallbackOnThread` and `ActionAfterCallback::run`.
Arguments are notification count, latest notification argument and common
argument. Pending count/argument transfer to the in-flight call before execution,
so a new notification can remain pending independently. A nonzero return has a
deletion meaning; this experiment stops because that lifecycle is unimplemented.
No implementation source was copied or linked.

The diagnostic driver runs only after the original boot stop has unwound and
the existing startup graph/state checks pass, before synthetic heap/mutex tests
can alter the checkpoint. It explicitly selects the two pending callback IDs
in owner creation order. It requires the current modeled and runtime owner to
agree, an enabled-interrupt profile, no pending handoff, a translated entry,
valid stack space and a pending notification. The callback uses its owner's
stack below the interrupted SP, with a 128-byte diagnostic reservation; this is
not a claim of an exact PSP kernel callback frame layout. A bound return sentinel
detects the actual game return. Full CPU context is restored only after a
verified zero return, with unchanged owner identity and SP. Unknown bodies keep
their original stop reason, CPU and in-flight notification record.

The memory-stick inserted notification (count 1, argument 1, common 0) follows
the real game's inserted path: counter 0x08AC9730 becomes 1 and flags at
0x08AC9724/25 become 1. Its removal path calls another untranslated routine;
that path is not tested or claimed. The power notification (count 1, argument
0x10E4, common 0) stores flags at 0x08AC967C and calls the real flags processor.
This profile has neither 0x80000 nor 0x10000 set, so its other handlers are not
executed. They remain untranslated explicit stops if reached.

Checks require actual returns from both bodies, the above game-memory effects,
complete CPU restoration (including floating/vector state), preservation of
the owner's stack at/above interrupted SP and all other thread stacks/contexts,
unchanged ready queue, five switches, zero virtual time, the two earlier waits
and 146-routine startup object graphs. Scratch below the interrupted SP may be
modified by callback code. The dispatcher has separate tests for notification
transfer and renotification, owner/boundary/stack refusal, nested dispatch
refusal, unsupported bodies and nonzero/inconsistent returns.

The probe ends after this experiment. It does not re-enter the vblank import,
enroll user_main in a wait, expire a timer or run Main/Bgm workers. General
callback-enabled wait semantics, nested callbacks, callback deletion, callback
GP across modules, callbacks on other waiting owners and callback time accounting
remain unsupported. No filesystem/storage implementation, audio, rendered
output, title screen, gameplay or saves is established. Execution remains AOT
game code plus bounded PSP service models; there is no interpreter/JIT fallback.

Next: connect proven callback execution to the owner-specific vblank wait
continuation, review scheduling/deadline semantics and inspect the next real
function/import reached. Preserve this independent experiment as a regression.
