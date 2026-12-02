# Idle GE callback registration — 2026-11-27

The later [state-list checkpoint](ge-state-list-review.md) processes the first
initialization list and advances to ListSync. The profile below remains a
reproducible unbound-enqueue boundary.

## Scope and reproduction

`scripts/Build-AvcodecLoadProbe.ps1 -GuCallbacks -IsoPath '<own ISO>'` extends
the previous event-flag profile with a narrow, idle callback registry. The
corpus remains 244 AOT routines and 217 import wrappers. No guest routine is
replaced by a host implementation and no observer writes guest state.

GeCallbackServices copies the four-word descriptor (signal function/argument,
finish function/argument) into a retained slot. It allocates the first unused
slot in a 16-slot table, returning zero for the first registration. Later edits
to the guest descriptor do not alter the registration. Null handlers are
accepted; nonnull function addresses must be aligned and mapped. Descriptor
alignment/ranges, unsupported entry addresses and full capacity cause explicit
diagnostic stops before slot allocation or success. These diagnostic refusals
are not a complete implementation of PSP error returns. The host service
changes only v0 and retained host state, preserving main RAM and VRAM.

The slot count, descriptor-copy semantics and lowest-free ID policy were
cross-checked against the pinned primary
[PPSSPP GE source](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceGe.cpp).
The local framework's VCS implementation was also inspected: it retains the
descriptor in its callback table and uses it when building guest invocations.
Its monotonic IDs and integrated async worker are not imported into this host.
Framework provenance guidance was read; no reference source was copied or
linked. Only behavior was used to write this independent registry.

Registration does **not** establish interrupt delivery. The table is ready to
be consumed by a future list executor, but list enqueue, synchronization,
callback unregistration and delivery are unbound. No callback is invoked merely
because it was registered. Registering idle descriptors does not require or
prove GPU execution. No cycle-accurate timing claim is made.

## Guest callback requirements

The game's descriptor uses signal entry 0x08A0FE68 and finish entry 0x08A0FEE8,
both with argument 0x08AF6150. Complete bodies were inspected from the private
ELF (signal 0x80 bytes; finish 0x34 bytes), including their branch tails.

The signal body masks its token to 16 bits, writes a token-ring entry, advances
the counter at argument+0x28, optionally calls the user handler at argument+0,
then calls SetEventFlag with the retained UID at argument+0x2C and bits 1.
The finish body masks its token and optionally calls the handler at argument+4;
its third callback argument becomes the user's second argument. The initial
reset clears both user-handler pointers. The ring/counter, event-flag state,
interrupt context, callback third argument and interrupted-worker restoration
will all need tests before delivery is enabled. These two callbacks are still
untranslated in this profile; registration itself does not dispatch them.

Private disassemblies stay ignored at local/reports/ge-signal-callback-disassembly.txt
and ge-finish-callback-disassembly.txt. Neither generated game code nor extracted
assets are tracked.

## Tests and next list

`scripts/Test-GeCallbacks.ps1` passes descriptor snapshots, mapped aliases,
null handlers, 16 distinct slots, atomic capacity/range/alignment/entry refusals,
complete CPU/main-RAM/VRAM preservation, retained handler lifetime and an
explicitly unbound enqueue request. Evidence: local/reports/ge-callback-tests-first.log.
Standalone checker headers compile with and without the service macros under
the usual warning flags.

After registration, the original caller stores callback ID zero at 0x08AF61A0.
It requests list enqueue with a0=0x08AB50A0, a1=0, a2=0xFFFFFFFF and a3=0:
this initialization list is submitted with no callback ID. The next diagnostic
boundary is PC 0x08A2F678, RA 0x08A0EA18, SP 0x09FABE40, worker UID 0x109.

The full native run passed at exactly that missing-import boundary. Service
entry/return and retained descriptor, original ID store, complete CPU/main-RAM/
VRAM and all earlier object/heap/worker checks matched. The initialization flag
remained zero. Time remained 16684 us with deadlines 16800/17684/41684. Evidence:
local/reports/gu-callback-first.log. Existing prerequisite suites and the new
registry suite also passed. The script accepts the intentional diagnostic exit
10; this is not normal game completion. No compile/runtime failure occurred in
this increment.

Static inspection of that ELF data finds 212 words through the first END,
occupying 0x350 bytes. FINISH is at 0x08AB53E8 and END at 0x08AB53EC.
Earlier words set many GE state registers. This is data, not MIPS instructions;
the dump tool's CPU mnemonics are irrelevant here. These words have not been
executed or validated by a GE backend. The data suggests a useful bounded next
milestone: process and verify this initialization list's state effects, without
pretending general primitive rendering works. List lifecycle and synchronization
still need real contracts, even with callback ID -1.

CPU execution remains static AOT, without interpreter/JIT fallback. GE commands
require hardware-service emulation; this registry adds no renderer. See the
[backend assessment](ge-startup-review.md) for VCS reuse limits.
