# Initialized manager context — 2026-11-15

Review corrected an overly broad limitation in the previous audio notes. The
five-unit audio probe cannot complete the manager constructor by itself, but
the canonical boot corpus already executes initializer 0892C2F8, constructor
0892BF90, the game's allocator, mutex constructors, all 32 slot constructors
and the volume setters. scripts/sound-checks.hpp verifies 37 distinct owned
allocations, published globals, host/guest mutex agreement and slot contents.
Missing-in-probe lock 089319DC is not a normal boot blocker.

scripts/Build-AtracManagerContextProbe.ps1 first runs the existing isolated
audio suites. It then builds a dedicated exporter from the existing generated
190-routine boot corpus, with FF4_EXPORT_SOUND_CONTEXT enabled, and runs
--thread-args. After the existing complete heap and sound-object checks, the
exporter writes RAM to ignored local/atrac-manager-context/ram.bin and exits.
It exports no CPU continuation or scheduler/lock ownership state. The normal
host build does not enable this macro and does not export RAM.

The refill probe optionally loads this private snapshot before setting up its
isolated worker and audio source. It validates the complete game heap partition
(101 blocks, 57872 used bytes), confirms the published manager is a live
0x8BF0-byte allocation and checks its actual 512/2048 configuration. In this
mode it does not replace the global pointer or write configuration fields.
The real native getter and refill loop therefore read the actual initialized
manager object, rather than a two-word fixture.

Every fixture range for source, work buffer, ring, source object and name must
avoid live heap allocations. These fixtures use otherwise unused heap storage;
no allocation or normal boot continuation runs after those writes. This is
not a restored running game: host thread/lock registries are not reconstructed
from RAM, and normal source loading, surrounding outer processing, shared-ME
scheduling and real decode latency remain unintegrated. The exclusive worker
and 400us decode wait are still explicit test fixtures.

Both ring indices and two 512-frame calls on each of four real private sources
retain the existing exact full-RAM, partial refill, byte-stream, CPU, leftover,
event and elapsed-time checks. This connects one previously synthetic input
to actual native boot initialization; it does not establish in-game audio.

Reproduce after generating the boot corpus with Build-DevResumeProbe.ps1:
`./scripts/Build-AtracManagerContextProbe.ps1`.
The main module-contract build now invokes this suite instead of invoking
Build-AtracCallerProbe.ps1 directly (the new suite includes it).

Next: trace normal ATRAC source creation/SetData and the outer caller's real
source registry/control path. AVCODEC capability/timing, normal multi-thread
audio, PSP hardware/codec parity and Windows output still need implementation.
No interpreter/JIT fallback or fake successful service has been introduced.

Validation: local/reports/atrac-manager-context-first.log passes the prior
caller suites, the real boot capture and 16 calls using the initialized manager
(four samples, two ring indices, two calls). Compilation reported 79 warnings
in existing boot-harness/service/generated code: seven omitted aggregate member
initializers, 68 unused parameters, two unused labels, one unused variable and
one misleadingly indented semaphore-name parsing line. That line's push occurs
only after the null-character break; no behavioral defect was observed. These
warnings were not suppressed or treated as test successes.

A private snapshot with the actual manager's frame field changed to 513 is
refused with `Initialized manager defaults differ from prefix` (exit one),
rather than silently rewritten: atrac-manager-context-rejection.log. The normal
module-contract executable still reaches expected exit ten at unavailable
AVCODEC with full CPU/RAM and semaphore preserved:
atrac-manager-context-native-baseline.log. No title/frame, gameplay, saves or
normal audio output. The unchanged full build chain was not rerun; the new
exporter was compiled against the existing generated corpus, and the new
standalone suite was run. Main corpus remains 190 routines. All captured RAM,
audio, generated game code and executables remain ignored; nothing published.
