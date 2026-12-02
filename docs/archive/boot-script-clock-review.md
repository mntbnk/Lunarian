# Built-in boot script and clock request — 2026-11-15

The literal clock request now has real game-data provenance. The built-in
catalog at 08AB5E40 names program/boot.lzs. Its compressed payload begins at
08AB5E80 and occupies 459 bytes including the four-byte decoded-size header.
It decodes to a 1270-byte BULLETS version-one script with one record, three
variables, zero flag count and zero extra field. The initial record offset
is ten relative to the payload base (18), so the first command is at byte 28.
The second command at byte 34 is clock opcode 0x80, length eight, with a literal
333 argument. Those bytes are from the user's pinned ELF, not a synthetic
stream. Decoded data and command listings remain ignored private artifacts.

Static inspection identifies the following chain, without proving normal boot
execution of the whole chain:

- Object loader 08925FE0 allocates a 0x58-byte object, calls its derived
  constructor 089227FC and loads it through 08923418. The constructor installs
  the dispatcher table previously found at 08AF24EC.
- 08923418 forms a name using the .script/.lzs strings and calls 0892308C.
- 0892308C searches catalog names in 64-byte records, chooses a compressed
  payload, queries its decoded size, allocates output and calls the full
  decoder wrapper 088F8724. For the first entry, the payload is catalog plus
  count times 64. The first entry word is not added to this pointer: it agrees
  with the compressed extent (459), not a first-payload displacement.
- Context loader 089231B4 installs the header pointer, allocates eight-byte
  execution records and other arrays, and sets each record's active flag,
  zero status and initial offset from the header.
- Object updater 089262A0 walks the list rooted at 08AFF344 and invokes the
  command loop at 089262FC when its gates allow. Destruction/reload branches
  and actual normal-boot invocation remain unexecuted in this new probe.

An early exploratory calculation incorrectly treated that first entry word as
a displacement. Inspection of the loader's first-entry branch corrected it
before implementation. No speculative payload or failed test was accepted as
evidence. The resulting script's header, all command extents and exact
compressed consumption validate; inspection alone is still not execution.

Build-BootScriptProbe.ps1 adds a separate reproducible 12-routine native AOT
probe. A bounded host analysis tool decodes the reviewed flag/ring format,
rejects reads beyond the catalog extent, output overruns and references to
uninitialized ring bytes, checks the signature and walks command extents. The
game's own incremental decoder (088F8774 initialization and 088F87F8 stepping),
size reader and byte-fill routine independently reproduce every output byte.
This incremental decoder is an alternative game implementation of the format;
the full allocating decoder used by 0892308C is inspected but not executed by
this probe. No host allocator or guessed successful locks replace its services.

Four fresh executions use input budgets 5, 17, 64 and 459. They finish in 92,
27, 8 and 1 steps, respectively, all consuming 459 compressed bytes and
producing identical 1270-byte output. Every returned unit checks saved GPRs,
stack return and ancillary CPU bits. Decoder RAM writes are bounded to its
probe workspace, output and a reserved 0x80-byte stack window. This checks
write effects; it does not instrument every source read or prove safety for
arbitrary compressed inputs. The bounded independent decoder checks this
particular stream's references. No decoder imports have host handlers.

Each execution then uses that native decoded output unchanged. Probe-owned
context and record storage supply the original dispatcher table and header
offset, modeling allocation without claiming the actual constructor/allocator
path ran. The real command loop fetches the first wait command, follows its
original table entry to handler 08923904, reads the literal zero halfword,
advances the offset and yields normally. On a second loop invocation the
original clock handler forwards PLL/CPU/bus 333/333/166. Current CPU=222 is
still an explicit branch fixture, not a measured starting clock. The setter
captures and stops; the stopped CPU remains exact. No successful transition,
hardware clock mutation or elapsed-time change is supplied. The prior power
probe covers unknown/equal-CPU and synthetic request branches separately.

For the command prefix, all RAM outside the declared stack window is compared
exactly, including expected context, cursor, argument-index and record writes.
The stack window is allowed rather than compared word-for-word in this new
probe; older synthetic power cases retain their exact stack assertions. No
other commands beyond the clock request run, and the boot script's later
control flow is not inferred from its linear command listing.

First native build passed: local/reports/boot-script-native-first-run.log.
Stronger bounds and CPU checks passed in boot-script-native-final.log; final
four-budget results are in boot-script-native-chunks.log. The command listing,
generated translations and disassembly are under local/boot-script-probe.
The main build chain includes this probe. The normal 190-routine corpus is
unchanged; there is no full rebuild of it for these isolated additions.

The earlier 222/222/111 sound estimate cannot be adopted for this 333/333/166
request. It remains explicit opt-in and supports no 333 MHz scaling. A literal
request still does not prove a completed clock transition, its firmware-stepped
result, a wait duration, or a normal-game starting profile. Clock-service
validation, transition scheduling and broader sound scheduling remain missing.

The existing normal executable still stops at unavailable AVCODEC, expected
exit ten: boot-script-normal-baseline.log. CPU/RAM and held semaphore checks
remain intact. No title screen, rendered frame, gameplay, saves or in-game
audio is demonstrated. PSP service models remain host implementations; no CPU
interpreter/JIT fallback is used. Game command execution is itself native AOT.
No normal provider enabled, no game data tracked, nothing published.

Next: use this actual boot request when reviewing real clock-service semantics
and scheduling. Keep the 222 MHz estimate isolated. The immediate normal-boot
blocker is still genuine AVCODEC/module support; script tracing does not remove
that dependency or establish a title-screen timeline.
