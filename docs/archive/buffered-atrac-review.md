# Bounded complete-buffer ATRAC playback — 2026-11-15

A separate host playback layer now interprets the observed ATRAC3+ timing
metadata, trims decoded PCM and returns bounded chunks with loop state. It
does not install PSP imports, decoder IDs, module providers, guest memory
layouts, integer PCM conversion, scheduling or Windows audio output. The
normal 190-routine AOT executable still stops at unavailable AVCODEC.

The original AtracRiffInfo parser accepts complete RIFF/WAVE buffers up to
32 MiB, the observed 52-byte extensible format with the ATRAC3+ GUID, mono or
stereo at 44100 Hz, and the observed 12-byte fact layout. It validates chunk
extents/padding, required/duplicate chunks, encoded packet divisibility,
sample range and signed-counter bounds. It accepts no smpl chunk or at most
one forward integer loop. Unsupported layouts, codecs and sample positions
throw explicit host errors, not invented PSP result codes.

The inspected reference sources are the actual pinned PPSSPP
[track parser](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/Util/AtracTrack.cpp),
[offset definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/Util/AtracTrack.h),
[older context](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/AtracCtx.cpp)
and [newer context](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/AtracCtx2.cpp).
Both metadata paths agree for the fact offset relation observed in all four
private samples: third word = second word + 184. This relation is required;
other conventions are explicitly unsupported. Leading raw PCM skip is the
second fact word plus 368, playable length is the first fact word, and
normalized inclusive loop positions are raw smpl positions minus the third
fact word. The last playable position is sample_count minus one. These are
reference-based semantics, not independently measured PSP hardware parity.
No external implementation body was copied.

| Private sample | Playable frames | Leading raw frames skipped | First output chunk | Inclusive loop |
| --- | ---: | ---: | ---: | --- |
| Disc menu | 1782705 | 3151 | 945 | 0–1782704 |
| PAC1 alignment 376 | 7748538 | 3940 | 156 | 52857–7745691 |
| PAC1 alignment 560 | 384842 | 2416 | 1680 | none |
| PAC1 alignment 744 | 3337667 | 3057 | 1039 | 657145–3337230 |

Here frames mean sample positions per channel, rather than encoded packets.
Raw decoder output previously tested is longer; leading delay and trailing
padding are not playable frames. The sample parser is intentionally stricter
than firmware/reference parsers that may tolerate malformed or streamed RIFF
sizes. Rejection is preferable to inventing support for unreviewed cases.

BufferedAtracTrack decodes a candidate complete buffer through the existing
real memory-only FFmpeg backend and requires exactly 2048 frames per encoded
packet, matching header channels and total packet-derived duration. It caches
the raw finite float PCM with a 128-MiB per-track limit, checked before decode.
It then indexes the trimmed interval without re-decoding during render. A
failed metadata/decode/budget replacement preserves the existing track, PCM,
cursor and loop state. Old and candidate caches can coexist during replacement;
there is no aggregate multi-track memory budget yet.

Each output chunk stops at a 2048-frame packet boundary in raw coordinates,
the playable end, or an active loop endpoint. Zero repeats plays the full
trimmed stream; positive counts repeat the loop that many times before the
trailer; minus one repeats indefinitely. Other negative counts and enabling
loops after their endpoint are refused. Disabling a loop preserves position.
Queries do not advance state. A short output span changes neither destination
nor playback state. End of file is stable and returns zero frames without
overwriting the caller's buffer. All successful output is actual decoded PCM.

This is cached PCM replay across loops, not a model of PSP decoder rewind,
warm-up history, refill or seam timing. Bitwise parity of those transitions
with firmware is unverified. Eager full-track decode and its host memory cost
also differ from PSP execution and cannot be assigned a guessed PSP latency.
Float PCM is not yet converted into the game-visible signed 16-bit layout.
These limitations prevent treating this layer as a ready module provider.

Test-BufferedAtrac.ps1 compiles and tests four private inputs. Synthetic tests
check odd-chunk padding, normalized offsets and 14 malformed/unsupported
variants, including huge extents, GUID/rate/block/count/offset/loop errors;
duplicate fact and unopened state are checked separately. Actual tests compare
every returned scalar against a separately decoded raw source using a global
timeline oracle. They cover all trimmed samples and exactly one finite loop,
the non-loop sample, stable EOF, output sentinels and query counts. Looping
inputs additionally run to an infinite wrap, preserve the repeat marker and
compare the restarted PCM. Source mutation after open proves cache ownership.

Failures include a too-short destination, invalid loop requests and late loop
enable, and attempted replacement of a nonzero-position live track with bad
metadata, corrupt encoded packets or excessive decoded size. After each failed
replacement the existing track remains usable and produces the expected PCM.
The deliberately corrupt replacement prints an expected FFmpeg rejection.
No fake silence or successful empty decode substitutes for a failure.

Initial tests passed with one misleading-indentation warning; split that line,
retaining local/reports/buffered-atrac-first-run.log. Stronger range/fact and
replacement checks pass without compiler warnings in buffered-atrac-final.log.
All assets and decoded/generated material remain private and ignored. This
step adds no game code to the main corpus or new dependency download.

The full build chain now runs archive inspection after extracting the private
menu sample, then these playback tests. For an already prepared workspace,
run Inspect-ArchiveAudio.ps1 -IsoPath '<owned ISO>' followed by
Test-BufferedAtrac.ps1; the menu sample must also have been extracted by the
module-contract chain. The unchanged normal binary was rerun separately:
buffered-atrac-native-baseline.log, expected exit ten at unavailable AVCODEC,
full CPU/RAM and held semaphore intact. No full unchanged corpus rebuild.

Next: implement bounded decoder-ID ownership and the observed SetData/query/
DecodeData guest ABI with checked output ranges, integer sample conversion and
real timing/scheduling. Validate decoder loop seams before advertising PSP loop
compatibility. ATRAC3 fallback remains unavailable; the 333-MHz boot request
does not make the optional 222-MHz SAS estimate applicable. No title screen,
rendered frame, in-game audio, gameplay or saves claimed; nothing published.

Follow-up (2026-11-15): a direct two-ID diagnostic adapter now tests actual
signed PCM transfers, metadata queries and checked guest buffers with source/
alias/range refusals and independent playback cursors. SetData/DecodeData HLE
imports remain unbound pending staged timing; no module provider enabled. See
[buffer-interface review](atrac-buffer-interface-review.md).