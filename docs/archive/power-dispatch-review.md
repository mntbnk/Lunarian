# Indirect clock-command dispatch — 2026-11-15

The clock argument entry has no direct call, but the relocated executable
contains a stored pointer to it at 08A30E5C. The surrounding eight-byte record
begins at 08A30E58 and has zero adjustment/indirection fields. A newly recompiled
dispatcher at 089228A4 now selects this actual record and calls the clock entry
through the real jalr at 08922A28. The record is neither patched nor replaced
with a host dispatcher. This establishes one isolated indirect route, not
normal game reachability or a value from a real game parameter stream.

Inspection now includes a bounded aligned initialized-section word scan with
R32 relocation classification, plus encoded HI/LO pairs and separately marked
unresolved low-half candidates. It finds the sole word 08A30E5C → 0880F838 with
an R32 relocation outside executable sections. Encoded references at 08922990
and 089229EC reconstruct 08A30E40 and 08A30E58. Matching registers are not proof
of reaching definitions; the static tool does not resolve arbitrary aliases,
uninitialized data, unaligned pointers or dynamic writes. Unpaired low-half
candidates use the target's high-page hypothesis, not a proven high register.
The executed selected path, rather than those candidates alone, proves dispatch.

The dispatcher masks its input to eight bits. For command 0x80, it scales the
index by eight, addresses the record with its encoded offset, loads the target
and invokes it. A probe with input 0x180 exercises the same masking and route.
Other command records, adjustment/indirection forms and command-stream fetching
remain untested. No decoder for a real game command file has been introduced.

Build-PowerClockProbe.ps1 now recompiles a fourth guarded unit, the 0x1F0-byte
dispatcher, alongside the previous argument/clock/reader units. It reproduces
and checks stored-word and encoded-address reports, disassembly and the
previous direct/zero-direct maps. Generated game code and reports stay under
ignored local/power-clock-probe. Main corpus remains 190 routines.

Seven branch cases now run in each of three modes: direct argument entry,
actual command dispatch 0x80 and actual masked dispatch 0x180. They preserve the
earlier explicit CPU-query and literal-argument fixtures. Setter requests still
capture and stop; no successful clock transition, starting profile or delay is
fabricated. Tests verify exact extra dispatcher/argument/clock stack words,
argument cursor/index writes, full RAM, stopped CPU, ancillary CPU bits and
equal-CPU returns through all real nested epilogues. The actual relocated
pointer/record and its R32 relocation are checked before execution. No host
replacement stands in for indirect dispatch.

An intermediate scanner compile emitted a formatting warning; split the line
without changing behavior. Initial automated build then failed because the new
probe used std::any_of without including algorithm. Added the missing include;
failure retained in local/reports/power-dispatch-first-run.log. All 21 cases and
inspection checks pass without warnings in power-dispatch-probe.log. No failing
check was suppressed. The full build chain already runs the expanded probe.
No sound/scheduler runtime code changed; no old full corpus rebuild for this
isolated inspection/AOT coverage addition.

The game's command dispatcher is itself native AOT code here. Executing a
game's existing command mechanism is not a CPU interpreter/JIT fallback. That
does not prove the regular dispatcher caller, actual command/argument data or
normal clock profile. The 222 MHz sound-timing model remains explicit opt-in.

The existing native executable still stops at unavailable AVCODEC, expected
exit 10, with CPU/RAM, requests and held semaphore preserved:
power-dispatch-native.log. No normal clock/sound provider enabled, no title
screen/frame/in-game audio or Windows sound claimed. Assets/generated game
code remain ignored; nothing published.

Next: trace the caller/context that supplies command 0x80 and the actual argument
stream before claiming real clock provenance. Clock stepping/transition waits,
competing scheduler events and genuine codec/module services remain missing.

Follow-up (2026-11-15): the native AOT command loop now fetches a synthetic
clock/end stream and dispatches through the original relocated tables. All
28 isolated branch cases pass. Actual script data and normal clock provenance
remain unknown; no normal provider or successful clock transition added. See
[command-stream review](power-command-stream-review.md).