# Clock command-stream loop — 2026-11-15

The isolated power probe now executes the actual command-processing loop at
08922CBC, its unaligned little-endian word reader at 08922C84, and the real
end-command handler at 08923934. Together with the previous four units, seven
game routines are compiled ahead of time for this probe. The normal executable
still has its previous 190-routine corpus; this adds no normal boot provider.

The loop reads a record count from header +8, locates payload at header +0x10
plus twice that count, and processes eight-byte records supplied by context
+0x28. Each record has a status word, active flags and a payload offset. For
the tested path it fetches a word, stores it at context +0x40, clears argument
index +0x44 and dispatches through the object's table. The actual relocated
word 08AF2500 points to dispatcher 089228A4; its preceding adjustment is zero.
The loop's indirect call is at 08922D94. The dispatcher then follows the
previously verified clock record at 08A30E58 to argument caller 0880F838.
No dispatch target or game table is replaced by a host callback.

The fixture explicitly seeds an object table pointer, header and record array.
Its single active record contains three words: clock command 0x00000880,
requested MHz, end command 0x00000402. These are synthetic data, not bytes
identified in a normal game script. The eight-byte clock command advances the
record offset by eight after a successful return; the loop then fetches the
end command. Its original leaf handler returns four, causing the real loop to
clear the active flag and move beyond the record. The end-handler pointer is
read from the original relocated table at 08A6EE24. Early stops leave that end
command unexecuted and preserve record offset and flags.

Build-PowerClockProbe.ps1 reproduces the dispatcher stored-pointer/R32 map,
the sole direct loop caller at 089262FC and the previous pointer/direct-call
audits. Disassembly and all generated code remain in ignored local storage.
Exploratory load-pattern scanning only suggested the indirect call site;
inspection and execution of the actual path establish the tested route.
Other records, command groups, status/flag paths and real script loading are
not covered by this seven-case stream mode.

All four modes pass seven cases each: direct argument entry, dispatcher 0x80,
masked dispatcher 0x180 and stream loop. The CPU getter remains an explicit
fixture; setter requests capture and stop, without success, clock changes or
transition delays. Full RAM is compared against cursor/index/command fields,
record updates and exact saved stack words. Stopped CPU, ancillary register
bits, return value and restored callee-saved registers/frame pointer are
checked. The returning stream cases execute the original nested epilogues
and end handler. Equal CPU MHz still does not establish PLL or bus state.

First integration failed because the existing memory instrumentation rejected
a memoryless leaf. Reviewed the actual two instructions (jr ra; ori v0,zero,4)
and added an explicit AllowMemoryless switch for that unit only. The default
continues to reject memoryless units; opt-in still rejects unknown memory
paths and duplicate signatures. Test-SasGuardInstrumentation.ps1 verifies
those properties and output preservation on refusal. Failure is retained in
local/reports/power-stream-probe.log; passing build and 28-case results are in
power-stream-final.log. The earlier interrupted/incomplete run is retained as
power-stream-first-run.log. No failing test was bypassed.

The existing native executable was rerun, without rebuilding the unchanged
normal corpus: power-stream-native.log, expected exit 10. It still stops at
unavailable AVCODEC module 0x300, preserving CPU/RAM and the held semaphore
(242 acquires, 241 signals). No title screen, frame, gameplay, saves or in-game
audio is demonstrated. No normal sound/clock provider was enabled. Existing
host PSP service models remain; no CPU interpreter or JIT fallback is used.
Executing the game's command language in native AOT code is part of the
game's own mechanism, not a CPU execution fallback.

Next: inspect the loop caller at 089262FC and object/header initialization to
find actual command bytes and context. Genuine clock stepping/waits, shared
sound scheduling and AVCODEC/module services remain unresolved. The 222 MHz
sound-timing estimate remains opt-in, with no claim of normal clock provenance.
Private inputs, assets and generated code stay ignored; nothing published.

Follow-up (2026-11-15): actual built-in boot script data now yields a literal
333/333/166 clock request through the native AOT decoder and command loop in
an isolated probe. Current CPU and allocation context remain fixtures; the
transition is captured, never completed. The 222 MHz sound estimate remains
opt-in and does not cover this request. See [boot-script review](boot-script-clock-review.md).