# Current-thread attribute request — 2026-11-14

The actual Main entry requests sceKernelChangeCurrentThreadAttr(0, 0x4000).
Main was already created with attribute 0x4000 and an initialized diagnostic
VFPU context. This request retains that attribute; it does not request a new
VFPU context or a vector-register reset.

Reviewed [PPSSPP's current-thread attribute handler](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
and [attribute error definition](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/ErrorCodes.h).
That handler accepts the VFPU bit in clear/set masks, rejects other mask bits,
and combines the masks with current attributes. The import NID/address were
also verified in the user's local import report: 0xEA748E31 / 0x08A2F780.
No implementation source was copied or linked.

The new bounded host service validates the masks, one consistent started/running
owner, matching runtime identity and no pending handoff. Illegal mask bits
return 0x80020191 before owner validation. Accepted unchanged attributes return
zero and append a bounded request trace containing owner, both masks and
before/after attributes. Unrelated existing attribute bits are preserved.

Actual flag toggles stop explicitly: permission traps, lazy VFPU ownership and
runtime enabling/disabling semantics remain unimplemented. We do not accept a
toggle merely because the host stores vector registers. Unknown/inconsistent
owners and diagnostic trace exhaustion also stop before state/result mutation.
Successful observed requests preserve every CPU/vector/control value except
the return register, guest RAM, readiness, scheduling and virtual time.

Tests exercise all VFPU clear/set mask combinations across initial attributes
0, 0x4000, 0x80000000 and 0x80004000. They distinguish unchanged requests from
unsupported toggles, verify illegal-mask results and ordering, preserved NaN
payloads and non-default control values, unknown/inconsistent owners, identity
mismatch, pending handoffs and trace capacity.

The separate Main attribute probe binds this service only after verifying the
prior exact missing-import checkpoint. It then re-enters the real import wrapper
and follows the actual Main body and readiness helper. It does not alter the
game's readiness flag to force initialization forward. Earlier probes retain
their original service bindings and stop points.

Observed execution in the 151-routine corpus: the single request comes from
UID 0x109 with masks (0, 0x4000) and before/after attributes both 0x4000. Main's
actual cfc1/ins/ctc1 sequence clears FCR31 bits 7..11 from initial 0xE00 to zero.
Its newly translated 0x088FACD4 helper (0x1C bytes) tests the game-owned global
at 0x08AC96C8. That global is zero; the real helper returns zero and Main takes
its vblank-wait path. The host does not supply a synthetic readiness result.

Main's saved wait continuation is PC/RA 0x0893294C, SP 0x09FABEA0 and v0=0.
The existing scheduler completes a seventh switch, UID 0x109 -> 0x103, selecting
the Disc worker by priority and ready-queue order. Execution stops immediately
at its untranslated entry: `No recompiled function registered at 0x08932BF4`.
Disc is selected/running in the model but none of its game instructions has run.
Its missing function is not treated as an empty successful body.

There are now four pending waits: SoundMain's delay at 210 and three vblank
waits at 16684 (DevModule order 2, user_main order 3, Main order 4). Timer order
1 belongs to SoundMain. Time remains zero with no expiry, vblank event, graphics
or audio. All four paused full stacks/contexts, Main's exact CPU/FCR31/stack
effects, remaining ready queue, callback effects and the startup heap remain
checked. Later game-side VFPU instructions have not executed. There is no
interpreter/JIT fallback.

Next: translate/review Disc's actual entry and its first called routine/service;
find the real initialization that produces Main's readiness state. Runtime VFPU
permission toggles and general hardware behavior remain unsupported.
