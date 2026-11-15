# Guarded VAG release restart — 2026-11-15

A service-managed VAG voice can now accept key-on while its release envelope
is still playing. The guarded probe executes FFIV's actual key-on wrapper and
real handler. This removes one explicit refusal from the previous checkpoint;
normal boot remains unchanged and no provider is enabled.

Behavior evidence: [PPSSPP's key API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
checks pause/key state rather than playing alone. Its
[VAG key-on implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp)
restarts decoding and the envelope. This supports permitting a released voice
to restart before its tail ends. It is reference-based modeling, not a new
hardware capture or a claim of complete PSP timing/resampler parity. No
reference code was copied.

The new backend operation is deliberately limited to configured, playing,
unpaused VAG voices with an owned envelope in release. It stages the voice,
resets decoder history/buffer/loop position, envelope height/delay and cursor,
then commits. Source, gains, envelope parameters and other voices stay intact.
Ordinary start still refuses an already-playing voice. The adapter keeps its
ownership, pause and duplicate-key checks before choosing this transition.

Validation:

- Backend tests restart before the first sample and after partial release at
  different loop positions. Predictor-dependent data builds decoder history.
  Complete hidden state equals a fresh start; 128 rendered frames and the
  subsequent state match an independent fresh-start control.
- Invalid index, unconfigured/stopped/manual-envelope/PCM voices, a keyed
  voice and a paused release refuse without changing full mixer state or RAM.
- The guarded actual wrapper restarts both immediately after key-off and
  midway through a slow release. Full mixer state returns to fresh-start
  state, startup silence repeats, and real PCM resumes. Paused release and
  duplicate key-on still return 0x80420016 without host-state mutation.
- Existing source, pause, EOF, release-fade, malformed-content rollback and
  46 wrapper scenarios remain passing. Default-policy adapter and original
  guarded missing-layout tests also pass.

Logs: local/reports/sas-release-restart-voices.log,
sas-release-restart-probe.log, sas-release-restart-adapter.log,
sas-release-restart-gated.log. Runs passed without compiler warnings; no failed
behavior was hidden. Recompiled game code stays native AOT; PSP sound services
use host models, without an interpreter/JIT fallback.

Normal baseline still reaches the unavailable AVCODEC gate (expected exit 10)
with CPU/RAM, pending requests and the held semaphore preserved:
local/reports/sas-release-restart-native.log. Main corpus remains 190 routines.
Render tests still call the backend directly with synthetic encoded data.
No PSP render/timing binding, Windows audio output, in-game sound, frame or
title screen is claimed. Game files/generated code remain ignored; nothing
published. No full old corpus rebuild for this unlinked sound experiment;
the existing reproducible build chain includes all changed probes.

Next: active-source replacement and PCM lifecycle still need careful review.
Rendering requires explicit service timing/output and effect limitations;
genuine codec/module providers and wider guarded coverage remain prerequisites
for normal-game integration.
