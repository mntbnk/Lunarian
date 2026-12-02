# Separate held key from envelope phase — 2026-11-15

Review found a real defect in the isolated sound adapter: it inferred key state
from whether a playing envelope was in release. The envelope can enter release
automatically from sustain without an explicit key-off. At that boundary the
old handler wrongly accepted duplicate key-on, and could reject a valid key-off.

The [reference key API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
checks held-key state separately from pause and playback. The
[reference mixer](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp)
clears that state when playback completes. This informs the correction; no
reference implementation code was copied and no new PSP capture is claimed.

The mixer now owns an explicit keyed status bit. Start/restart sets it;
successful explicit release clears it; immediate stop, source EOF and envelope
completion clear it. Automatic envelope phase changes and pause preserve it.
The service checks this bit, and release-restart also refuses a still-keyed
voice. State is staged with the existing voice/core transaction, so failures
cannot partly clear or set the key. Source setup resets it on a new inactive
voice; identical setup preserves it with all other state.

The regression uses actual generated FFIV source/key wrappers and real host
services. Synthetic rates arrange an automatic sustain-to-release transition
on the last frame of a 64-frame render. Before the fix this test failed at the
duplicate-key result check: local/reports/sas-key-state-before-fix.log. After
the fix, duplicate key-on returns 0x80420016 without changing the host core or
RAM, explicit key-off succeeds, and release restart succeeds. Automatic
completion clears both playing/key state and allows a fresh start.

Separate backend tests check the live automatic-release boundary, refusal with
full-state/RAM preservation, pause preservation, explicit off/restart, immediate
stop and finite-source EOF. Existing release restarts, source identity,
predictor continuity, malformed-content rollback and 46 wrapper cases pass.
PCM mixing, quantization, default-policy adapter and guarded missing-layout
regressions pass without warnings. Logs under local/reports/:
sas-key-state-voices.log, -probe.log, -pcm.log, -quantization.log, -adapter.log
and -gated.log. No failing check was suppressed.

Normal boot remains at unavailable AVCODEC, expected exit 10, with CPU/RAM,
requests and held semaphore preserved: sas-key-state-native.log. No sound
adapter/provider is installed in normal boot; main corpus stays 190 routines.
Tests still use synthetic sound data and direct backend rendering. Changed
active sources, PCM setup, PSP render/timing, effects/resampling and Windows
audio output remain incomplete. No in-game sound/frame/title screen or
interpreter/JIT fallback is claimed. Private assets/generated code remain
ignored; nothing published. No full old corpus rebuild for this isolated
unlinked correction; the existing build chain includes the regression tests.

Next: use the corrected key state when reviewing changed-source and PCM
lifecycle. Genuine codec/module services and broader guarded coverage remain
necessary before normal-game integration.
