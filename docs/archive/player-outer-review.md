# Native inactive-source output boundary — 2026-11-15

The live player-construction experiment now includes complete outer processing
0892BB30 (310 bytes), source status 08929CA4 (38), post-processing 0892B818
(318), source controls 08929D2C (88), volume processing 0892B414 (D4) and SDK
volume wrapper 08A1F3B8 (70). All six new bodies pass the opaque-SAS memory
guard, alongside the previous six player units. The diagnostic corpus is 202
routines; the normal boot corpus remains 190. No new normal binding is enabled.

The same real boot allocator/player/mutex/worker creation runs first. Read-only
dispatch and chained-call observers verify the previous exact worker-entry
CPU/RAM boundary without replacing or skipping its now-present outer routine.
Post-dispatch and post-chain observations cover returns in either execution
mode. The observations do not write guest state, return service results or
advance time. Scoped cleanup clears them when this dedicated experiment ends;
the original boot call chain is never resumed.

This worker has no loaded ATRAC source: player +E4 is zero, decoder ID +38 is
FFFFFFFF, and the real source-control record is clear. The actual path:

1. Looks up source zero and reads its stop flag under its real kernel mutex.
2. Locks the player, calls the original fill routine on 2048 bytes of its
   allocator-owned ring, and increments the grain budget to one.
3. Unlocks, reads the real source-control record and enters post-processing.
4. Consumes that budget back to zero and advances ring index zero to one.
5. Computes volume and selects the single-player/mode-zero output branch,
   setting player +E5 to one.
6. Releases source/player locks and reaches the real blocking output import.

Observed call counts are exactly one outer call, fill, post-process, control
query, volume routine, SDK volume wrapper/return and audio-output attempt.
There are zero DecodeData calls. The cleared initial ring is an actual game
inactive-source path, not a host placeholder for missing decoding. It is not
evidence of music playback or audible output.

At 08A2F538 execution stops with
`Missing HLE import sceAudio::0x2D53F36E`. Native arguments are volume 8000 hex
and the first allocator-owned ring section, with RA 0892BAD0 and stack depth
96 bytes below initial worker SP. Full CPU/RAM remain identical to the observed
import-entry snapshot; no output result, queue operation or completion is
fabricated. The missing service has not blocked the modeled thread or consumed
virtual time because no service handler exists yet.

The SDK wrapper's own observed return is 80450001 because its real global
handle field 08AF182C is FFFFFFFF. The game-generated code returns this value;
no host helper substitutes it. The caller's r17 instead contains computed
volume zero. Its later branch/delay-slot code selects argument 8000 for this
mode, independently of the wrapper error. This distinction matters: the
observed argument is not a successful channel configuration or proof that
the caller handles the SDK error correctly.

The exact non-stack RAM prediction permits only ring index +20 changing to
one and mode marker +E5 changing to one. A 256-byte native stack scratch region
is excluded from that prediction; stack residue is not fully asserted. Both
source kernel-mutex and shared lightweight-mutex ownership/counts are checked
unlocked. Heap usage, virtual time, pending factory context and uncommitted
game thread-table UID remain intact. The post-process/outer routines have not
returned past the unimplemented output call, and the parent factory is still
parked.

The build reproduces explicit relocated-call maps: reserve 08A2F530 is called
at 0892C50C, and output 08A2F538 at 0892BAC8 (one explicit call each; indirect
calls/reachability remain unproved). Inspection of 0892C4EC shows the reserve
argument 512. That initializer has not executed in this experiment. The actual
[pinned audio reference](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAudio.cpp)
identifies the output NID as Output2 blocking and treats it as a queued SRC
channel operation with call cost, busy/error handling and blocking semantics.
Its reserve operation establishes a stereo channel and sample count. These
are emulator-reference semantics, not PSP hardware measurements. Proper
reservation/lifetime, deferred guest-buffer reads, queue capacity, waits, consumption
and timing still need review and implementation before any normal output
provider or Windows sink is enabled.

Development failures were test predictions, retained in private logs: the
first RA assertion used the delay-slot address instead of jal+8; another
mistook r17 for the SDK return; an observer initially covered only chained
returns, missing the actual outer-dispatch return; the first RAM prediction
omitted the native +E5 marker. Disassembly and actual boundary observations
corrected these assertions, rather than weakening them to accept arbitrary
state. Final checks keep exact RA, SDK result, volume register and marker.

The fresh complete 202-unit build passes with the previously recorded 79
existing harness/generated-code warnings: player-outer-reproducible.log and
player-outer-reproducible-errors.log. Final added budget-boundary assertion is
verified by a harness-only rebuild/relink against that unchanged AOT object:
player-outer-final-build.log and player-outer-final.log. The harness has eight
existing service/harness warnings, none from the new check code. Other debug
logs begin player-outer- under ignored local/reports/.

Normal baseline remains AVCODEC exit ten with CPU/RAM/semaphore preserved:
player-outer-native-baseline.log. The unchanged full module build chain was
not rerun. No title/frame, gameplay, saves, actual audio submission or Windows
sound. Host PSP services/hardware models are still required; no CPU interpreter
or JIT fallback. Game files, generated game code and logs stay ignored; nothing
published.

Next: review the real Output2 reserve/setup path and design a bounded channel
queue/wait model, retaining explicit failure for unreserved or unsupported
operation. Loaded-source decoding, control variants, shared-ME/mixer timing
and normal multi-thread/module integration remain separate gaps.

Follow-up: output2-channel-review.md records the bounded frame-driven queue
and native reserve prefix. Early PCM copying at submission was rejected after
inspecting the reference's deferred guest-memory reads. Normal output remains
unbound; a successful isolated reservation does not complete SDK initialization.
