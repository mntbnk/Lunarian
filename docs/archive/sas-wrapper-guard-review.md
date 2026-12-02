# Guarded sound-wrapper cluster — 2026-11-15

Expanded isolated AOT coverage from the init wrapper to the contiguous
08A2775C–08A27E5C wrapper range. The 0x700-byte range is compiled as one code
unit with 18 tested entry points, not added to the normal boot corpus. The
original ELF hash is checked; all generated code stays under ignored local/.

The shared SasAotGuard.ps1 instrumenter now serves both probes. It redirects
the reviewed scalar memory operations through the existing opaque-core guard,
retains the raw view for runtime call chaining and refuses other direct
GuestMemory/view paths. Tests cover the valid transformation and seven
unknown/duplicate/no-memory forms; refusal preserves the previous output.
This is scoped instrumentation of reviewed units, not full-application memory
protection. The normal framework and 190-routine boot build remain unchanged.

Build-SasWrapperProbe.ps1 passes 46 scenarios covering render, input mixing,
init, key-on/off, pause/end/height queries, volume, pitch, VAG, noise, packed
ADSR, four effect wrappers and the initialized-flag clear entry. Controlled
inputs exercise enabled/disabled flag paths, zero/null/misaligned arguments,
and effect mode-zero forwarding versus mode-one guard returns. The actual
translated code, not a host restatement, performs those argument/guard paths.

All service callbacks except one query fixture stop at the boundary without
providing a success result or DSP output. Four effect wrappers need output
mode to choose a branch: an explicitly synthetic fixture returns mode 0 or 1,
changes only v0 and never writes memory. It is called eight times. These
responses and the manually seeded initialized flag are test preconditions,
not evidence of real initialization, working effects or a ready module. No
capture/query fixture is registered in the normal game host.

Runtime coverage reaches 21 of the 24 statically observed direct service call
sites. Three calls in the post-success init loop remain outside this result:
08A278C0 (pitch), 08A278E0 (SimpleADSR) and 08A27908 (volume). We do not supply
fake init success to reach them. The private covered-calls.csv records actual
observed call sites/NIDs; the probe checks them against the reviewed set.

Each scenario checks actual forwarded arguments, including the extra register
arguments for volume, and full guest RAM against exactly its real stack-save
slots and, for clear, the one initialized-flag word. The core is filled with
poisoned test bytes before execution; no tested path reads/writes those bytes.
HI/LO, FPU/VFPU bits/controls are preserved. At a stopped service boundary the
entire captured CPU is unchanged afterward. Guard-return paths restore the
saved registers, stack and return address through actual game epilogues.

One case deliberately passes the core address as an output argument, proving
address construction/passing is distinct from a direct memory dereference.
No service writes to that output. A separate positive control places the test
stack over the object; the actual translated prologue traps before a write or
service call, preserving all RAM. These are instrumentation checks, not PSP
support for overlapping buffers or arbitrary CPU rollback.

All builds and checks pass with -Wall -Wextra and no warnings. No unexpected
compilation/runtime failure occurred. Evidence: local/reports/sas-wrapper-probe.log.
The refactored original guarded init probe also passes unchanged cases and its
positive control: local/reports/sas-wrapper-init-regression.log. Shared-guard
transformation tests use only synthetic text under local/, not game source.

The normal binary still refuses AVCODEC with full CPU/RAM, requests and held
semaphore preserved: local/reports/sas-wrapper-native-baseline.log. No full
old corpus rebuild was needed for isolated probes; future full reproductions
include the wider wrapper test. No boot/title-screen progress is claimed.

This strengthens the case for an API-managed opaque core on the tested paths,
but does not cover all returns after service processing, indirect aliases or
unprotected caller/boot code. Next: broaden reviewed access protection and
establish host core defaults/control ownership before changing the layout
gate. Genuine codec/module services, pitch/source timing, effects and playback
remain unfinished. No provider is enabled, no interpreter/JIT fallback is
introduced, and no in-game sound, frame, title screen, gameplay or saves are
claimed. Assets/generated game code stay ignored; nothing is published.
