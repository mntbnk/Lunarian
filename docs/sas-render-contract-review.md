# PCM relevance and render contract — 2026-11-15

Follow-up: [exclusive completion model](sas-render-job-review.md) tests staged
output/voice/result commit and cancellation. Actual PSP scheduling and caller
execution remain missing; the diagnostic model is not a render import binding.

This checkpoint changes inspection/build tooling, not sound runtime behavior.
PCM is imported but has no direct call in the reviewed executable scan. Render
and render-with-mix each have a direct game caller. Work should prioritize
their completion/scheduling contract before adding speculative PCM behavior.
Zero direct calls does not prove an import is unused: indirect calls and
runtime reachability remain unestablished.

The hash-checked scanner now emits an inventory of all 27 SAS imports with
direct-call counts, including nine with zero direct calls. It cross-checks
counts against the existing 24-call map, spanning 18 NIDs and 25 executable
sections. The target-address mode now accepts a valid zero-hit result, while
still requiring executable sections; default SAS scanning still requires hits.
The build chain runs the inventory and pins the two render-wrapper caller PCs.
Generated reports and game disassembly stay private under local/.

| Service | NID | Direct service calls | Game caller chain |
| --- | --- | --- | --- |
| PCM setup | E1CD9561 | 0 | Imported stub 08A2F3D8; no direct caller found |
| Render | A3589D81 | 1 | 08A21328 → wrapper 08A2775C → service call 08A277A0 |
| Render with mix | 50A14DFC | 1 | 08A2140C → wrapper 08A277B4 → service call 08A27804 |

Static caller inspection identifies functions beginning at 08A212E0 and
08A213AC. Both check a global state against -1, call 08A22494, lock the
lightweight mutex work area 08AF7F24 with count 1, and invoke their render
wrapper while holding it. After render they clear 08AF7F20 and unlock. On a
nonnegative render return they query all 32 envelope heights into their stack,
then copy selected heights into a table with 0x68-byte rows. This is static
instruction evidence, not a new executed caller or a claim that initialization
of those globals/rows is established. Default inspection reproduces the caller
CSV and private disassembly. Existing wrapper probes cover only the lower
wrapper/import boundary.

The [reference PCM API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
validates a sample count up to 65536 and loop position, resets PCM position and
marks playing without simply calling key-on. Its
[PCM sample reader](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/SasAudio.cpp)
also consults key state. Our explicit configure/start backend cannot be assumed
to implement that ABI by wiring the two calls together. PCM binding remains
missing; no guessed success or error behavior was added.

The [reference render API](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceSas.cpp)
combines mixing, dispatch checks, Media Engine job scheduling and caller wait/
completion. Its timing estimator is reference evidence, not a measured FFIV
deadline. The project scheduler currently models semaphore/sleep/delay/vblank/
UMD waits, but no SAS job completion or shared Media Engine queue. Lightweight
mutex contention also remains unsupported. An immediate successful render
would skip observable waiting while FFIV holds a lock, and could expose wrong
heights to the caller after resume.

Required next implementation contract:

- Validate core, output extent/aliasing, mode, mix gains and supported effects
  before committing any output or voice state. Keep opaque-core protection.
- Define staged job ownership, supported caller/dispatch context, completion
  event and resume behavior, preserving the held mutex and saved CPU context.
- Keep output, decoder/envelope advancement, height visibility and result
  commit ordered consistently. Failed preparation/completion must not partly
  commit; reinitialization, concurrent controls and source-memory changes need
  explicit supported rules or refusal.
- Treat measured/modelled service time separately from audio duration. Output
  buffers at 44100 Hz do not by themselves define PSP job latency.
- Exercise actual caller lock/render/unlock/query ordering before normal boot
  integration. Windows playback is a separate missing output component.

Validation passed without warnings: all-import count reconciliation, positive
render-wrapper target and zero-hit PCM target. Logs:
local/reports/sas-render-contract-inspection.log, sas-render-positive-target.log
and sas-pcm-zero-direct.log. Runtime/source/audio tests were not rerun because
none of their code changed. No full old corpus rebuild for inspection-only
work. The existing build chain now reproduces the inventory/caller checks.

Normal boot remains at the previously verified unavailable AVCODEC gate;
main corpus stays 190 routines, no provider or normal sound adapter enabled.
No title screen, in-game audio or frame is claimed. Game code remains native
AOT with host PSP service models and no interpreter/JIT fallback. Assets and
generated/disassembled game code remain ignored; nothing published.
