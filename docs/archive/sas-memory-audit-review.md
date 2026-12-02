# Core-reference audit and probe-only AOT guard — 2026-11-15

Added a reproducible relocation audit for the fixed FFIV SAS object interval
08B08980–08B097A0 (end exclusive), plus a direct-memory guard for the isolated
recompiled init wrapper. Neither change enables a production layout/provider
or changes the normal 190-routine boot corpus.

Inspect-SasMemory.ps1 verifies the private ELF hash, validates relocation
loading and audits all 83940 relocation sites. It finds no relocated 32-bit
pointer words into the object and 21 encoded HI16/LO16 pairs constructing its
base. All 21 use addiu at offset zero and write argument register 4. No paired
reference points to an interior field. This supports an API-managed-core
investigation; it does not establish that all direct reads/writes are absent.

Review caught an important coverage issue before making that conclusion:
one high-half instruction can serve several later low-half relocations. The
expanded scanner retains those additional lows as unresolved candidates rather
than dropping them. There are 505 candidates whose low bits could fall inside
the object under the assumed high half. These are not 505 confirmed accesses:
the actual reaching register value is unknown. Known examples at 08A27870 and
08A27898 use the separate initialized flag at 08AF93F0, while reused lows at
08A27878/08A278D0/08A278F0 construct the core base for API arguments. Both kinds
remain visible in the raw audit instead of being silently classified safe.

The audit records pair metadata, register-name matching, candidate provenance,
operation and destination register. Register-name agreement is not reaching-
definition proof. It does not resolve computed/interprocedural aliases, all
overlapping memory accesses or paths without these relocation forms. Tests
exercise signed low reconstruction, cached aliases, object bounds, a synthetic
interior lw, mismatched register names, reused lows and unmatched identities.
The script checks the reviewed counts and regenerates private wrapper context
disassembly. Evidence: local/reports/sas-memory-inspection.log and ignored
local/sas-inspection/core-references.csv, core-api-contexts.txt.

The probe-only SasAotMemoryGuard checks all scalar 8/16/32-bit loads/stores,
canonical aliases and partial overlaps before delegating to the real memory
view. A forbidden direct access throws a diagnostic; no dummy read value or
partial write is supplied. HLE API memory operations remain separate. This
guard is not installed in the framework or normal game host.

Build-SasGameInitProbe.ps1 now instruments a private copy of the single known
generated entry, keeping the original translation as well. It redirects the
reviewed scalar memory calls through the guard and keeps the raw view for
runtime call chaining. The build rejects remaining direct GuestMemory use or
unreviewed view methods in that entry. This is deliberately scoped source
instrumentation, not a general claim that every generated memory path across
the framework is guarded. Generated code remains ignored and unpublished.

Guard tests pass for all six operations, four canonical aliases, partial
boundary overlaps and exact outside boundaries. Refusals preserve the whole
RAM image and do not assign a fabricated read result. The three actual FFIV
wrapper probe cases still pass. A fourth positive-control case deliberately
places its synthetic caller stack over the object: the actual recompiled
prologue traps before its first write and all RAM remains unchanged. This
proves the guard is connected to translated memory operations, rather than
only testing a disconnected helper. It does not promise arbitrary CPU rollback
after a diagnostic exception. Log: local/reports/sas-guarded-init-probe.log.

The first guard build stopped at its own strict path check: the generator used
direct rt.memory().aot_* calls, not just view calls. After inspecting them,
the instrumenter was extended to redirect exactly the six reviewed scalar
operations and reject other direct-memory paths. Initial evidence is retained
in sas-guarded-init-first-run.log. Strengthened audit/guard/AOT tests pass with
-Wall -Wextra and no warnings; no game-wrapper runtime test failed.

The normal executable remains at the expected AVCODEC capability refusal:
local/reports/sas-memory-native-baseline.log. No main-corpus rebuild was needed
for these isolated tools; future full reproductions include the audit and
guarded probe. Next: extend reviewed direct-access detection to the relevant
API wrappers/boot code, then assess a host-managed opaque core and its actual
defaults/control contract. Do not enable it from static matches alone. Layout,
module, source/timing/effect, playback and codec-service gaps remain. No
interpreter/JIT, in-game sound, frame, title screen, gameplay or saves are
claimed. Game files/generated code remain ignored; nothing is published.
