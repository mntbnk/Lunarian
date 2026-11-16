# Controller sample-buffer component — 2026-11-16

Run `scripts/Test-ControllerSamples.ps1`. The existing ControllerInput native
build now runs this suite as a prerequisite. This increment adds a separately
tested buffer component; no controller read/peek HLE is bound and the game does
not consume fixture input.

## Contract and evidence

Re-inspected pinned PPSSPP [sceCtrl.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp)
for initialization, history overflow, newest-sample selection, read consumption
and peek preservation. No reference implementation copied or linked; hardware
parity remains unproved. The sample byte representation follows the controller
ABI inspected in the [previous review](controller-input-review.md).

ControllerSamples holds64 historical records, with at most63 unread after
overflow. A read selects the newest available records up to the requested count,
in chronological order, discarding older unread records when committed. A peek
selects the latest requested historical records and preserves unread state.

Construction requires an explicit initial input and virtual time. The model
fills historical slots from that seed and marks one record unread, following
the inspected reference initialization. This is a declared initialization
policy, not a claim that a physical input device was observed. Only unit tests
construct this component for now; there is no silent seed in the native game.

Each subsequent record requires a supplied input and strictly later64-bit
virtual time. The record timestamp stores the low32 bits; scheduling time does
not wrap with it. Append uses shared ControllerConfigServices state, so the
actual sampling-mode HLE changes future records between centered digital axes
and supplied analog values. Unsupported periodic/invalid configuration refuses
append. This does not generate sampling events or observe a PC device.

Preparing a transfer is read-only. A future HLE can preflight its destination
before committing consumption. Transfers from another queue, stale transfers
and repeat consuming commits fail without advancing the read head. An empty
read indicates that a real wait is needed and cannot be committed as success.
Counts0 and above64 are outside this component's supported contract. There are
no guessed PSP error codes. Peek retains the reference-style seeded history.

Serialization explicitly emits16 little-endian bytes: timestamp, raw button
bits, axes and zeroed reserved bytes. PSP user-button masking and negative-read
conversion belong to the future HLE publication layer; neither is claimed here.

## Tests and remaining integration

Warning-enabled tests cover partial reads, selecting newest samples, seeded
historical peeks, read-head preservation, overflow after200 appends, empty-read
wait indication, stale/cross-queue transfers, size refusals, shared state
lifetime, live analog/digital setter changes, explicit byte layout,32-bit
timestamp rollover and refusal of backwards64-bit time. Caller-supplied input
records are fixtures only.

The first test compilation failed because the script omitted the bundled tools
directory from PATH, leaving the assembler undiscoverable. Added the same
scoped PATH setup/restoration used by other build scripts. The corrected tests
pass. Logs: local/reports/controller-samples-first.log and
controller-samples-final.log; the extended suite and native regression are in
controller-samples-native-regression.log.

The next work is the timed sampling source and controller wait/wakeup contract,
then validated guest publication. The component currently advances no clock,
parks or wakes no threads, writes no guest RAM and supplies no real PC input.
The existing native import stop remains deliberate. No framework patch,
dependency, interpreter/JIT fallback or publication was added.
