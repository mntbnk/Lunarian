# Coordinated source/envelope voices — 2026-11-15

SasPcmMixer now has an owned-envelope render path alongside its explicit-height
path. Each owned voice stores the source cursor, buffered VAG decoder, complete
SasEnvelope parameters/state and pending start delay together. Rendering stages
the entire voice array and output before commit. No PSP import/provider or
generated game code is changed. The corpus remains 190 routines.

Configure the source, configure its envelope, then start. Envelope setup on an
unconfigured source or midway through an active explicit-height voice refuses.
Existing owned parameters can be updated while playing without resetting
phase/history. Starting resets source/decoder/envelope. Pause freezes all three,
including a partially consumed start delay. Release changes envelope phase,
cancels pending start delay and continues the configured source until release
finishes or the source ends. Explicit stop clears the envelope immediately.
Restart after completion reinstates the configured source and envelope delay.

End-of-source and end-of-release now coordinate directly inside the per-sample
loop. A PCM extent, VAG extent or actual VAG stop marker ends the voice and
clears its envelope. An envelope reaching off stops even a looping source.
No other frames consume samples or advance an ended envelope. Pause still
permits control changes; key-off while paused changes phase without processing
time until resume. A release from zero ends through a real envelope step.

Backend source configuration recreates the voice, resetting envelope parameters
and gains as well as source state. An eventual PSP SetVoice adapter must preserve
whatever PSP control state its ABI requires; this backend operation must not be
mapped blindly to it. Source replacement while playing remains unsupported.
All active voices in a render must use the requested ownership mode. Mixed
explicit-height/owned voices refuse rather than partly advancing one mode.

Reference review of
[PPSSPP's mixer](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp)
shows source-dependent key-on delay and resampler prefetch/history. This backend
models unity-pitch source holds of 32 frames for PCM and 33 for VAG while stepping
the envelope, but does not implement the resampler's prefetch/interpolation.
It continues PCM samples during release as its declared backend operation;
PSP PCM key-off/source parity is not established. Neither delay nor release
tests here claim bit-exact PSP behavior. The direct Q30/Q12 mixing arithmetic
is unchanged; staged rounded envelope/gain quantization remains a parity gap.

`scripts/Test-SasVoices.ps1` passes with -Wall -Wextra and no warnings. Tests
check actual PCM output through modeled start delay and four-step release,
loop completion, finite PCM EOF, VAG extent/marker EOF, restart and canaries.
Pause tests compare the complete hidden decoder/envelope/source state before
and after rendering, and resume against an uninterrupted control. Key-off is
also exercised while paused and during start delay. Thirty-two PCM/VAG voices
with independent gains match one 128-frame render against two 64-frame renders,
including simultaneous release and full internal-state equality.

A corrupt third VAG block is encountered in voice 31 only after one successful
grain and a valid prefix of the next. Failure preserves the full RAM image and
complete mixer object, including envelope parameters and buffered predictor
history. Repair/retry equals an untouched control. A separate test advances
actual mixed voices for 2048 grains; the next envelope-domain failure occurs
after a valid prefix in the last voice. It also preserves full RAM/state, and
a valid live parameter repair matches an untouched control. Preflight failures
cover aliased output, ownership mismatch, invalid envelope updates, active
replacement, missing setup and unsupported wet sends. Raw dry/send plane gains
are checked with actual owned-envelope samples. Log: local/reports/sas-voices-check.log.

Existing explicit-height PCM, VAG and standalone envelope regressions pass:
local/reports/sas-voices-pcm-regression.log,
local/reports/sas-voices-vag-regression.log and
local/reports/sas-voices-envelope-regression.log. No compile/runtime test failed
in this step. A diagnostic PCM test message was updated to distinguish its
explicit-height cases from the new owned-envelope cases.

The unchanged native executable retains the expected AVCODEC capability refusal,
full CPU/RAM preservation, held semaphore and all three pending requests:
local/reports/sas-voices-native-baseline.log. No game-PC advancement is claimed.
The old full corpus chain was not rebuilt for these unlinked backend changes;
future Build-ModuleContractProbe.ps1 runs include Test-SasVoices.ps1.

Next: resolve sample-quantization/pitch/source timing and packed SimpleADSR,
then implement reviewed PSP controls/core-memory/error ABI. Noise, effects,
audio-device output and ATRAC service bindings/streaming are also unfinished.
No incomplete provider is registered to bypass module loading. Native AOT
game code still uses host PSP service models without interpreter/JIT fallback.
No in-game sound, frame, title screen, gameplay or saves are claimed. Assets
and generated game code stay ignored; nothing is published.
