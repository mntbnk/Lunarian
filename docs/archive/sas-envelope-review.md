# Explicit sound-envelope backend — 2026-11-15

Added an original SasEnvelope numerical/state backend. It registers no PSP
imports/provider and changes no generated game function. The mixer still takes
explicit heights; automatic envelope/source ownership and PSP control bindings
remain future work. No game sound or full SAS compatibility is claimed.

References: the pinned VCS profile,
[PPSSPP's implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp),
the PSP autotest's [curve setup](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/adsrcurve.cpp)
and [height checkpoints](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/adsrcurve.expected).
No reference source is copied/linked. VCS's fallback ramps remain excluded.
Configure all validated modes/rates/level before starting; there are no
implicit voice parameters or unconfigured-success path.

Six curves: linear increase/decrease, bent increase, exponential
increase/decrease and direct height. Attack accepts increasing modes;
decay/release decreasing/direct modes; sustain all six. Rates are at most
0x7fffffff and sustain level at most 0x40000000. Zero linear rates stay still;
exponential-increase rate zero retains the nonzero offset seen in the tests.
Direct nonzero release holds its level without inventing completion. Valid
runtime updates preserve phase/history; invalid updates preserve all state.

The model delays attack for 32 steps, reproducing selected grain-height
checkpoints. This does not prove every hardware sample: PPSSPP describes its
own internal key-on substates as approximate. Source prefetch/interpolation
timing is not implemented here. Attack caps at maximum and enters decay.
Decay enters sustain strictly below its threshold, preserving overshoot.
Raw signed height can be negative or exceed audible maximum; emitted Q30
heights clip to [0,0x40000000]. Depleted sustain enters release; depleted
release enters off. Key-off preserves height and cancels pending start delay.
Explicit source end clears state. Active key-on and inactive key-off refuse
as backend operations, without claiming a complete PSP error ABI.

64-bit arithmetic decomposes exponential multiplication into whole/fractional
terms to avoid overflowing an intermediate product. Raw height has an explicit
+/-2^48 domain bound, not a PSP wrap rule. Steps and batches of 1–2048 frames
commit only after success. Batches emit current height before advancing.
The future voice controller must coordinate pause, EOF and rendering commit.

Test-SasEnvelope.ps1 passes with -Wall -Wextra and no warnings. Checks include
published attack/threshold checkpoints and
[key-on](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/keyon.expected)/
[key-off](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/keyoff.expected)
height checkpoints using their 128-frame setup. Independent checks cover all
six modes, strict decay equality/crossing, negative overshoot, zero rates,
direct holds, live updates, delay cancellation, source end, release completion,
split grains, invalid controls, clipping, state exceeding signed 32 bits and
late-batch domain rollback. Nonzero PCM receives calculated envelope gains
through the existing mixer; this demonstrates caller staging/commit, not
production voice integration or PSP sample-quantization parity.

The first run failed a bent-transition assertion: its test advanced one
64-frame grain too far. Corrected the grain count, retaining the reference
height and implementation. Also fixed three test formatting warnings.
Original evidence: local/reports/sas-envelope-first-run.log. Final strengthened
pass: local/reports/sas-envelope-check.log.

The unchanged native executable still refuses AVCODEC with full CPU/RAM
preserved and all requests pending: local/reports/sas-envelope-native-baseline.log.
The corpus remains 190 routines, with no game-PC advancement. The old full
corpus chain was not rebuilt for this unlinked component; future full
Build-ModuleContractProbe.ps1 runs include the new tests.

Next: transactional voice integration, packed SimpleADSR and PSP masked
controls/error ABI, core-memory layout and source/pitch timing. Review also
found a quantization gap: PPSSPP uses rounded envelope/gain stages; the current
mixer uses its stated direct Q30/Q12 product. Resolve that before claiming a
compatible SAS render service. Noise, effects, playback and ATRAC PSP bindings/
streaming remain incomplete. No provider is enabled to bypass module loading.

PSP services remain host models around native AOT game code; no interpreter/
JIT fallback is introduced. No in-game audio, frame, title screen, gameplay or
saves are claimed. Assets/generated game code stay ignored; nothing published.
