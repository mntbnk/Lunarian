# Guarded VAG source and key lifecycle — 2026-11-15

Follow-ups: [release restart](sas-release-restart-review.md) supports key-on
during an unfinished VAG release, and [identical source setup](sas-source-identity-review.md)
preserves playback without reset. Their refusals below describe this earlier
checkpoint. Changed active sources and normal-boot/render gaps remain.

Later follow-up: [established VAG replacement](sas-active-source-review.md)
handles changed active sources after startup. Startup handover remains blocked.

Correction: [key-state review](sas-key-state-review.md) replaces the original
envelope-phase inference below with explicit held-key state. Automatic release
does not imply that the game requested key-off.

Four additional host services now handle bounded raw VAG registration, key-on,
key-off and pause masks. The isolated guarded AOT probe calls FFIV's actual
source/key wrappers and generated pause import. Core bytes stay poisoned and
untouched. Normal boot does not install this adapter or enable a module provider.

The [PSP test header](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/sascore.h)
and [PPSSPP API implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
inform voice, size, loop and state validation. Pause takes a voice bitmask and
treats nonzero values as true. Key-off begins release; a separate key state is
needed conceptually because release may continue playing. The
[voice implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp)
distinguishes key state, pause and playing, and clears key state at completion.
These references are behavior evidence, not new PSP hardware captures. No
reference implementation code was copied.

The bounded model derives keyed state from playing and envelope phase for
adapter-owned VAG voices. It stages the complete core before changing anything.
Registration applies previously stored gains/envelope and preserves pause;
it does not auto-start. Key-on restarts the decoder and envelope. Key-off uses
the actual release envelope. Pause preserves decoder cursor and envelope time.
An ownership marker prevents synthetic/manual backend sources from silently
becoming service-managed voices.

Explicit unsupported domains remain:

- Active-source replacement, even identical parameters, stops unchanged.
- Retrigger during an unfinished release stops unchanged. The backend cannot
  perform the required restart transition yet.
- Negative aligned lengths, unaligned or out-of-main-RAM sources stop without
  adopting an emulator's compatibility workaround or inventing PSP errors.
- Sources overlapping any known opaque core, including aliases and partial
  overlap, stop before backend reads can bypass the AOT memory guard.
- PCM registration, noise, effects, pitch resampling and PSP render/timing/output
  remain unimplemented. Calling the game's render wrapper still reaches a
  missing import. This commit does not output sound to Windows.

Source registration checks the buffer, not every encoded block. Unsupported
encoded predictors/flags remain decoder failures, not successful EOF. Existing
decoder limits and unity-pitch startup approximations still apply.

Build-SasHostCoreProbe.ps1 now also builds/runs probe-sas-playback.cpp against the
same reviewed guarded generated unit. Synthetic encoded bytes are test data;
source/key/pause calls use real handlers, with no source/key result fixtures.
Rendering is deliberately a direct backend call, not a PSP render service.
The playback probe calls the real init import and then explicitly seeds the
wrapper's initialized flag; the preceding host-core probe separately checks
the actual init wrapper's flag store. This is not a continuous game boot.
The tests prove:

- Stored controls are applied before playback; paused source setup remains
  paused. Bit 31, zero masks and nonboolean pause values work.
- Actual source and key-on wrappers produce decoded PCM after the modeled
  33-frame VAG hold. Key-off yields samples 16384, 8192, 0 with the selected
  release rate, then ends. Pause freezes full decoder/envelope state.
- Duplicate key-on, paused keys, duplicate/off-state key-off, invalid voices,
  sizes, loops and cores preserve the complete host state and RAM.
- Unsupported source domains, aliases overlapping core storage, active
  replacement and release retrigger preserve state/RAM; direct refusal paths
  preserve general registers. Successful direct calls change only v0 among
  general registers; ancillary CPU bit patterns and exact wrapper stack writes
  are checked separately.
- Nonlooping EOF, alias source registration and restart work. An unsupported
  encoded predictor leaves the full mixer/core state and output RAM unchanged
  when decoding fails, including other voices staged earlier in that render.

First run passed behavior with two test formatting warnings. Fixed those and
strengthened alias, encoded-content rollback and CPU-pattern checks. Final
probe passes without warnings: local/reports/sas-playback-probe.log. Initial
evidence remains in sas-playback-first-run.log. Default-policy adapter tests
and the original guarded missing-layout probe pass in
sas-playback-adapter-regression.log and sas-playback-gated-regression.log.

Normal native baseline still returns the expected gate exit 10 at unavailable
AVCODEC with full CPU/RAM, pending requests and the held semaphore preserved:
local/reports/sas-playback-native-baseline.log. Main corpus remains 190 routines.
This is isolated sound-service progress, not title-screen progress. Game code
is native AOT; PSP services are host models with no interpreter/JIT fallback.
No in-game audio, rendered frame, gameplay or saves are claimed. Private assets
and generated code remain ignored. Nothing published.

Next: review release retrigger/source replacement semantics and PCM lifecycle,
then bind rendering only with explicit timing/output and effect limitations.
Broader guarded coverage and genuine module/codec support remain prerequisites
for normal-game integration.
