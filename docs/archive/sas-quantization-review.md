# Staged sample quantization and control-gap review — 2026-11-15

Replaced the mixer's single Q30/Q12 product with separate envelope-height,
sample and channel-gain stages. Both explicit-height and owned-envelope paths
use the same arithmetic. No PSP imports/provider, generated game routine or
native service binding is changed; the corpus remains 190 routines.

The numerical reference is
[PPSSPP's mixer](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp).
Height rounds from Q30 to Q15, the enveloped signed sample rounds separately,
then each dry channel applies its signed Q12 gain with a floor shift. Halfway
envelope/sample values round toward positive infinity. Thus +1 at half envelope
and unity gain becomes +1; -1 becomes 0. At half channel gain, a previously
rounded +1 becomes 0. This differs intentionally from collapsing all factors
into one final floor shift. No reference implementation is copied or linked.

Review also found effect sends were quantized too early. Send buses now retain
Q12 fractions while summing all voices, then shift once when writing raw send
planes. Dry contributions still quantize per voice. Two voices sending +1 at
half send gain now combine to +1 instead of losing both fractions. Signed
negative sends are checked too. All buses retain 64-bit accumulation and clip
only to the output's signed 16-bit format. Raw sends are routing, not reverb;
stereo-dry still refuses nonzero sends rather than discarding missing effects.

Test-SasQuantization.ps1 passes with -Wall -Wextra and no warnings. Sixteen
hand-calculated vectors cover positive/negative ties, height thresholds, gain
ordering, unity, zero and clipping. A separate division/remainder oracle
checks 21 heights, nine signed gains and 14 signed source values across all
four output planes. It does not reuse the implementation's shift expressions.
Additional checks distinguish dry per-voice rounding from deferred signed send
sums, exercise 32-voice dry/send clipping, confirm the owned-envelope path and
preserve complete mixer/RAM on a late invalid height. Evidence:
local/reports/sas-quantization-check.log.

Existing PCM, VAG, standalone envelope and coordinated-voice regressions pass
in local/reports/sas-quantization-*-regression.log. The first PCM regression
failed because its revised tiny-sample expectation overlooked the left
channel's half gain. Corrected that test's left result to 0; the right channel
is 1 under the new staged arithmetic. The implementation was unchanged by
that correction. Original failure: sas-quantization-pcm-first-run.log.

These tests establish the stated numerical behavior and alignment with the
inspected reference arithmetic, not full hardware parity. No PSP hardware or
PPSSPP execution was used as an oracle. Attempts to retrieve guessed mix/volume
autotest paths failed; no hardware sample-vector claim is made from those
unavailable files. Source start/prefetch, pitch, PCM key-off and DSP effects
remain separate unresolved compatibility questions.

The remaining service review used the
[PSPSDK SAS interface](https://pspdev.github.io/pspsdk/group__SAS.html), the
[PPSSPP registration table](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
and the private import/coverage reports. The six missing bindings in the pinned
VCS profile map as follows; none has been added as a fake success handler:

| NID | Operation |
| --- | --- |
| 07F58C24 | GetAllEnvelopeHeights |
| BD11B7C2 | GetGrain |
| D1E0A01E | SetGrain |
| E175EF66 | GetOutputmode |
| E1CD9561 | SetVoicePCM |
| E855BF76 | SetOutputmode |

Our backend has building blocks for these operations but still binds none of
FFIV's 27 SAS imports. Core identity/layout, masked envelope controls, packed
SimpleADSR, pause/end bitmasks, error/state semantics and scheduling need a
reviewed PSP adapter. SDK grain documentation says multiples of 64; inspected
PPSSPP validation accepts multiples of 32. The backend retains its declared
64–2048/multiple-of-64 subset pending evidence, rather than silently claiming
either as a fully verified PSP error contract. Import presence alone does not
prove that an operation is called before the title screen.

The unchanged native executable still refuses unavailable AVCODEC with full
CPU/RAM preserved, the held semaphore and all requests pending:
local/reports/sas-quantization-native-baseline.log. No game-PC progress. The old
full corpus chain was not rebuilt for these unlinked backend changes; future
Build-ModuleContractProbe.ps1 runs include the new quantization tests.

Next: packed/masked envelope controls and PSP core/control ABI, alongside the
remaining source/pitch, effects, playback and ATRAC service work. No incomplete
provider is enabled. Native AOT code still uses host PSP service models without
interpreter/JIT fallback. No in-game audio, frame, title screen, gameplay or
saves are claimed. Private assets/generated game code stay ignored; nothing
is published.
