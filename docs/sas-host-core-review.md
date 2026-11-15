# Guarded host-owned sound core — 2026-11-15

Follow-up: [guarded VAG playback](sas-playback-review.md) adds bounded source,
key and pause bindings. The missing-playback statements below describe the
earlier host-core checkpoint; render/timing and normal-boot gaps remain.

The actual recompiled FFIV init wrapper now completes successfully against an
explicit host-owned core model in an isolated guarded probe. It prepares real
settings/control state, returns through the game's epilogue and sets the game's
initialized flag. It does not construct guessed firmware bytes or Media Engine
pointers. The opaque guest core remains poisoned and untouched.

This mode requires both the FF4_SAS_GUARDED_PROBE compile definition and an
explicit enable call before binding. It accepts only the fixed core covered by
the probe guard, including canonical aliases. The normal build has no enable
method and retains the missing-layout gate. This is a build/probe contract,
not automatic proof that arbitrary caller code is instrumented. No module
provider or sound adapter is installed in normal boot.

Reference-based defaults come from the
[PSP autotest notes](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/sascore.h):
32 off/unconfigured voices, unity pitch, unity dry/send gains, zero envelope
rates with increasing attack/sustain and decreasing decay/release, sustain
level 0x100, effects off, dry enabled, wet disabled and zero effect parameters.
They are stored as host control state, not represented by fabricated guest
pointers. These are modeled defaults, not a new firmware-memory capture or
complete hardware-parity result. Source/control ownership remains separate
from the mixer's backend source-reset operation.

Six parameter handlers now store/update volume, unity pitch, packed envelopes,
masked rates/modes and bounded sustain. The inspected
[API reference](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
and earlier numerical tests inform selected validation. Each operation stages
the full host core, validates selected fields and synchronizes an existing
configured mixer voice before commit. A backend refusal cannot partly update
control metadata. Invalid parameters return the checked error; valid non-unity
pitch and out-of-backend sustain values stop as unsupported, without false
success or guessed error semantics. Source/playback/effect/render bindings
remain missing and stop explicitly.

Build-SasHostCoreProbe.ps1 first reproduces the separate 46-case wrapper suite,
which retains its documented mode-query fixtures. It then compiles the guarded
host-core experiment. The host-core cases use actual core service handlers,
with no query/layout fixtures and no mocked init return. Checks include:

- Real FFIV init arguments/settings, flag store and exact saved stack words.
  An import histogram proves the normal successful path calls only init:
  it does not force the three conditional post-init setter sites.
- All 32 declared control defaults, real pause/end/bulk-height/grain/mode
  queries, preserved core poison and exact 128-byte height output/canaries.
- Actual wrapper volume/packed/unity-pitch calls and generated import paths
  for masked/sustain controls; invalid core/voice/rate/mode/volume cases leave
  the complete host state unchanged.
- A deliberately synthetic PCM/source/key-on fixture, since those PSP bindings
  do not exist yet. Real parameter handlers synchronize with that live backend:
  volume changes actual PCM, and a masked release rate changes fade/completion.
  Full mixer equality checks source/envelope time is preserved by controls.
- Unsupported live ownership, resampling, sustain, other core addresses,
  playback and effects stop without state/opaque-memory mutation. In the effect
  wrapper, the real mode query now succeeds before the missing effect import.
- Same-address alias reinitialization resets host state without touching guest
  core bytes. Guest handles are looked up by address after reinitialization;
  native references into the swapped map must not be retained across it.

The first host-core run failed its final test because the test retained a native
map reference across reinitialization. Changed the test to reacquire by guest
address; the initialization implementation was unchanged. Also fixed one test
formatting warning. Original evidence: local/reports/sas-host-core-first-run.log.
Strengthened tests pass without warnings: local/reports/sas-host-core-probe.log.

Default-policy adapter tests and the original guarded missing-layout probe
still pass: sas-host-core-adapter-regression.log and
sas-host-core-gated-regression.log. Normal boot still refuses AVCODEC with
full CPU/RAM, pending requests and held semaphore preserved:
local/reports/sas-host-core-native-baseline.log. Main corpus remains 190 routines;
no normal-boot/title-screen advance is claimed. No full old corpus rebuild for
this isolated addition; future full builds include the host-core probe.

Next: source/control lifecycle and actual playback bindings under protection,
then reviewed render timing and broader guarded game coverage. The normal
opaque-layout policy is not enabled from these limited probe results. Genuine
codec/module services, pitch/source timing, effects and host audio output also
remain incomplete. Game instructions are native AOT; these PSP services use
host models, with no interpreter/JIT fallback. No in-game audio, frame, title
screen, gameplay or saves are claimed. Assets/generated code stay ignored;
nothing is published.

Review follow-up: zero effective masks in rate/mode updates now return after
core/voice validation without attaching an envelope or changing backend ownership.
Regression cases use a playing, manually controlled voice and invalid unselected
arguments; complete host state remains equal. The guarded host-core probe and
default-policy adapter regression both pass after this fix.
