# Stateful PCM mixing foundation — 2026-11-15

`scripts/Test-SasPcmMixer.ps1` builds and runs the new backend tests against
the pinned core memory implementation. Build-ModuleContractProbe.ps1 includes
this test for future full reproductions. This step changes no game function,
generated corpus or runtime service binding; the corpus remains 190 routines.

Before adaptation, the VCS audio code was inspected further. Its unconfigured
ADSR branch invents short attack/release ramps, and its effects implementation
needs independent validation. Those are not established FFIV/PSP behavior and
are not carried into this new backend. No VCS or PPSSPP code is copied.

The original SasPcmMixer is a backend stage, not a PSP SAS ABI implementation.
It reads bounded signed mono 16-bit PCM from guest memory at unity source
pitch, tracks up to 32 independent voices and accepts explicit Q30 envelope
heights for every voice/frame. These input/output concepts are consistent with
the [PSPSDK SAS interface](https://pspdev.github.io/pspsdk/group__SAS.html), but
the backend's operations/defaults must not be mistaken for PSP KeyOn/KeyOff,
initial voice defaults or hardware-verified ADSR behavior.

Configuration resets a backend voice, with unity dry gains and zero sends.
Start rewinds its cursor/end state, pause freezes it, explicit immediate stop
ends it, and a valid loop-start sample wraps playback without completing it.
End-of-source padding contributes zero because the source has actually ended;
it is not a replacement for unavailable audio data. A zero supplied envelope
mutes while source time advances. The caller must implement real ADSR/key-on
timing separately; there is no implicit fallback envelope.

Signed per-channel Q12 gains feed 64-bit accumulators for dry L/R and effect
send L/R. Q30 envelope and volume products use an explicitly defined signed
shift; buses saturate to signed 16-bit at output. Stereo-dry mode can scale/add
existing interleaved stereo input. Raw mode writes four non-interleaved planes
in dry-L, dry-R, send-L, send-R order. This routes effect sends but does not
implement reverb. Stereo-dry mode explicitly refuses a playing voice with
nonzero sends, so it cannot silently discard missing wet processing.

Grains are bounded to 64–2048 frames in multiples of 64. All envelope heights,
voice ranges, output ranges/layout and input gains are validated first.
Overlapping output and active voice source ranges are unsupported, including
different PSP addresses aliasing the same memory. Rendering uses staged voice
state and private output, then commits output and state after successful reads.
Invalid input therefore cannot partially consume a voice or modify RAM.

Behavior tests check exact positive/negative two-voice sums, real source-end
state/padding, source bytes and output canaries, sample-accurate looping,
pause/resume/restart, independent mixer instances and identical output for
one 128-frame grain versus two 64-frame grains. The split-grain test uses two
voices with changing envelope values in voice-major layout. Further checks
cover raw bus order/gains, signed rounding, zero envelopes, all 32 voices at
positive/negative saturation, and scaled existing stereo input.

Eleven invalid-render cases preserve the entire guest RAM and every voice's
cursor/status: bad grains, envelope length/late invalid height, output range,
late-voice aliased overlap, unsupported raw input mixing, input gain, late-voice
wet processing, layout and alignment. Invalid configuration/loop/index/volume
and active source replacement preserve the prior configuration. A subsequent
valid render checks that a failed late volume component did not partly update
earlier components. The test build enables -Wall -Wextra and produces no warnings.

Expanded tests pass: `local/reports/sas-pcm-check.log`. The unchanged native
module-contract executable was also rerun against the user's verified dump:
`local/reports/sas-pcm-native-baseline.log`. It still refuses AVCODEC with full
CPU/RAM preserved and all three module requests pending. A full rebuild of the
older corpora was not repeated for this isolated, unlinked backend addition.

At this checkpoint there was no PSP SAS import/provider registration, VAG decoding, pitch resampling,
ADSR/key-on delay/release, noise generation, wet effects, or audio device output
in this component. Unsupported features are not assigned fake successful
results. Native module availability remains gated. Numerical behavior tests
establish the backend's stated operations, not bit-exact PSP hardware parity.

Next: implement/test real envelope and VAG behavior and connect the required
PSP SAS controls/render ABI before registering a provider. ATRAC PSP ABI work
also remains. There is no interpreter/JIT fallback; PSP services are still
modeled on the host. No in-game audio, rendered frame, title screen, gameplay
or saves are claimed. Assets/generated code stay outside Git; nothing is
published.

Follow-up: [VAG decoding and integration](sas-vag-review.md) now supplies a
bounded raw-block source alongside PCM. PCM source/output buffers now explicitly
require main RAM, closing the unchecked VRAM-mirror overlap case. The expanded
PCM regression has twelve full-RAM/state render refusals. SAS imports,
envelopes, pitch/effects and module availability are still unfinished.
