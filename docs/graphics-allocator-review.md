# Original graphics allocator registration and configuration

The `-GraphicsAllocatorConfig` profile contains306 AOT bodies/217 import wrappers.
Six additional original SDK routines were inspected and selected, including
their delay slots:

| Routine | Address | Bytes |
| --- | --- | --- |
| Allocator/free hook setter | 08A100E8 | 0x44 |
| Alternate allocator/free hook setter | 08A1012C | 0x34 |
| First configuration wrapper | 08A10248 | 0x3C |
| Second configuration wrapper | 08A10284 | 0x3C |
| Configuration-record writer | 08A10170 | 0x80 |
| Conditional record inheritance | 08A101F0 | 0x58 |

After the verified pool return, original08A100E8 stores actual game hooks
0890D75C/0890D824 into the SDK's default/alternate pointer fields. Original
08A1012C replaces the alternate fields with0890D7C4/0890D860. Final allocator
fields08AF16C0/C4 and free fields08AF16CC/D0 contain those two pairs. These are
native game stores, not registered host replacements. The targets have not been
invoked by this checkpoint. Their original code must be present and tested when
a later allocation/free actually calls them.

The original caller requests slot0 configuration with16-byte alignment and
slot1 with64-byte alignment, both with mode byte0. The two wrappers run their
real prologues, call the original record writer, restore their stack and tail-call
the original inheritance helper. Records begin at08AF16D8 and08AF16FC, stride36.
Each holds allocator/free pointers,16-bit alignment, mode byte and an explicit
configuration flag. The writer sets the explicit flag for two nonnull callbacks.
Inheritance copies only pointer/alignment/mode fields when the destination's
explicit flag is clear; the later explicitly configured slot is preserved.
The independent prediction uses the actual prior flag from its input image,
rather than forcing a particular initial branch. No hook callback, HLE service,
allocation or free is executed in this phase.

The resource initializer now restores its real saved registers and returns to
its global initializer. That caller reaches missing0891C270/RA08907D80. Full
CPU predictions and complete RAM images are checked at both setters, both
wrappers, both record writes, both inheritance calls and the final missing-code
boundary. The earlier constructor/arena/global entry checks still run. Heap
partition/accounting, saved thread contexts, timer counters, ready Main100,
input50868, loader66684, SoundMain contention, latched framebuffer04088000 and
GPU registers/list records remain unchanged. VRAM must stay byte-identical.

Fast302-body `local/reports/graphics-allocator-hooks-first.log` passes at the
configuration boundary;306-body `graphics-allocator-config-first.log` passes at
the actual resource-initializer return and next missing target. Both first
checked runs passed, with no compiler or native-state failure. Removed an unused
prediction-helper argument before the final fresh build; no prediction values
or guest instructions were changed.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsAllocatorConfig
-IsoPath <your-ISO-path>`. Earlier `-GraphicsAllocatorHooks` remains available.
The full latest profile passes all prerequisite suites, fresh306-body/217-wrapper
generation/compilation and actual native diagnostic exit10:
`local/reports/graphics-allocator-config-full.log`. This identifies the verified
next missing-code boundary; it does not establish gameplay or rendering.
Generated game code and private inspection/run receipts remain ignored under
`local/`. CPU execution remains AOT, with no interpreter/JIT fallback. Existing
PSP services/hardware state and zero-charge diagnostic execution timing remain
host models. No rendering, presentation or new host service was introduced.

These checks cover the actual nonnull-hook registration and16/64 configuration
path. Null fallback hooks, other indices/alignments and calling the selected
allocator/free functions are not established by this run. Next inspect and
recompile0891C270: its inspected prefix checks a prior object, allocates a new
one, initializes matrix/float data and calls0891C08C. That body is not executed
here. New manager HLE work in that later stage will need explicitly owned
observations instead of weakening the current no-new-import assertion.
