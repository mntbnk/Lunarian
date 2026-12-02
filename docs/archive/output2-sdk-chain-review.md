# Connected Output2/SDK/SAS initialization — 2026-11-16

The reserve initializer's next call, 08A1E944, is not an independent audio
device-ready operation. Inspection confirms it creates a lightweight mutex,
calls the already-reviewed 08A27818 SAS wrapper, then performs further SDK
configuration before publishing its initialized handle. The project already
tested that SAS wrapper in isolation (sas-game-init-review.md); this turn
connects the preceding Output2 and SDK code to the same known refusal.

Build-Output2ReserveProbe.ps1 now generates three complete guarded AOT units:
output initializer 0892C4EC (C8 bytes), SDK initializer 08A1E944 (100) and SAS
wrapper 08A27818 (100). All generated code remains ignored. The normal corpus
stays 190 routines; the separate outer-worker probe remains 202 routines. No
normal module/provider binding is changed.

The diagnostic still loads real checked manager RAM and validates its complete
heap and 512/2048 configuration. It now creates/starts a fresh modeled worker
through actual thread import trampolines. Captured program/heap memory and old
stack ranges are reserved before choosing the new owned stack. The name and
worker are fixtures. UID180 and the new SDK-mutex UID2100 avoid collision with
captured boot IDs; these are diagnostic namespace seeds, not original game
allocations or restored scheduler state. The real module GP is used. Neither
the old running threads nor old host mutex registries are reconstructed from
the RAM capture, and this experiment never resumes the captured boot.

The original reserve prefix first exposes its unbound import and exactly
predicted saved words/counter increment. Its tested isolated reservation
handler then commits one 512-frame channel. The now-present SDK initializer
executes and stops at missing CreateLwMutex (08A2F848), before any mutex success
is supplied. Actual arguments are workarea08AF6DC8, name08AB447C, attributes,
initial count and options all zero. This boundary checks exact full RAM and
native stack saves.

Enabling the existing LwMutexServices creates one real modeled SDK mutex,
with actual name/attributes, host registration and all 32 public workarea bytes
checked. Its current-thread callback derives ownership from the created worker;
no constant fake current-thread result or successful native lock stub is used.

Original SDK instructions then call the complete SAS wrapper. At 08A2F340 the
existing default SasCoreServices implementation stops with
`SAS core guest layout unavailable`. Exact native arguments are core08B08980,
grain512, voices32, stereo mode0 and rate44100. Full CPU is predicted from the
actual instructions, including GP, stack, saved RA, FPU/VFPU and unchanged v0
80420000 (the wrapper's earlier instruction value, not an invented result).

The complete RAM prediction permits only the real counter increment, original
output/SDK/SAS stack-save words, and the newly created mutex's public workarea.
The SAS core and every unrelated byte remain identical. The game SAS flag is
still zero, SDK handle still FFFFFFFF, host core map empty and layout provider
absent. The guarded opaque-core option is not enabled here; no synthetic guest
layout or ME/driver pointers are installed. The channel remains reserved and
empty, the mutex exists but has not been locked, and no clock/wait/scheduling
event is manufactured.

This is partial initialization with retained resources, not rollback or a
ready subsystem. The initializer has not returned or updated manager ready
state. Later SDK helpers, SDK failure cleanup and ordinary service results
after SAS initialization are not established. It cannot justify enabling the
normal AVCODEC/SAS module capabilities. The one-thread diagnostic context also
does not establish normal multi-thread sound initialization.

First full expanded build passes: local/reports/output2-sdk-first.log. Final
namespace/full-CPU checks and retained-queue check pass:
output2-sdk-final.log, with empty compiler/error log. The existing SAS game-init
and memory-guard suite still passes its valid-layout refusal, invalid-grain,
already-initialized guard and positive-control memory trap:
output2-sdk-sas-regression.log. Output2 descriptor tests run and pass as part
of the expanded build. No dependencies installed; no full unchanged module
build chain rerun.

Normal boot still stops at AVCODEC, expected exit ten with CPU/RAM/semaphore
preserved: output2-sdk-native-baseline.log. No title/frame, gameplay, saves,
audio submission or Windows playback. Host PSP services/hardware models remain
required; no CPU interpreter/JIT fallback. Game files, captured RAM, generated
code, binaries and logs stay ignored. Nothing published.

Next: connect the separately tested output queue to validated thread waits and
consumption events, while retaining the SAS/layout and module capability gates.
Any later extension of the guarded opaque-core strategy must keep all executed
game accesses guarded and explicitly stop on unsupported representation use.
