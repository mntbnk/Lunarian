# Gated SAS core adapter foundation — 2026-11-15

Added an isolated SasCoreServices adapter for initialization validation and six
state queries: grain, output mode, end flags, pause flags, single height and
all heights. It is exercised through real Runtime import dispatch in tests,
but is not bound into the game host. No utility-module provider is registered.
The native game and 190-routine corpus remain unchanged.

Research found a concrete reason not to copy VCS initialization. The pinned
profile clears 64 bytes, whereas the
[PSPSDK core type](https://pspdev.github.io/pspsdk/pspsascore_8h_source.html)
occupies 3616 bytes. The autotest's
[reverse-engineered header](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/sascore.h)
describes mirrored voices, flags and Media Engine context pointers, with some
fields explicitly uncertain. Clearing an arbitrary prefix or inventing those
pointers would not establish guest-state initialization. No layout bytes or
driver addresses are guessed here.

Initialization validates aligned main-RAM storage for the complete object,
voice count, grain, output mode and sample rate. Known invalid-parameter results
are checked against the
[PSP initialization tests](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/sascore.expected).
A valid request stops explicitly at `SAS core guest layout unavailable` until
a real layout implementation can prepare the guest representation. None exists
in production yet. A synthetic test builder supplies patterned bytes solely
to exercise commit/query mechanics; it is never installed in the game. Those
fixture successes are not claims of working PSP initialization or defaults.

Preparation builds a full private image and allocates replacement host state
before writing guest memory. Failure, including standard or unknown builder
exceptions, preserves complete CPU/RAM and existing core/mixer state. A success
commits exactly the prepared 3616 bytes and staged core together. Same-address
reinitialization replaces the core only after successful preparation. Cached/
uncached main-RAM aliases identify the same core. Separate non-overlapping
cores have independent settings/mixers; a four-core capacity and overlap cases
stop explicitly as backend limits rather than invented PSP error codes.

Query results derive from actual mixer state, including voice 31; they do not
return unconditional zero/end constants. Raw negative envelope overshoot is
preserved in query values while mixing still clips inaudible height. Bulk height
output stages all 32 little-endian values, checks the whole 128-byte range and
refuses aliases overlapping any core before writing. Caller CPU changes only
v0 on completed calls, including modeled argument errors. Capability refusals
leave the entire CPU unchanged, including NaN floating/VFPU bits and controls.
The runtime captures shared service state so temporary facade destruction does
not leave dangling callbacks. Rebinding one state is refused.

Test-SasCoreServices.ps1 passes with -Wall -Wextra and no warnings. Tests cover
known initialization errors, missing layout, successful synthetic preparation,
exact full-RAM write extents/canaries, derived queries from real PCM/envelope
state, signed overshoot, checked bulk output, identity aliases, independent
cores, failed reinitialization/retry, capacity, overlaps, callback lifetime and
the explicitly missing render import. All query/error paths preserve host core
state. Evidence: local/reports/sas-core-services-check.log.

The initial test compilation failed because one auto declaration combined
different types. Fixed the declaration. The test also pulled unrelated thread
aggregate warnings through a large helper include; replaced that dependency
with direct bitwise field comparison of the complete CPU state. Initial output
is retained in local/reports/sas-core-services-first-run.log. Strengthened
behavior tests pass; no runtime test failed.

The unchanged native executable still refuses AVCODEC with full CPU/RAM,
pending requests and held semaphore preserved:
local/reports/sas-core-services-native-baseline.log. Existing audio components
were unchanged; the old full corpus chain was not rebuilt. Future full
Build-ModuleContractProbe.ps1 runs include the new adapter tests.

Limits: no production core layout/default implementation, PSP source/control
bindings, render scheduling or ready module provider. The adapter's pointer,
identity and bounds checks are an explicit supported subset, not complete PSP
validation-order parity. A 32-frame-aligned grain outside the supported
64-frame subset stops as unavailable rather than returning a guessed error.
The inspected [PPSSPP API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
and SDK disagree there. Resolve guest layout/defaults and actual FFIV argument/
memory use before enabling initialization. Pitch/source timing, effects,
playback and ATRAC APIs also remain. No interpreter/JIT fallback, in-game sound,
frame, title screen, gameplay or saves are claimed. Private assets/generated
game code stay ignored; nothing is published.
