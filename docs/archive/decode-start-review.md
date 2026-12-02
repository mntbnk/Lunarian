# Decode startup object construction — 2026-11-14

`scripts/Build-DecodeProbe.ps1 -IsoPath '<your ISO path>'` rebuilds/runs the
preceding media/startup regression chain, then derives a separate 156-routine
AOT corpus. Three routines were inspected through their complete returns:

| Diagnostic label | Address | Bytes |
| --- | --- | --- |
| Decode thread entry | 0x08932BA4 | 0x50 |
| Decode state initializer | 0x088FB818 | 0xA0 |
| Decode state constructor | 0x088FB76C | 0xAC |

These are analyst labels based on the thread and inspected calls, not recovered
debug symbols. The Decode name does not establish support for a particular
codec or media pipeline. Generated code stays in ignored local/decode-probe/.

The --decode-start mode reaches the same eighth thread switch as the original
drive-wait mode. It verifies Decode's initial CPU, Disc's actual wait, all five
paused stacks/contexts and the old heap before executing the translated entry.
The original 153-routine modes retain their untranslated-Decode checkpoint.

Real game code then uses previously translated manager, base-object and pool
helpers to allocate/construct a 0x34-byte requested object, a pool descriptor,
storage for eight 0x10B0-byte records and a bitmap. The constructor assigns its
vtable and one new serial ID; the initializer stores the object pointer at
0x08AC96D8 and copies the source value from 0x08AC96DC into the object. The pool
bitmap is zero, so none of its record slots is checked out. This is allocation
and object construction, not decoding work.

| New allocation | Allocated payload bytes |
| --- | ---: |
| Decode object | 64 |
| Pool descriptor | 32 |
| Record storage | 34192 |
| Bitmap | 16 |

The independent manager traversal validates all list links, bounds, partition
coverage and accounting. Used payload grows by 34304 bytes, from 57872 to 92176;
manager block count grows from 101 to 105. Every earlier used allocation's
payload is captured before execution and compared byte-for-byte afterward.
Headers/list links may legitimately change; previous object payloads do not.
New allocations must be distinct, correctly sized and outside that old set.
The descriptor's span/stride/count, bitmap, object fields, serial increment,
vtable 0x08AF1FCC, saved frames, argument registers and restored allocation-mode
flag are checked separately.

The actual initializer next calls 0x0892FF50, which remains untranslated. Its
inspected body appears to lazily initialize a shared root at 0x08ACA1D0 and
insert an object; "registration" is an inference from those operations.
Native execution stops before that body runs:
No recompiled function registered at 0x0892FF50, RA 0x088FB8A0,
SP 0x09FC8EA0, UID 0x104. The new object pointer is passed as actual arguments;
the shared root remains unchanged. Construction has not established completed
registration or working Decode processing.

Tests also check preserved live callee registers/vector state, all five full
paused stacks/contexts, unchanged thread contexts/states/deadlines/ready queue,
eight switches, queued Disc notification, pending activation at 4000, virtual
time zero and Main readiness still zero. No service implementation or fallback
was added for these routines; their game logic executes as AOT code. Existing
bounded PSP memory/synchronization/scheduling/media service models are still
required. No interpreter/JIT, filesystem activation/completion, asset read,
rendered output, audio, title screen, gameplay or saves is claimed.

Next: translate/review the actual shared-object registration body and validate
its new links/allocations before following Decode's remaining startup path.
Keep Disc's non-CB wait and pending notification intact; do not turn the new
object pointer into a synthetic startup-success result.
