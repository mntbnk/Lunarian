# Bounded VAG decoding and mixer integration — 2026-11-15

Added an original raw mono VAG decoder and connected it to SasPcmMixer's
staged voice rendering. This is host backend work only: no PSP SAS import,
module provider, game routine or generated corpus is changed. The game corpus
remains 190 routines and AVCODEC availability is still explicitly refused.

Reference inspection compared the pinned VCS profile, the
[PPSSPP decoder](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp)
and the published PSP autotest's
[VAG test](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/vag.cpp)
and [expected results](https://github.com/hrydgard/pspautotests/blob/master/tests/audio/sascore/vag.expected).
No reference implementation is copied or linked. The implementation uses
signed nibble residuals, the five conventional predictor coefficient pairs,
arithmetic floor shifts and signed 16-bit saturation. It does not copy the VCS
rounding bias/division behavior. Tests use selected published predictor sample
values, plus independently constructed synthetic streams. These checks do not
establish complete or bit-exact PSP hardware compatibility.

The decoder accepts aligned raw 16-byte blocks (28 samples each), with bounded
length up to 32 MiB in main RAM. It is not a VAG file/container parser. It
supports shifts 0–15, predictors 0–4 and flags 0, 3, 6 and 7. Other predictor
indices and flags explicitly throw; extended hardware-table behavior and other
flag combinations remain unsupported. Flag 7 ends without emitting its block.
Flag 6 records a loop start; flag 3 loops only when enabled, defaulting to the
first block if no start was recorded. Decoder history persists across a loop.
Loop permission alone never invents a loop at the input's finite boundary.

Blocks are decoded lazily into a private 28-sample buffer. Encoded guest input
stays live until its block is read; modifying a block already buffered does not
change those buffered samples. Restart clears predictor/buffer/loop state.
The declared input extent or a real stop marker produces EOF. Unsupported or
unavailable input never produces successful empty audio. A failed next-sample
operation preserves the decoder, including its hidden history and block state.

Mixer configuration can now select PCM or VAG per voice, including both in one
grain. A VAG voice's 64-bit cursor counts emitted samples; a PCM cursor retains
its existing position/loop meaning. Pause preserves buffered decoder state and
restart rewinds it. End-of-buffer VAG ends after its final emitted sample; an
explicit marker is discovered on the next sample request. Remaining frames
are padded only after genuine EOF. There is no key-on delay or implicit ADSR.
Explicit per-frame envelopes and unity pitch remain required.

The mixer copies full voice/decoder state before rendering. It commits output
and state only after every voice and sample succeeds. A late corrupt VAG block
in voice 31 therefore rolls back earlier PCM/VAG work and all output. Encoded
source/output overlap, including cached/uncached main-RAM aliases, is rejected.
Review found the previous PCM range check also accepted VRAM, whose additional
mirrors are outside the overlap model. PCM sources and mixer output now
explicitly require main RAM too; tests cover both refusals. VRAM audio buffers
are a deliberate backend limitation, not a claimed PSP ABI error behavior.

`scripts/Test-VagDecoder.ps1` passes with -Wall -Wextra and no warnings. Checks:
five predictor golden vectors, all shifts, signed rounding, positive/negative
clipping, exact block extent, stable EOF, restart, marker/data separation,
loop-disabled boundaries, loop defaults and marked-loop history against a
physically unrolled stream. Control tests preserve state on bad lengths,
alignment, ranges, predictors and flags. Mixer tests cover split grains,
pause/resume/restart, actual EOF padding, mixed PCM/VAG voices, late failure,
repair/retry equivalence including hidden history, active replacement and
encoded source aliases. Logs: local/reports/sas-vag-check.log.

The strengthened PCM regression passes too, including twelve full-RAM/state
render refusals: local/reports/sas-vag-pcm-regression.log. A rerun of the
unchanged native module-contract executable preserves its expected AVCODEC
refusal and pending requests: local/reports/sas-vag-native-baseline.log.
No compile or runtime test failed during this step. The full old corpus chain
was not rebuilt for these unlinked backend-only changes. Future full
Build-ModuleContractProbe.ps1 runs include the new VAG test.

Next: independently tested envelope phase/key-on/key-off behavior and PSP SAS
controls/render ABI. Pitch resampling, noise, wet effects, audio output and
ATRAC PSP streaming/control ABI also remain. No provider is registered until
its required functionality exists. There is no interpreter/JIT fallback;
PSP services remain modeled on the host. No in-game audio, frame, title screen,
gameplay or saves are claimed. No assets or generated game code are committed,
and nothing is published.
