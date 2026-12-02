# Archive audio and AVCODEC requirements — 2026-11-15

The codec backend now decodes actual containers from PAC1.BIN, beyond the
previous disc-menu SND0.AT3. This is a read-only signature/container audit and
host decoder test, not game playback or archive filename/index recovery.
The normal executable still stops at the AVCODEC capability gate.

Reproduce with scripts/Inspect-ArchiveAudio.ps1 -IsoPath '<owned ISO path>'.
The tool opens the exact SHA-256-pinned ISO through LockedIso, uses existing
bounded ISO9660 lookup and scans only PSP_GAME/USRDIR/PAC0.BIN and PAC1.BIN.
One-MiB reads overlap by eleven bytes to retain cross-boundary RIFF/WAVE
headers. Candidate counts are bounded; container sizes are checked against
archive extents and the existing 32-MiB decoder limit. Complete chunk extents,
padding and unique format/data chunks are checked before reporting a candidate.
No guest filesystem, host media path lookup or CPU interpreter/JIT is used.

PAC0.BIN is 121608 bytes and contains no matching RIFF/WAVE signature. This
does not establish its contents or exclude compressed/wrapped audio.
PAC1.BIN is 326252544 bytes and contains 153 structurally valid complete
RIFF/WAVE containers, with zero rejected candidates in this scan. All declare
format tag FFFE, two channels and 44100 Hz. A format tag alone is not proof of
the codec; the three representative samples below were actually identified
and decoded as ATRAC3+ by MemoryAtracDecoder/FFmpeg.

| Block alignment | Containers | First representative offset in PAC1 | RIFF bytes | Decoded frames | Nonzero scalar samples |
| --- | ---: | ---: | ---: | ---: | ---: |
| 376 | 126 | 249681920 | 1423704 | 3786 | 15501153 |
| 560 | 26 | 295464960 | 106500 | 190 | 771369 |
| 744 | 1 | 257236992 | 1214376 | 1632 | 6675984 |

Only one representative per observed alignment was fully decoded. The scan
does not establish every file's decode validity, filename, purpose or normal
runtime use, and cannot exclude other audio formats elsewhere. Decoded PCM is
not trimmed to PSP sample positions and has not been sent to Windows audio.

Each representative also passes the existing independent repeat/owned-source
and error checks: unchanged guest source, caller buffer mutation after open,
deterministic full decode and reopen, stable EOF, malformed/truncated RIFF,
invalid guest range and deliberately corrupted packets. The expected corrupt
packet rejection prints an FFmpeg error; it is not a failure decoding the
original archive sample. PCM hashes for alignments 376/560/744 are respectively
1ea48bd85548844f, 71f2492256b16838 and e75991845a28dcf1. Source containers stay
under ignored local/archive-audio-probe; PCM is not saved or embedded.

The same script reproduces direct-call reports for all ten main ATRAC imports
and disassembly of setup method 0892A328. That method acquires its object lock,
requests codec type 0x1000 at 0892A394, stores the ID at object +AC, and calls
SetData with object +0C/+10 as source/size at 0892A3B0. On 0x80630007 it releases
the ID, requests type 0x1001 at 0892A3D4, and retries SetData at 0892A3E8.
These are ATRAC3+ and ATRAC3, respectively, in the inspected
[codec definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAudiocodec.h);
the result is WRONG_CODECTYPE in
the inspected [PPSSPP error definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/ErrorCodes.h).
This is a real fallback branch in game code, not evidence it runs for these
three samples. The supplied FFmpeg build still lacks ATRAC3 support.

Setup subsequently asks whether a second buffer is needed, obtains sample/
loop limits, next sample count, output channel count and remaining frames,
and can request infinite looping. The main import list uses SetData, without
the stream-refill imports of a halfway-buffer API. That narrows a useful
initial main-executable ABI to fully buffered sources; other modules and
indirect access still need review. The actual source pointers/sizes at normal
runtime have not been captured. Refusing second-buffer cases remains necessary
until their semantics are implemented.

| API | NID | Direct call sites found |
| --- | --- | ---: |
| GetAtracID | 780F88D1 | 2 |
| SetData | 0E2A73AB | 2 |
| ReleaseAtracID | 61EB33F5 | 3 |
| IsSecondBufferNeeded | ECA32A99 | 1 |
| GetSoundSample | A2BBA8BE | 1 |
| GetNextSample | 36FAABFB | 1 |
| GetOutputChannel | B3B5D042 | 1 |
| GetRemainFrame | 9AE849A7 | 1 |
| SetLoopNum | 868120B5 | 1 |
| DecodeData | 6A8C3CD5 | 1 |

Names/signatures were cross-checked against the actual pinned
[PPSSPP ATRAC implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAtrac.cpp).
Call-site scans count explicit jumps/calls in executable sections, not indirect
calls or normal reachability. Missing APIs remain unbound; no fake handles,
sample counts, loop completion or codec success were introduced.

The AVCODEC review also found a future integration requirement in the pinned
[utility loader](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceUtility.cpp):
its model returns ordinary utility load results through a 25000-us delay,
including duplicate-load responses, with dependency/state/allocation handling.
That is an emulator timing model, not our hardware measurement. Our current
UtilityModuleServices success path is an isolated immediate-return contract;
normal boot never succeeds because no providers are installed. Real provider
integration must address scheduling/load timing as well as codec functionality.
Standalone decode success is insufficient to enable AVCODEC or ATRAC modules.
No external implementation code was copied into the project.

Initial scan passed with two misleading-indentation compiler warnings; split
the statements and retained archive-audio-first-run.log. The expanded scan and
three complete decoder regression runs pass without compiler warnings:
local/reports/archive-audio-integrated.log. Per-layout logs are
archive-memory-atrac-376.log, -560.log and -744.log. The inventory, call maps,
disassembly and private containers remain ignored. The script is a separate
inspection entry point; the normal host and its build chain were not changed.

The unchanged native binary was rerun: archive-audio-native-baseline.log,
expected exit ten at unavailable AVCODEC. Full CPU/RAM and held semaphore
checks pass. Normal AOT corpus remains 190 routines; no full unchanged corpus
rebuild for these inspection additions. No title/frame, gameplay, saves or
in-game sound demonstrated; no publication or tracked game assets.

Next: implement the bounded fully buffered ATRAC ID/data/sample interface using
these real private regression inputs, with correct fact/encoder-delay trimming,
loop behavior, transactional guest outputs and explicit unsupported cases.
Keep module availability gated until its actual callable services and timing
are ready. The known boot request remains 333/333/166; it supplies no basis to
enable the separate 222-MHz SAS timing estimate.

Follow-up (2026-11-15): a bounded complete-buffer ATRAC3+ playback layer now
normalizes observed fact/loop metadata and returns real trimmed float PCM,
with finite/infinite cached loops and transactional failures tested on four
private samples. PSP IDs/output ABI, integer conversion, loop-seam parity and
service timing remain missing; no provider enabled. See
[buffered playback review](buffered-atrac-review.md).