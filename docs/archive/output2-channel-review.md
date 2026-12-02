# Output2 queue and native reserve prefix — 2026-11-15

Follow-up (2026-11-16): the separate probe now executes the real SDK mutex
and SAS-init chain, preserving the known default SAS layout refusal. The
one-unit checkpoint below is retained as history; current three-unit scope
and context limits are in output2-sdk-chain-review.md.

The actual game initializer 0892C4EC–0892C5B4 increments global 08ACA17C and
requests a 512-frame Output2 reservation at 0892C50C. It then calls SDK setup
08A1E944 with arguments 20/512, followed by additional SDK/channel setup and
callback registration. Those later requirements must not be bypassed to claim
the manager reaches its ready state.

Reviewed the actual pinned reference files
[sceAudio.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAudio.cpp),
[__sceAudio.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/__sceAudio.cpp),
[__sceAudio.h](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/__sceAudio.h)
and [error definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/ErrorCodes.h).
The SRC/Output2 channel has two guest-buffer descriptors. Idle-start completion
allows the first submission to return; a second can wait, while full capacity
rejects a third. Mixing reads the guest pointers later and signals buffer
completion. Gain is channel state used at consumption. These are inspected
emulator semantics, not measured PSP behavior. Timing, resampling and the
shared output families require further review. No external implementation
source was copied into the project.

scripts/output2-channel.hpp is an original, unbound diagnostic state model:

- Supports the game's 512-frame stereo configuration only. Other valid sizes
  stop as unsupported; invalid sizes and duplicate reservation return reviewed
  error values. The reserve high bit is ignored as in the reference.
- Stores at most two validated, aligned main-RAM descriptor addresses. It does
  not copy PCM on submit, write guest memory or report consumption prematurely.
- Returns an immediate result or a typed wait receipt. The first idle-start
  result is 512; a second submission stages a receipt; full capacity returns
  busy. A null pointer can wait without adding a buffer or changing gain.
- Explicit consume(frame_count) reads then-current guest S16 stereo PCM,
  produces owned 32-bit accumulator samples, advances FIFO/cursor state and
  marks a wait ready at a real descriptor boundary. It emits no fabricated
  empty-queue silence, changes no guest bytes, and does not resume a CPU.
- Completion pickup checks the supplied caller/generation/flags and serial.
  Serial numbers persist across release/re-reserve within the channel object.
  Taking a result twice, early or with a stale ticket/context is refused.
- Uses a bounded wide gain product with negative floor rounding. It deliberately
  leaves clipping and device formatting to a future output layer. Later accepted
  gain applies at consumption time, including to earlier queued samples.

This is not a full PSP service. Consumption is frame-driven, with no DMA phase,
sample-rate clock, call-cycle cost, device, thread scheduling or default wait
duration. The supplied caller tuple is not independently checked against
ThreadServices; that belongs in the future adapter. Only one pending caller/
unacknowledged receipt is supported. Active release/wakeup, general cancellation,
cross-family SRC/Vaudio ownership, rate conversion, other lengths/formats and
concurrent host access are explicitly unsupported. Unsupported caller contexts
and invalid guest ranges throw transactionally; they do not imitate the
reference's mutation-before-context-error order or invalid-memory behavior.

The late-read requirement corrects the earlier plan to own PCM at submission.
Guest descriptors remain live until consumption; only the produced accumulator
chunk becomes owned. Windows output must not read these guest buffers from an
unsynchronized device callback. No Windows output is implemented here.

Test-Output2Channel.ps1 compiles with warnings enabled and verifies reserve/
volume/error precedence, first/second/third submission behavior, partial FIFO
consumption, mutation of a not-yet-read sample, canonical RAM aliases, guest
preservation, null waits, wide/half/zero gain, negative rounding, completion
latching, stale receipts and guarded release. Refused-operation comparisons
include all visible queue addresses, serial, receipt and cursor state plus RAM.
Inputs are synthetic signed edge samples, not extracted game assets.

Build-Output2ReserveProbe.ps1 also translates one complete guarded initializer
unit (C8 bytes) from the pinned ELF. It reuses checked boot RAM produced by
Build-AtracManagerContextProbe.ps1, verifies the real manager allocation/defaults
and 101-block/57872-byte heap, then executes the original reserve prefix with
a diagnostic CPU stack. No running thread/lock registries are restored from
that RAM capture; this prefix does not use them.

Initially reservation is unbound: the test verifies the genuine missing import
at 08A2F530, argument512, saved RA0892C514, counter increment and exact prologue
RAM stores. It then enables only an isolated reservation handler backed by the
tested channel state. Resuming that import performs one real reservation and
returns zero without changing guest RAM. Original game instructions proceed
to missing native SDK setup 08A1E944. Exact full CPU/RAM and the empty reserved
queue are checked there. The initializer has not returned, advanced its manager
ready state or run later SDK helpers. This successful narrow reservation is not
a normal output/provider capability and does not enable the blocked worker.

Initial queue and native-prefix runs pass:
local/reports/output2-channel-first.log and output2-reserve-first.log. Final
expanded alias/zero-gain/state checks and full reserve-prefix build pass:
output2-reserve-final.log, with an empty compiler/error log. The main module
build now invokes this suite after generating the checked manager capture.
The unchanged full build chain was not rerun. No dependencies were installed.

Normal host still reaches expected AVCODEC exit ten with full CPU/RAM and held
semaphore intact: output2-native-baseline.log. Main corpus stays 190; the
202-routine worker probe and one-unit reserve probe are separate. No title/frame,
gameplay, saves, actual native output submission or Windows audio. PSP service
and hardware models remain necessary; no CPU interpreter/JIT fallback added.
Game files, captured RAM, generated code, binaries and logs stay ignored.
Nothing published.

Next: review SDK setup 08A1E944 and connect queue wait/completion to validated
ThreadServices/audio events before binding blocking output. Normal source
decoding, multi-thread ownership and module capability integration remain gaps.
