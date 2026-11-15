# Pinned framework audio assessment — 2026-11-15

The current native stop is a real system-module requirement, not another
untranslated game helper: DevModule calls sceUtilityLoadModule(0x300). Its first
three pending requests map to 0x300 AVCODEC, 0x301 SASCORE and 0x302 ATRAC3PLUS.
The primary [PSPSDK definitions](https://pspdev.github.io/pspsdk/psputility__modules_8h_source.html)
identify these audio/video module IDs and the loader's module contract.

The linked psprecomp_core library does not provide this utility-module loader
or these audio backends in our host. Native execution proves the load import
is unbound. The pinned framework does contain potentially reusable code in
profiles/vcs/host/vcs_profile.cpp and vcs_media_decoder.cpp. They are part of a
VCS-specific profile, not an installed FFIV backend. No profile code is linked
into the FFIV host by this step.

The inspected revision is f6e7d415c7f447b934cc3865a31eb725f353d659. Reproduce the
literal-binding comparison with `scripts/Inspect-FrameworkAudio.ps1` after
generating the DevModule corpus. It verifies the revision and unmodified VCS
profile before writing ignored local/reports/framework-audio-coverage.json.
It compares actual FFIV import registrations with explicit profile HLE bindings.
The default generated input is the main executable; the movie PRX and firmware
module imports are outside this particular coverage count.

| Library | FFIV main imports | Explicit profile bindings | Matched FFIV imports |
| --- | ---: | ---: | ---: |
| sceSasCore | 27 | 21 | 21 |
| sceAtrac3plus | 10 | 13 | 5 |
| sceMpeg | 2 | 24 | 2 |

This is static registration coverage only. A matching NID is not proof of
correct parameters, semantics, input data, error handling or game compatibility.
The profile's behavior tests were inspected, not executed in this audit.
These are imported API gaps, not proof that every missing import is required
before the title screen. The observed call path must establish that separately;
unimplemented calls must continue to stop explicitly.

Missing explicit SAS bindings: 07F58C24, BD11B7C2, D1E0A01E, E175EF66,
E1CD9561, E855BF76. Missing ATRAC bindings: 0E2A73AB, 36FAABFB, 780F88D1,
B3B5D042, ECA32A99. No explicit sceUtilityLoadModule binding was found in the
inspected core and VCS profile source. Its savedata utility handlers are a
different facility and cannot substitute for module loading.

The SAS implementation contains voice state, ADPCM decoding/mixing and
parameter checks; embedded profile tests require nonzero PCM and exercise
looping, mixing and other voice behavior. That is more useful than a silent
success stub, but those tests need to run in an isolated adaptation before
claiming compatibility. It uses a global SAS state and VCS integration, so its
state ownership and multiple-core behavior need review for FFIV.

The ATRAC path matches guest header data against standalone host files in the
VCS virtual-file table, then opens the matching native path. FFIV's current
locked ISO backend does not supply that table or guest file handles. Copying
the profile unchanged would not establish guest-buffer/streaming decoding.
The actual media decoder uses libavformat/libavcodec; an older profile comment
about an ffmpeg subprocess is not a reliable description of the current code.

There is also an error-path concern: source lookup/open failure can produce
zero decoded samples, and DecodeData can report that as finished successfully.
That path must be made explicit in an FFIV adaptation, rather than treating an
unavailable decoder or missing source as a successfully decoded empty stream.
This is a source-review finding, not an observed FFIV decode failure: no FFIV
audio decode has run.

Recommended next work is to design the host module/capability contract, isolate
the reusable stateful audio code, fill required API gaps and run behavior tests
with synthetic nonzero audio and explicit unsupported/error cases. Select a
real guest-data decoding path before enabling codec-module availability. Then
integrate loader state and test the actual queued requests. Do not return zero
or already-loaded merely to let SoundMain advance past unsupported modules.
Actual game-code inspection shows the state-one request path keeps a request
pending after an ordinary zero result and changes it to state three after
0x80111102 (already loaded). Duplicate-load state needs explicit tests; an
always-zero loader would not even complete the observed request protocol.

No loader, mixer, codec or playback implementation is added here. No firmware
PRX, game asset, generated body or profile code is committed. The current pinned
framework is not a ready-to-use FFIV audio solution. This does not assess future
upstream revisions. Guest asset IO, audio output, rendering and the title screen
remain unproven and incomplete.

Local dependency check: `scripts/Test-AudioCodecToolchain.ps1` compiles a
separate inventory program with the existing Windows compiler and the profile's
present import libraries/DLLs. Linking and DLL execution work. The library
reports FFmpeg 7.1 and LGPL 2.1-or-later; ATRAC3+ is available and its context
can be allocated/freed. ATRAC3 is unavailable in this supplied build. No stream
is opened and no PCM is decoded, so this does not validate a game audio format.

The first inventory probe required both decoders and stopped on missing ATRAC3.
It was extended to report both capabilities; native status two now explicitly
means partial codec availability and is retained in the printed result. It does
not qualify the loader/backend as ready. The actual FFIV asset codec remains
unidentified. Evidence: local/reports/audio-codec-toolchain-check.log. No new
library download or install was needed for this inventory, and the FFIV host
still does not link these libraries. No binaries were copied or committed.

Follow-up: the [module/decoder work](module-contract-review.md) now confirms
that this dump's private disc-menu SND0.AT3 decodes as ATRAC3+ through a bounded
memory-only backend, without the VCS host-file lookup. In-game archive formats
remain unknown. PSP ATRAC ABI/streaming and SAS support are still not linked;
no game module provider is registered and AVCODEC availability stays refused.
The private SND0 follow-up also exposes a concrete parser limitation: its
format tag is FFFE and block alignment is 280 (0x118). The pinned VCS parser's
block-align >=0x180 ATRAC3+ heuristic would classify it differently. Actual
new memory decoding identifies and decodes it as ATRAC3+. This is a static
comparison against observed sample metadata, not an executed VCS compatibility
test or proof of the in-game archive formats. Avoid that bitrate/size heuristic
in the FFIV decoder ABI adaptation.
Follow-up: an isolated [stateful PCM mixing stage](sas-pcm-review.md) now passes
real sample-value, loop/pause, raw-bus, saturation and transactional failure
tests. It deliberately requires explicit envelope input and adds no PSP SAS
imports/provider. VCS fallback ADSR ramps/effects are not treated as verified
PSP behavior. Native module availability and the current AVCODEC stop remain
unchanged; full SAS/ATRAC ABI work is still required.

Follow-up: [bounded VAG decoding](sas-vag-review.md) now feeds the staged mixer
and passes predictor, loop/history, EOF and late-error rollback tests. This
does not enable a PSP SAS provider. Envelope timing, pitch, effects, control
ABI and audio output remain missing; the native AVCODEC refusal is unchanged.

Follow-up: an isolated [envelope backend](sas-envelope-review.md) now passes
selected published curve/key-on/key-off height checkpoints and state/error
checks. It remains separate from source ownership and PSP controls. Review
also identified missing staged envelope/gain quantization parity in the
existing direct-product mixer; do not claim PSP render compatibility from its
numerical tests. No module availability or native checkpoint has advanced.
Follow-up: [owned-envelope voices](sas-voices-review.md) now coordinate real
PCM/VAG sources and envelope state transactionally. Thirty-two mixed voices,
pause/release/EOF, split grains and late failure/retry are tested. PSP control
ABI, source prefetch/pitch and quantization parity remain unresolved. This
still registers no module provider and does not advance the native game stop.
Follow-up: [staged sample quantization](sas-quantization-review.md) replaces the
single-product mixer and preserves fractional effect sends until output. New
signed numeric tests and all existing audio regressions pass. This aligns with
inspected PPSSPP arithmetic but does not establish full PSP hardware parity.
The six VCS binding gaps are now named in that review. PSP core/control ABI,
packed/masked envelope controls, pitch/source timing and other services remain
incomplete; no game provider is registered and the native gate is unchanged.
Follow-up: [packed/masked envelope controls](sas-envelope-controls-review.md)
now translate SimpleADSR and update selected live parameters transactionally.
Tests cover all low words independently, masked validation and actual PCM/VAG
behavior. PSP default/core/error/argument and paused key-off semantics still
need an adapter; the backend is not a drop-in service implementation. No game
provider or native checkpoint changes.
Follow-up: the [core/query adapter review](sas-core-services-review.md) found
the pinned VCS init clears only 64 bytes while the SDK core occupies 3616.
Private Media Engine pointers/defaults remain unverified. The new isolated
adapter gates valid init on a real layout implementation; no production one
is supplied. Runtime-dispatch tests use marked synthetic layouts for exact
commit/query/lifetime tests. No game binding/provider or native progress.
Follow-up: [actual game init investigation](sas-game-init-review.md) finds
24 direct SAS call sites covering 18 of the 27 imports, and traces the static
512-frame initialization caller chain. An isolated recompiled wrapper verifies
real argument placement, missing-layout refusal and error/guard return paths.
This narrows interface priorities; it does not prove other imports unused,
resolve opaque guest layout or enable a provider. The normal boot stop remains.
Follow-up: [core reference audit and AOT guard](sas-memory-audit-review.md)
provide evidence for investigating an API-managed opaque core. Static encoded
pairs only construct its base, but reused low halves/computed aliases remain
unresolved. The isolated init probe now catches direct scalar core access,
including a verified actual-AOT positive control. This is not protection of
the full boot corpus or permission to bypass layout/module gates.
Follow-up: [the guarded wrapper cluster](sas-wrapper-guard-review.md) now covers
18 entry points and 21/24 direct call sites across 46 controlled scenarios.
No tested prefix/guard path accesses opaque core bytes. Mode-query responses
are explicit test fixtures; other operations halt without fake DSP success.
This supports further host-core work but does not enable layout/module gates
or establish whole-game opaque-core safety. The normal boot stop is unchanged.
Follow-up: [the guarded host-core experiment](sas-host-core-review.md) now lets
the actual isolated init wrapper finish using reference-based host defaults,
without guest firmware pointers or fabricated init/query returns. Real control
handlers persist state and synchronize with a synthetic live source fixture.
The experiment needs an explicit compile-time/run-setup opt-in and the reviewed
core guard. It is not installed in normal boot, whose layout/module gates and
AVCODEC checkpoint remain unchanged. Playback/render/effects and codec work
are still incomplete.

Follow-up (2026-11-15): bounded VAG source/key/pause service bindings now pass
isolated guarded game-wrapper tests. Render/timing/output, PCM setup, active
replacement and release retrigger remain gaps. Normal boot is unchanged.
See [VAG playback review](sas-playback-review.md) for evidence and limits.


Follow-up (2026-11-15): guarded VAG key-on during release now restarts actual
decoder/envelope state and repeats tested PCM. Active replacement, PCM setup
and render/timing/output remain gaps; normal boot is unchanged. See
[release restart review](sas-release-restart-review.md).


Follow-up (2026-11-15): identical VAG setup now preserves full decoder/envelope
state during playback, pause, release and EOF. Changed active sources remain
unsupported; normal boot is unchanged. See
[identical-source review](sas-source-identity-review.md).


Correction (2026-11-15): automatic release no longer implies key-off. The mixer
tracks held-key state explicitly, with actual-wrapper regression coverage.
See [key-state review](sas-key-state-review.md). Normal boot is unchanged.


Follow-up (2026-11-15): established VAG sources can change while keyed, paused
or releasing without resetting the envelope/gains. Startup handover remains
blocked; normal boot is unchanged. See
[active-source review](sas-active-source-review.md).


Audit (2026-11-15): PCM is imported but has no direct caller in the reviewed
scan; indirect use remains unresolved. Render callers hold a lightweight mutex
through mixing, then query envelope heights. SAS job completion/scheduling is
not implemented; see [render contract review](sas-render-contract-review.md).


Follow-up (2026-11-15): an exclusive diagnostic render job now stages real
samples/voice state and tests guarded completion/cancel. Caller/deadline/lock
are explicit fixtures, not PSP scheduler integration. See
[render-job review](sas-render-job-review.md). Normal boot is unchanged.


Follow-up (2026-11-15): actual lower FFIV render/mix wrappers now complete real
staged output and resume through AOT epilogues under explicit test dispatch.
Outer mutex callers and PSP scheduling remain absent; normal boot unchanged.
See [render-resume review](sas-render-resume-review.md).


Follow-up (2026-11-15): actual outer callers now pass registered lock/render/
unlock/height-copy tests with explicit manager/thread/timing fixtures and
inactive control rows. Ordinary uncontended lock import is modeled; waits
remain unsupported. See [outer-render review](sas-outer-render-review.md).


Follow-up (2026-11-15): an exclusive single-thread sound-event adapter now
models waiting, virtual expiry and checked resume using ThreadServices. The
AOT outer probe creates/starts its worker through modeled PSP imports. 400us
latency remains a test policy; no default latency or normal binding exists.
See [idle-render review](sas-idle-render-review.md).


Follow-up (2026-11-15): opt-in unity VAG timing now uses a pinned reference
model for explicitly supplied 222/222/111 clocks, with pending policy-identity
guards. This is not locally measured hardware timing or normal-game clock
provenance. See [timing review](sas-vag-timing-review.md).


Audit (2026-11-15): actual game clock requests come through a parameter-driven
wrapper. Equal CPU MHz skips the setter and does not prove PLL/bus; captured
requests are not completed transitions. No normal clock provider added. See
[clock-provenance review](power-clock-provenance-review.md).


Follow-up (2026-11-15): the actual recompiled command dispatcher selects the
clock handler through an unmodified relocated table for command 0x80. Command/
argument data remain fixtures; normal clock provenance is still unresolved.
See [indirect dispatch review](power-dispatch-review.md).

Follow-up (2026-11-15): the native AOT command loop now fetches a synthetic
clock/end stream and dispatches through the original relocated tables. All
28 isolated branch cases pass. Actual script data and normal clock provenance
remain unknown; no normal provider or successful clock transition added. See
[command-stream review](power-command-stream-review.md).
Follow-up (2026-11-15): actual built-in boot script data now yields a literal
333/333/166 clock request through the native AOT decoder and command loop in
an isolated probe. Current CPU and allocation context remain fixtures; the
transition is captured, never completed. The 222 MHz sound estimate remains
opt-in and does not cover this request. See [boot-script review](boot-script-clock-review.md).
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