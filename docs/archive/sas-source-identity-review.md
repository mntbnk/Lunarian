# Identical VAG setup preserves playback — 2026-11-15

Follow-up: [established VAG replacement](sas-active-source-review.md) now handles
changed active sources after startup, preserving the current envelope. Earlier
changed-source refusals below describe the identity-only checkpoint.

Repeating an adapter-owned VAG source registration with exactly the same raw
pointer, byte length and loop flag now returns successfully without resetting
the decoder or envelope. Previously active repeats stopped, and inactive
repeats reset state. This applies while inactive, awaiting startup, playing,
paused, releasing or ended. It does not restart EOF or revive a release.

The [PPSSPP source API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
only restarts VAG decoding when type, pointer, length or loop mode changes.
We model the unchanged case; this is reference-based behavior, not a new PSP
hardware capture. No reference code was copied. Raw pointer identity remains
intentional: canonical aliases are valid source addresses but have not been
demonstrated equivalent for this API's reset decision.

The backend records its configured loop flag and exposes a nonmutating source
identity check. The service validates arguments/range/core overlap first and
requires existing adapter ownership before returning success. It cannot adopt
an identical manually configured backend voice. Changed active pointers,
lengths and loop settings still stop unchanged, including mirrored pointers.
Only identical setup is supported here; changed-source playback semantics and
resampler/history interactions remain unresolved.

The guarded probe calls FFIV's real source wrapper in all six states above and
compares the complete host core map and exact RAM/stack changes. A separate
predictor-dependent case advances into a partially buffered block, repeats the
setup, and compares the next 64 frames on all four output planes and complete
hidden state with an uninterrupted control. Changed length/loop/alias and a
manual active fixture refuse without state/RAM mutation. Existing key/release,
EOF, malformed-content and 46 wrapper scenarios remain passing.

Initial cases passed. Strengthening the test caused a compile error from a
negative value in an unsigned guest-register argument list; corrected it to
its explicit 32-bit representation. The failure remains recorded in
local/reports/sas-source-identity-compile-failure.log. Final strengthened probe
passes without warnings in sas-source-identity-probe.log. Voice, default adapter
and original guarded missing-layout tests pass in sas-source-identity-voices.log,
sas-source-identity-adapter.log and sas-source-identity-gated.log.

Normal boot remains at the unavailable AVCODEC gate (expected exit 10), with
CPU/RAM, pending requests and held semaphore preserved:
local/reports/sas-source-identity-native.log. No adapter/provider enabled in
normal boot; main corpus remains 190 routines. Render tests use synthetic
encoded data and call the backend directly. PCM setup, changed active sources,
PSP render/timing, effects/resampling and Windows audio output remain gaps.
No in-game audio or title screen, no interpreter/JIT fallback. Game assets and
generated code stay ignored; nothing published. Existing build chain runs the
changed probes; no full old corpus rebuild for this isolated unlinked change.

Next: changed-source and PCM lifecycle need further evidence before integration;
genuine codec/module support and broader guarded coverage remain necessary.
