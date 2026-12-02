# Module capability contract and real memory decoding — 2026-11-15

2026-11-16 correction: the original broad backend prerequisite below is not a
complete description of module loading. See the [load-gate review](module-load-gate-review.md)
for pinned reference evidence, separate load-time and media-operation contracts,
the missing timed completion, and revised normal-boot priorities. Immediate
success in state tests now requires explicit synchronous-fixture mode; normal
completion remains unavailable. Historical test results below retain their scope.

The new reproducible entry is `scripts/Build-ModuleContractProbe.ps1 -IsoPath
'<your ISO path>'`. It runs the preceding game regression chain, extracts only
PSP_GAME/SND0.AT3 into ignored local/codec-fixtures, tests actual decoding and
the module state contract, then builds a separate FF4_MODULE_CONTRACT host
against the unchanged 190-routine AOT corpus. Earlier probes keep their exact
missing-import stops. No game function or generated body is added this step.

The module contract implements sceUtilityLoadModule's observed stateful shape:
an explicit backend provider must initialize before a supported module can
enter the loaded set. Duplicate loads then return 0x80111102 without another
initialization. IDs 0x300, 0x301 and 0x302 are the bounded supported set; ATRAC's
0x302 dependency on 0x300 is checked. Other IDs, missing providers, dependency
failures, initialization failures/exceptions and the diagnostic attempt limit
stop explicitly, without a fabricated game result. Unloading remains unbound.
Provider/state lifetime is owned by the runtime handler through shared state.

Primary references are the
[PSPSDK module IDs and already-loaded result](https://pspdev.github.io/pspsdk/psputility__modules_8h_source.html)
and [PPSSPP's utility-module dependency handling](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUtility.cpp).
No PPSSPP code is copied or linked. The known game request protocol requires
duplicate-load state; an always-zero handler would leave its request pending.

`test-utility-modules.cpp` supplies explicitly synthetic providers to check
first load, duplicate, dependency ordering, failed/throwing initialization,
retry, capacity refusal and provider lifetime after the service facade dies.
Failure paths preserve full CPU bits (including NaN payloads) and RAM; success
changes only v0. Those synthetic providers are never installed in the game.

The game host deliberately registers no provider yet. After the old exact
unbound-load checkpoint, the new profile binds the loader and retries the real
import. It stops with `Utility module backend unavailable: 0x00000300`, keeping
the complete CPU and all main RAM byte-identical to that boundary. Attempts
are one, unavailable one, and loaded set/backends/load/duplicate counters remain
empty/zero. The runtime retains the handler state after the facade returns.

PC remains 0x08A2F420, RA 0x0891D848, SP 0x09FD3580, UID 0x102, time 16684.
The semaphore remains held and all three requests stay pending. No loader
success, module completion, unlock, timer advance or scheduling bypass is
fabricated. The game has not advanced past its current module requirement.
Focused native evidence: `local/reports/module-contract-check.log`.

The separate MemoryAtracDecoder is an original host implementation using the
present FFmpeg libavformat/libavcodec libraries through custom memory IO. It
accepts a complete bounded RIFF/WAVE buffer or a checked GuestMemory range,
owns its input bytes and never opens a host media path or launches a process.
It currently accepts only ATRAC3+, mono/stereo at 44100 Hz, and returns finite
interleaved float PCM frames. Unsupported formats/configurations stop as
explicit errors; unavailable decoder, invalid container, packet/decode errors
and stalled decode are distinct from a successfully drained stream.

Bounds include 32 MiB input, validated chunk extents/padding, safe seek/read
callbacks, frame/channel/sample limits and decode-work limits. Allocation and
decode failure release codec, format, packet, frame and custom IO resources.
An error closes old state; reopening a valid source recovers deterministically.
Only a successfully flushed decoder with actual decoded frames reaches EOF.

The user's own disc-menu SND0.AT3 is a complete 244328-byte RIFF file and is
confirmed to use ATRAC3+. Actual decoding produced 872 frames, 3571712 scalar
stereo samples, 3570941 above the test's nonzero threshold, with deterministic
PCM hash 4e0fd3c6f092250a. This confirms that sample only; formats in PAC0/PAC1
and all in-game music/effect data remain unidentified here. No copyrighted
sample or PCM is committed or embedded in source.
This sample has format tag 0xFFFE and block alignment 280 (0x118). Static
inspection shows the older VCS parser's `block_align >= 0x180` heuristic would
not classify it as ATRAC3+, whereas the new decoder actually decodes it using
FFmpeg's identified ATRAC3+ codec. This is another reason not to copy that
header heuristic unchanged; it is not an observed in-game playback result.

`test-memory-atrac.cpp` compares guest-source preservation, repeated complete
decodes and reopening after errors. It changes the caller's source after open
to prove owned-buffer behavior, checks stable EOF, and rejects empty/truncated
containers, incorrect RIFF size, invalid guest range and corrupt encoded data.
The deliberately corrupt packets print an expected decoder rejection. This
is not a game playback failure. Focused evidence:
`local/reports/memory-atrac-check.log`.

This is backend groundwork, not sceAtrac API integration or complete AVCODEC.
There are no decoder IDs/PSP handles, guest stream refill, fact/encoder-delay
trimming, sample seeking, PSP loop semantics or guest-output buffer contract.
No SAS mixer or audio output is added. A valid standalone decode does not make
a PSP module available, so no provider is installed just to pass the load call.

Next: adapt stateful SAS support and connect the required PSP audio/decoder ABI,
with explicit unsupported cases and real behavior tests, before registering
providers and advancing the requests. The current codec library still lacks
ATRAC3; unsupported formats must remain visible. PSP module/services, memory,
scheduling and callback behavior remain modeled on the host. Game routines
remain AOT with no interpreter/JIT fallback. No title screen, rendering,
gameplay, saves or in-game audio output is claimed. Nothing is published.

The complete preceding regression chain and all new tests pass:
`local/reports/module-contract-probe.log`. This includes standard/unknown
provider exceptions, actual private memory decode, expected corrupt-packet
rejection and native full CPU/RAM preservation at the unavailable module.
Earlier probes keep their exact stops. No unexpected build/execution failure
occurred. Whitespace and tracked asset audits pass; the private sample and
all binaries/generated bodies remain excluded. Nothing is published.
Follow-up (2026-11-15): actual PAC1 archive containers now have three fully
decoded ATRAC3+ representatives, with deterministic and failure regressions.
The main game's fully-buffered ATRAC setup/ATRAC3 fallback path is inspected;
module-load timing and PSP ID/sample/loop ABI remain missing. No normal module
provider enabled. See [archive audio review](archive-audio-review.md).
Follow-up (2026-11-15): a bounded complete-buffer ATRAC3+ playback layer now
normalizes observed fact/loop metadata and returns real trimmed float PCM,
with finite/infinite cached loops and transactional failures tested on four
private samples. PSP IDs/output ABI, integer conversion, loop-seam parity and
service timing remain missing; no provider enabled. See
[buffered playback review](buffered-atrac-review.md).
Follow-up (2026-11-15): a direct two-ID diagnostic adapter now tests actual
signed PCM transfers, metadata queries and checked guest buffers with source/
alias/range refusals and independent playback cursors. SetData/DecodeData HLE
imports remain unbound pending staged timing; no module provider enabled. See
[buffer-interface review](atrac-buffer-interface-review.md).
Follow-up (2026-11-15): ATRAC decode can now prepare invisible scratch output
and publish only at a checked diagnostic completion boundary, with registry
leases, full CPU/RAM guards and cancellation tests on all four real samples.
Deadlines remain fixtures; no HLE/provider, PSP latency or scheduler enabled.
See [staged decode review](atrac-decode-job-review.md).
Follow-up (2026-11-15): an isolated DecodeData import now waits/resumes through
modeled thread records and generated import trampolines, publishing checked
real PCM only at event completion. Delay/identity are fixtures; the normal
multi-thread game remains unsupported. SetData/module timing and real latency/
shared-ME policy remain missing. See [idle decode review](atrac-idle-decode-review.md).
Follow-up (2026-11-15): the complete native FFIV grain caller and its real
config/copy/fill helpers now pass isolated decode/wait/resume, cached grain,
ring wrap and genuine EOF tests on four samples. Manager initialization and
400us delay remain fixtures; no normal binding/provider or title progress
claimed. See [native caller review](atrac-caller-review.md).
Follow-up (2026-11-15): the actual shared-manager constructor proves 512-frame/
2048-byte defaults before its explicit missing-in-probe allocator boundary.
Native caller tests now cover those values and multiple/refill decode waits
on all four sources. Full manager initialization, outer processing and real
timing remain missing. See [manager defaults review](atrac-manager-defaults-review.md).
