# Opt-in unity VAG reference timing — 2026-11-15

Follow-up: [clock-request trace](power-clock-provenance-review.md) finds a
parameter-driven wrapper, not a constant startup clock. Matching CPU MHz can
skip clock setting without proving PLL/bus; the full timing profile stays an
explicit probe assumption.

Added a reference-derived estimate for the exclusive sound-event probe. It
requires an explicitly supplied PLL/CPU/bus profile of 222/222/111 MHz, modeled
44100 Hz output, supported grains, default effect state and adapter-owned
unity-pitch VAG voices. No clock profile or timing model is installed by default
in normal boot. Unknown/other clocks, resampling, non-VAG ownership, unsupported
effects and invalid settings return no estimate rather than guessed timing.

Research inspected both actual sources:

- [PSP timing benchmark, pinned b433eb4](https://github.com/hrydgard/pspautotests/blob/b433eb4c1b300ce440bd27739bd5852935fdeb75/tests/audio/timing/sastiming.c)
  measures min/average render time after warmup, varying grain, voice type/count,
  pitch, effects and output mode at two clock profiles. It is a benchmark, not
  a pass/fail expected-results test. No measured-results table was obtained or
  run locally, and none is treated as a numerical oracle.
- [PPSSPP estimator, pinned 36fbf29](https://github.com/hrydgard/ppsspp/blob/36fbf2936471fbf779e70bd019f49876cb3e5344/Core/HW/SasAudio.cpp)
  documents a PSP-measurement-based fit at 222 MHz and estimates cost from grain
  and unpaused playing voices. We restrict the unity-VAG/default-effects case.
  This is behavioral/numerical reference evidence, not our hardware calibration.

No reference implementation code was copied. Initial web retrievals of the
benchmark paths failed; the GitHub connector successfully retrieved the actual
directory/source and file history. Pinning avoids relying on future changes.

For n unpaused playing VAG voices and grain g, the stated model is:

    floor(110 + g * (0.49 + 0.5125 * n)) microseconds

Implemented with exact integer rational arithmetic and one final truncation.
This does not promise bit-for-bit agreement with an emulator's intermediate
floating-point rounding, nor cycle-accurate PSP duration. A whole grain is
estimated from the state at submission; voices ending within it do not reduce
that estimate. Paused/ended voices add no voice cost; muted/zero-height voices
and release tails still count while playing. Raw/stereo mode uses the same
reference work estimate. Clock scaling and shared Media Engine queue latency
remain unsupported. Audio-buffer duration is not used as service latency.

The --timing222 outer probe explicitly supplies that clock tuple and opts into
this model. It does not establish FFIV's actual clock configuration. For one
active voice and grain 64, the model gives 174us; both actual outer render/mix
callers now use that deadline in the tested wait/expiry/resume path. The old
400us fixture mode and direct completion mode still run separately.

The idle adapter can now capture an optional latency-policy identity. A changed,
missing or removed identity refuses pending completion/cancellation. The timing
mode identifies its clock tuple: unknown or 333/333/166 MHz while pending blocks
completion without CPU/core/RAM/time changes. Restoring the diagnostic profile
allows retry. It does not implement clock changes during active PSP work; such
ownership/policy changes must be resolved before driver destruction, as with
other unsupported exclusive-wait mutations.

Tests validate the stated model, not hardware accuracy:

- Eight explicit anchors cover grains 64/512/2048 and 0/1/8/32 voices, including
  8757us for 32 voices at grain 512. All 0..32 voice counts are monotonic.
- Unknown/wrong clock tuples, invalid grain/rate/mode, unsupported ownership,
  non-unity pitch and effects refuse. Pause/release/mute/end state determines
  cost as specified; raw mode remains supported by this estimate.
- The actual outer AOT probe retains exact lock/stack/output/height checks with
  a modeled worker created/started through PSP service imports. Unknown and
  changed clocks preserve the pending job. Unit tests also prevent removing
  the policy-identity hook to bypass the guard.

First run's three AOT modes passed, but the new standalone timing test failed
compilation due to a missing aggregate-initializer brace. Fixed the test;
failure retained in local/reports/sas-vag-timing-first-run.log. Strengthened
final outer/timing/idle/mutex tests pass without warnings in
sas-vag-timing-probe.log. No failing check was suppressed. Existing full build
chain runs the three modes and new test; no old corpus rebuild for isolated work.

The existing native executable baseline still refuses unavailable AVCODEC
(expected exit 10), preserving CPU/RAM, requests and held semaphore:
sas-vag-timing-native.log. Main corpus remains 190 routines, no normal sound
adapter/module provider enabled. No title screen/frame/in-game audio or Windows
output. Native AOT game code with host PSP service models; no interpreter/JIT
fallback. Assets/generated game code remain ignored; nothing published.

Next: establish real game clock provenance and supported event/Media Engine
ordering before expanding scheduling. This opt-in estimate is not sufficient
to enable normal-game SAS, nor does it supply missing AVCODEC/module support.

Follow-up (2026-11-15): actual built-in boot script data now yields a literal
333/333/166 clock request through the native AOT decoder and command loop in
an isolated probe. Current CPU and allocation context remain fixtures; the
transition is captured, never completed. The 222 MHz sound estimate remains
opt-in and does not cover this request. See [boot-script review](boot-script-clock-review.md).