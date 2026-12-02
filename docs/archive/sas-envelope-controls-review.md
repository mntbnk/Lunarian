# Packed and masked envelope controls — 2026-11-15

Added original backend operations for packed SimpleADSR translation, masked
rate/mode updates and sustain-level updates, with mixer forwarding methods.
They update existing envelope parameters without resetting phase, height,
source position or buffered VAG history. No PSP import/provider, native service
binding or generated game routine changes; the corpus remains 190 routines.

References inspected: [PSPSDK's SAS interface](https://pspdev.github.io/pspsdk/group__SAS.html),
[PPSSPP's envelope translation](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp),
[its control validation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
and the pinned VCS profile. No reference implementation is copied or linked.
Tests establish the stated format/control behavior, not complete PSP hardware
parity or a finished error/argument ABI.

Masked rates/modes use the four low mask bits to select attack, decay, sustain
and release. Higher mask bits and unselected arguments are ignored. Selected
rates must fit the existing nonnegative rate domain. Selected modes ignore
their top bit before the existing stage/mode checks. Updates prepare and
validate a complete parameter copy before committing, so a late bad release
cannot partly change attack. A zero effective mask preserves an already
configured envelope. Masked operations deliberately require initial parameters;
they do not invent the PSP's startup defaults. Packed setup can instead supply
a complete initial parameter set. The bounded sustain-level operation retains
the backend's [0,0x40000000] subset, without claiming exact PSP SetSL validation.

Packed words use their low 16 bits and reject bit 13 in the second word.
Translation extracts attack mode/rate, exponential decay, sustain mode/rate,
release mode/rate and sustain level. Rate code 127 means zero; very small
nonzero encoded rates floor to one. Release has explicit linear 29/30/31 and
exponential 0/31 cases. Sustain levels cover 1/16 through full maximum. Packed
updates validate before commit and preserve live envelope/source state.
The existing source/ownership rules still apply: a complete packed envelope
cannot be attached midway through an active explicit-height voice.

`scripts/Test-SasEnvelopeControls.ps1` passes with -Wall -Wextra and no warnings.
Four hand-calculated full packed vectors and rate/release edge vectors check
actual values, including ignored upper words. Tests cover all sustain levels,
decay codes and sustain modes. Every 16-bit first-word value is exercised with
a fixed second word; every 16-bit second-word value is exercised with a fixed
first word, including full-state preservation for reserved-bit refusals. This
does not claim testing all 2^32 possible low-word pairs.

All 16 masks check selected and unselected parameters, mode sign-bit handling,
ignored invalid unselected arguments and preserved live status. Additional
tests cover late-invalid rate/mode refusal, reserved packed controls, bounded
sustain and unconfigured control refusal. A masked release change produces
the expected nonzero PCM samples and actual completion. A packed update on
playing VAG matches an equivalent explicit-parameter control in output and
complete hidden state. Failed live controls preserve all mixer state and RAM.
Evidence: local/reports/sas-envelope-controls-check.log.

PCM, VAG, standalone envelope, coordinated-voice and quantization regressions
all pass: local/reports/sas-controls-*-regression.log. No compile/runtime test
failed during this step. The unchanged native executable retains its AVCODEC
capability refusal with full CPU/RAM preserved, held semaphore and all three
requests pending: local/reports/sas-controls-native-baseline.log. No game-PC
advancement is claimed. The old full corpus chain was not rebuilt for this
unlinked backend addition; future Build-ModuleContractProbe.ps1 runs include
the new envelope-control tests.

Next: PSP core/control adapter with reviewed instance identity, memory layout,
argument/error ABI, pause/end bitmasks and state-preserving source changes.
Backend operations must not be mapped blindly to PSP calls. In particular the
current backend permits key-off while paused, unlike the inspected reference's
control validation; this must be handled in the service layer. Source timing,
pitch, noise/effects, playback and ATRAC PSP bindings/streaming remain unfinished.
No incomplete module provider is enabled. Native AOT execution still uses host
PSP service models without interpreter/JIT fallback. No in-game audio, frame,
title screen, gameplay or saves are claimed. Assets and generated game code
stay ignored; nothing is published.
