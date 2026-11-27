# Native GU reset and event-flag creation — 2026-11-27

The later [idle callback-registry checkpoint](ge-callback-review.md) continues
past this review's reproducible registration boundary to list submission.

## Reproducible checkpoints

Run `scripts/Build-AvcodecLoadProbe.ps1 -GuStateReset -IsoPath '<own ISO>'`.
This extends the previous GE corpus to 244 AOT routines and 217 import wrappers
by adding the complete original helper 0x08A0FF1C/0x10C. The final return delay
slot at 0x08A10024 is included; the next function at 0x08A10028 is excluded.
The framework revision and private ELF/ISO hash checks remain unchanged.

The native reset passed at the unbound CreateEventFlag import, PC 0x08A2F7D8,
RA 0x08A0E9B8, SP 0x09FABE40, worker UID 0x109. Exact checks cover all CPU
state, complete main RAM and complete video RAM, including reserved holes that
must remain unchanged. Evidence: local/reports/gu-state-reset-first.log.

The reset's signed loop decrements an initial counter of four before testing its
back edge. It therefore writes **five** context records, not four. Records begin
at 0x08AF61CC with stride 0xFC. The original instructions set dimensions 480/272,
per-context defaults and sentinel values, and clear the callback state words at
0x08AF6150/54. They preserve the backed EDRAM pointer at 0x08AF6194 and leave
the initialization flag at 0x08AF6180 clear. The observer predicts these effects;
it does not implement the helper or write guest memory.

`-GuEventFlagCreate` uses the same corpus and enables a narrow stateful kernel
service. The game's own caller requests `SceGuSignal`, attributes 0x200,
initial bits **1**, and null options. This binary's value is authoritative;
the newer PSPSDK reference initializer uses a different initial pattern.

## Creation service and limits

EventFlagCreationServices retains each flag's name, attributes, initial/current
pattern and zero waiter count. Each successful creation gets a distinct retained
UID. The range 0x6000..0x6FFF is this diagnostic host's allocation policy, chosen
to avoid its existing thread, mutex, semaphore and callback ranges; it is not a
claim about hardware UID values. It changes only the return register and host
object state. It writes no guest memory and performs no guest heap allocation.

Supported creation attributes are zero and 0x200 (multiple-waiter permission).
Names are read through checked guest mappings and truncated to 31 bytes.
Unsupported options, attributes, invalid name ranges and exhausted/corrupt UID
state stop explicitly before changing objects or returning success. These stops
are diagnostic boundaries, not complete PSP error-code behavior. Wait, wait-CB,
set, clear, poll and delete are unbound. No waiter or signaling behavior is
claimed, and no service-cycle charge has been established.

Behavior was checked against the pinned primary
[PPSSPP event-flag implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceKernelEventFlag.cpp).
No reference implementation source was copied or linked. Its broader attribute
and option behavior is not claimed by this narrower service.

`scripts/Test-EventFlagCreate.ps1` passes retained object/pattern/UID checks,
mapped name aliases, long-name truncation, complete CPU/main-RAM/VRAM checks,
atomic refusals at memory/UID boundaries, handler lifetime and an unbound wait.
The first test compile failed because its memory helper did not exist and one
multi-variable auto declaration mixed different types. Both test-code errors
were corrected; the service body did not require a workaround. Evidence:
local/reports/event-flag-create-tests-first.log and
local/reports/event-flag-create-tests-fixed.log.

## Next integration boundary

The full native `-GuEventFlagCreate` checkpoint passed with the expected missing
GE import at the boundary below. Creation entry/return, retained host object,
original UID publication, descriptor stores and final full CPU/main-RAM/VRAM
state all matched. Evidence: local/reports/gu-event-flag-create-first.log. The
build runs the earlier utility, storage, input and scheduling suites plus the
EDRAM and event-flag tests. Earlier heap/object/context checks also pass; time
remains 16684 us with the 16800/17684/41684 deadlines unchanged. Intentional
native exit code 10 denotes this checked stop, not ordinary game completion.

Standalone header checks pass with and without service macros under the usual
compiler warnings. The first direct include exposed a missing iostream include
previously supplied by the parent translation unit; the header now includes its
own dependency. No native runtime failure occurred in these two checkpoints.

The native caller after creation stores the UID at 0x08AF617C and builds a
16-byte GE callback descriptor on its stack. The signal/finish entry points are
0x08A0FE68/0x08A0FEE8, each with argument 0x08AF6150. The next call is GE
SetCallback (NID A4FC06A4), PC 0x08A2F670, RA 0x08A0E9F4. This profile leaves
it unbound. Supporting registration will require retained descriptors and a
real, tested path from GE signals/finishes into scheduled guest callbacks;
returning a callback ID alone would not establish that path.

Graphics services and memory remain PSP compatibility work. The reset and its
caller execute as compiled game code, with no interpreter or JIT fallback.
No GE display list or renderer is exercised here. The VCS renderer reuse
assessment and its unresolved integration requirements remain in
[the GE backend review](ge-startup-review.md).
