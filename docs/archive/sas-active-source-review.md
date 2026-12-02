# Replace an established VAG source — 2026-11-15

The guarded host adapter now permits changed VAG sources on established,
service-owned voices. It restarts only the decoder and source cursor, preserving
current envelope height/phase, gains, key state, pause and playing state. No
key-on is fabricated. Normal boot still does not install the sound adapter.

The [reference source API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
restarts VAG decoding for changed pointer, size or loop mode without resetting
the envelope. We implement this bounded behavior, not a claim of PSP hardware
parity or resampler handover accuracy. No reference code was copied.

The backend stages the current voice and a newly validated decoder before
commit. Identical registration still preserves all state. Changed raw aliases
count as changed pointers and reset decoding. The service validates buffer
ranges and opaque-core overlap first and requires existing source ownership.
An established paused voice can change its source without resuming. A released
voice can change source without becoming keyed again or restarting its fade.

Explicit gaps remain: changed sources during the 33-frame startup hold stop
with the active-replacement backend reason, preserving the full host core/RAM.
Manual sources, type changes and unowned envelopes cannot acquire ownership
through replacement. Ordinary configure_vag still refuses active voices; the
new operation supplies only the narrow reviewed transition. PCM setup, PSP
render/timing, effects/resampling and Windows output remain missing.

Validation uses synthetic encoded data and direct backend rendering:

- Backend cases replace history-dependent VAG with a different predictor-based
  source during keyed playback, pause and a partially progressed release.
  Public status except source cursor, envelope and RAM remain unchanged.
  New negative samples appear immediately at the old envelope/gains, catching
  stale decoded samples/history or a hidden envelope/start-delay reset.
- Invalid index/state/type/ownership, startup, bad alignment, extent and length
  refuse with complete mixer/RAM preservation. An unsupported predictor in a
  registered replacement fails later decoding without committing output/state.
- FFIV's real generated source wrapper accepts length/loop/alias changes in
  release, preserves envelope/key state and still produces the expected fade.
  A different-source pointer during keyed playback produces exact raw-bus
  channel sums with existing gains; paused replacement stays paused. Actual
  startup and manual-ownership refusals preserve host state/RAM.

Initial and strengthened runs passed without warnings; no failing behavior
was suppressed. Logs: local/reports/sas-active-source-first-voices.log,
sas-active-source-first-probe.log, sas-active-source-voices.log and
sas-active-source-probe.log. Existing source identity/key-state/release,
malformed-content and 46 wrapper cases pass. Default adapter and guarded
missing-layout tests pass in sas-active-source-adapter.log and -gated.log.

Normal boot still refuses AVCODEC (expected exit 10), preserving CPU/RAM,
requests and held semaphore: sas-active-source-native.log. Main corpus remains
190 routines. No module provider enabled and no in-game audio/frame/title
screen claimed. Game instructions are native AOT, with host PSP service models
and no interpreter/JIT fallback. Assets/generated code stay ignored; nothing
published. Existing reproducible build chain runs the changed probes; no full
old corpus rebuild for this isolated unlinked addition.

Next: inspect PCM lifecycle and render-service scheduling/output contracts.
Startup handover and resampling remain bounded gaps. Genuine codec/module
providers and broader guarded coverage are still needed for normal boot.
