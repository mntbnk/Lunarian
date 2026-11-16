# PSP service ledger — 2026-11-13

Two SysMemUserForUser services are implemented in the diagnostic host:

| NID | Name | Behavior |
| --- | --- | --- |
| 0x1B4217BC | sceKernelSetCompiledSdkVersion603_605 | Stores a0 as SDK version, returns zero in v0. |
| 0xF77D77CB | sceKernelSetCompilerVersion | Stores a0 as compiler version, returns zero in v0. |

Behavioral reference: [PPSSPP sceKernelMemory.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelMemory.cpp),
setter functions around lines 1084–1115 at inspection. They retain values and
presence flags; unexpected SDK families are logged rather than rejected.
The first NID/name mapping also appears in reviewed Yakumo configs/nids.csv.
No reference implementation was copied; these are independently written bindings.

Optional values distinguish unset from zero. State belongs to each host instance
and outlives runtime callbacks. No getter imports or compatibility consumers are
bound yet. Firmware edge cases have not been independently tested on PSP.
Focused tests cover state, replacement, isolation, register preservation, return
status, and failure on unimplemented imports. This is not full SysMem support.

The baseline still stops at the first setter. The version-enabled probe records
SDK 0x06030510 and compiler 0x00030306, each once, then stops at
sceKernelCreateThread: PC 0x08A2F7D0, return address 0x089FEA88.
Requested thread: `user_main`, entry 0x089FEAD0, priority 0x20, stack 0xA000
(40 KiB), attributes 0x80000000, null options. These are diagnostic-run arguments,
not an independently validated PSP boot trace.

This is the earlier version-services checkpoint; thread creation now has the
narrow diagnostic implementation described below. The requested thread's code
is not translated yet. No rendering, audio, file access, gameplay, saves,
interpreter or JIT are involved in the probe.

## Dormant thread creation

The `--threads` probe additionally binds sceKernelCreateThread (0x446D8DE6).
It creates a persistent dormant object with name, entry, priority, requested
attributes, GP, ID and a reserved stack. A created thread is not started.

Behavioral reference: [PPSSPP thread creation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
creation/object routines around lines 1905–2084 at inspection. These establish
the dormant state, user priority limits and stack-size validation. No source was
copied. Only the observed user attribute 0x80000000 and null options are modeled;
other configurations halt explicitly. Timing, thread-event hooks, dispatch
enable state, detailed PSP object metadata and full attribute normalization
are not modeled yet. Thus this is not a complete firmware-compatible service.

The diagnostic host reserves [0x09E00000, 0x09F00000) exclusively for these stacks,
below the provisional root stack and above the loaded ELF. Stacks are allocated
downward with 256-byte rounding; this reservation must join a shared user-memory
allocator before heap allocation or general gameplay is implemented. Stack
initialization and initial register context belong to the unimplemented start
path. IDs begin at 0x100 here; matching PSP's exact UID sequence is not claimed.
The partial allocator has no delete/reclaim operation yet.

Validation tests cover unique IDs, distinct stack regions, rounding, minimum
stack size, user-priority limits, huge-size arithmetic/allocation failure and
unsupported options without creating an object. Invalid name handling halts
instead of claiming verified PSP error behavior. Tests do not establish PSP
timing/scheduler compatibility.

The native run creates `user_main` as ID 0x100 with stack
[0x09EF6000, 0x09F00000), then reaches sceKernelStartThread at PC 0x08A2F798,
return address 0x089FEAA0, arguments (0x100, 0, null). The host checks these
values plus the dormant object's name, entry and stack size. StartThread remains
unbound in that earlier probe mode; the later mode below adds bootstrap start.

## Bootstrap start and execution

Optional StartThread supports one zero-argument child with priority at least
0x20, assuming root priority 0x20. Other argument/preemption cases halt explicitly.
It prepares a ready context without executing it inline. The root returns to
an explicit host trampoline, Runtime::run returns, and native frames fully
unwind before the harness installs the child's context and identity and runs it.
This is not a general scheduler or independently validated PSP boot layout.

Stack preparation follows behavioral observations in PSPThread::FillStack and
__KernelStartThread in the PPSSPP source linked above: fill, K0 metadata, GP,
zero arguments and a 64-byte return area. The latter contains a registered host
trap that halts on return with an unimplemented-exit message. It cannot interpret
arbitrary code. Unspecified registers are zero; precise firmware debug patterns,
FPU/VFPU defaults, event notifications and timing remain unimplemented.

Tests check prepared stack/registers, unchanged parent context and repeat-start
rejection. All three older modes still pass. Recompiled user_main and its heap
helper now execute to sceKernelAllocPartitionMemory, PC 0x08A2F878, RA 0x089FEF38,
SP 0x09EFFAB0. Request: partition 2, `UserSbrk`, type 3, size 0x01400000 (20 MiB),
alignment 0x1000. Allocation is unimplemented and stops explicitly.

Next: replace the temporary stack reservation with a shared allocator. A heap
of that size placed after the ELF can overlap the current diagnostic stack;
do not grant the allocation or bypass the collision. No title/gameplay claim.

## Shared memory mode (supersedes the heap-request stop)

The `--heap` probe shares one allocation map between ELF/BSS reservations,
stacks and partition blocks. It reserves through the loaded ELF's actual memory
extent rounded to 256 bytes and retains a provisional root-stack reservation.
Child stacks allocate high, the requested low-aligned heap low. Older probe modes
keep their old addresses for regression comparisons.

| Region | Start | End (exclusive) |
| --- | --- | --- |
| ELF/BSS | 0x08804000 | 0x08B09800 |
| UserSbrk, 20 MiB | 0x08B0A000 | 0x09F0A000 |
| user_main stack | 0x09FD6000 | 0x09FE0000 |
| Root stack/trampoline reservation | 0x09FE0000 | 0x0A000000 |

Bindings now support partition 2/type 3 allocation with power-of-two alignment
and 256-byte size rounding, plus valid block-head queries, using the memory
contract in the PPSSPP source linked above as behavioral reference. Exhaustion
returns a memory error; other contracts and invalid queries stop explicitly.
Guest free/delete remain unimplemented. Internal release/reuse is tested but
not exposed to guest code. Exact firmware fragmentation and error edge cases
have not been independently verified.

FFIV receives block ID 0x1000 and records matching heap base/end globals. The
probe checks both plus surviving K0 thread metadata. A reviewed 52-byte byte-fill
routine at 0x089FFD2C is now translated, rather than replaced by a host shortcut.
The next stop is untranslated code 0x089FF368, RA 0x089FEBB0.

Tests cover overlap rejection, overflow, bad alignment, exhaustion, gaps, reuse
and service-handle queries. No interpreter/JIT, graphics, gameplay or save claim.

## Startup callbacks (supersedes the 0x089FF368 stop)

Reviewed ranges now also cover callback registration (0x089FF368, 0xA4 bytes),
the game's original return leaf (0x08A0C804, 8 bytes), game entry (0x088F0DB8,
0x20C bytes), startup wrapper (0x08A06AA0, 0x1C bytes), and callback ordering/
invocation (0x08A06974, 0x12C bytes). These run as generated game code, with no
new firmware binding or host replacement.

Startup reads address/priority pairs at 0x08AF31D8, containing 39 entries. A narrow
recognizer emits 30 straight-line leaf ranges from those explicit pointers. It
accepts a small instruction whitelist ending in jr-ra and a supported delay slot,
checks file-backed executable bounds, and limits scan lengths. Calls, branches,
unknown instructions and missing returns are rejected. This is not general
function discovery or independent validation of CPU semantics.

Synthetic tests check acceptance, rejected control flow, unsafe/truncated delay
slots and scan limits. Metadata and game-derived source stay ignored. Nine
callbacks are reported for further review, and still halt if reached untranslated.
The complete current manifest emits 39 routines; this is not an executed-routine
count or a whole-game coverage claim.

Native execution now stops at untranslated callback 0x0881F204, RA 0x08A06A80,
SP 0x09FDF9E0. Checks verify earlier initializer writes: halfword 0xA8 at
0x08AB647E, float bits 0x3F800000 at 0x08AB70EC, word 0x483F8000 at 0x08AB7168.
Heap and thread metadata checks still pass. No hardware/emulator callback-sequence
comparison has been performed; the next nonleaf makes additional game calls.

## Complete observed startup callback pass

Manually reviewed ranges now cover all nine callbacks excluded by the narrow
recognizer, plus required object/link/array helpers and the observed indirect
array-element constructor. No recognizer whitelist or bound was relaxed. One
long initializer is 0xD60 bytes of straight-line constant loads/stores; its
return boundary was inspected explicitly, beyond the automatic 512-instruction
scan bound. The complete corpus now emits 54 routines, all kept private.

Entry observers on outer dispatches and chained calls record 39/39 unique table
callback targets. Execution then returns to game entry and stops at untranslated
0x089FF284, RA 0x088F0E04, SP 0x09FDFA00. Its inspected instructions suggest a
formatted-text helper; its deeper dependencies have not yet run. Entry counting
alone does not validate constructor correctness; progress beyond the callback
loop and checked object/data writes provide additional evidence. In particular,
the initialized object's word at 0x08AB7604 is checked against 0x08AF2214.

The diagnostic child budget increased from 100 to 10,000 outer dispatches after
the 100-dispatch run stopped while still progressing through callback entries.
The finite cap remains active; hitting it is a failure, not success. This is not
a cycle-accurate scheduler. No extra PSP service, host shortcut, interpreter/JIT,
display, gameplay or save support was introduced by this translation work.

## Recompiled text formatting to standard output boundary

Ten additional reviewed ranges bring the private corpus to 64 routines: the
format and print wrappers, format selector, integer/text format body, character
decoder, byte copy, length, append, emit helper and write adapter. Their control
flow, returns/tail blocks and calls were inspected. No host printf/sprintf
replacement was registered. The separate floating-point format body and various
locale/conversion/64-bit helpers remain untranslated; a compiled body does not
mean every format specifier or locale works.

After the boot trace stops, isolated calls exercise the actual recompiled format
wrapper with synthetic empty, literal and `%s` strings. They check output bytes,
return lengths and an outlying buffer guard. Tests use reserved scratch memory
and do not resume the boot trace afterward. They establish these narrow cases
only, not general formatting conformance.

The game-entry path now passes its initial formatting and append calls and stops
at StdioForUser NID 0xA6BAB2E9 (sceKernelStdout), PC 0x08A2F898, RA 0x089FF05C,
SP 0x09FDF8E0. The NID/name association matches the inspected Yakumo NID CSV and
sp00nznet runtime registration. No stdout descriptor or write behavior is bound
yet, so no game output is silently dropped or reported written. Existing heap,
K0, initializer and 39/39 callback checks remain passing. No interpreter/JIT.

## Diagnostic stdout device (supersedes the stdout-service stop)

Added sceKernelStdout (StdioForUser 0xA6BAB2E9) returning descriptor 1, attached
to a per-runtime byte-preserving output sink, and sceIoWrite (0x42EC03AC) for that
descriptor. Successful writes append the requested bytes and return their count;
they do not discard or sanitize embedded NUL/control bytes. The sink is saved in
binary mode to ignored local/reports/game-stdout.log after the probe stops, with
host-file failures surfaced. No general filesystem, stderr or asynchronous I/O
support is implied.

Behavioral reference: [PPSSPP sceIo.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceIo.cpp),
__IoWrite and sceIoWrite around lines 1188–1293 at inspection. The actual stdout
path captures bytes and returns the count without a scheduler yield. A nearby
old comment about returning errors does not match that implementation. No source
was copied. Out-of-range/negative writes halt in this diagnostic model rather
than claiming to implement the reference's range-clamping/error edge cases.
Other descriptors also halt. A 1 MiB capture cap is an explicit diagnostic limit,
not PSP firmware behavior; exceeding it fails before appending or returning success.

Tests cover descriptor lookup, binary bytes, repeated append, counts, zero writes,
range/descriptor/quota rejection, exact binary persistence, and reported host
sink failure. The actual game performs one stdout query and one 8-byte write.
The native trace now stops at untranslated 0x089310D4, RA 0x088F0E88,
SP 0x09FDFA00. Constructor count, heap extent and thread metadata remain checked.
No rendering/title/gameplay/saves or interpreter/JIT are involved.

## Recompiled allocator and interrupt-enable state

The private corpus now includes 77 routines, adding the game's memory-manager
setup, aligned-allocation wrapper, recompiled libc allocation/heap-growth paths,
sbrk wrapper, allocator lock/unlock and manager block/link/lock-init helpers.
No host malloc replaces these game routines. Unvisited libc free/reallocation
branches still have untranslated dependencies and must not be called supported.

Two Kernel_Library bindings model CPU interrupt-enable state: SuspendIntr
(0x092968F4) returns the prior flag then disables; ResumeIntr (0x5F10D406) restores
bit 0 of a0 and preserves v0 because the service is void. Behavior was checked
against [PPSSPP sceKernelInterrupt.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelInterrupt.cpp),
functions around lines 76–107. State belongs to this runtime's modeled CPU.
There are no interrupt sources, delivery queue, timing charges, timer preemption
or resume-triggered scheduler yet. No source implementation was copied.

Focused tests verify prior-state returns, nested suspend/restore, low-bit handling,
void-return preservation and runtime isolation. The --allocator probe keeps the
older --stdout mode as a stop at the first interrupt service. Its native path
completes one suspend/resume pair and builds a game-manager allocation at
0x08B0A010 of size 0x013FFC00, entirely within UserSbrk.

After that trace stops, synthetic calls to actual recompiled malloc allocate
128 and 256 bytes. Tests check alignment, partition bounds, disjointness from
the game manager and each other, preserved first-block data, balanced interrupt
state and restored stack. The boot trace is not resumed after these tests.
This does not establish general allocator correctness, freeing or all failure paths.

The next missing import is ThreadManForUser 0x19CFF145, matching the little-endian
first four SHA-1 bytes of sceKernelCreateLwMutex and the inspected workarea/name/
attributes/initial-count call shape. Current stop: PC 0x08A2F848, RA 0x08931948,
SP 0x09FDF9E0. Lightweight-mutex creation/locking remain unimplemented; there is
no fake synchronization success or general scheduler. No title screen yet.

## Lightweight mutex state (supersedes the CreateLwMutex stop)

Added ThreadManForUser 0x19CFF145 (create), Kernel_Library 0x1FC64E09 (lock) and
0x15B6446B (unlock). These maintain the 32-byte guest workarea's count, owner,
attributes and object UID. Host metadata records object identity and name;
ownership uses the sole running thread in this runtime, not the framework's
process-global diagnostic thread identity. IDs use a reserved diagnostic range
0x2000–0x2FFF, distinct from current thread and partition handles.

Behavioral reference: [PPSSPP sceKernelMutex.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelMutex.cpp),
workarea layout and create/lock/unlock paths; error numbers checked in
[ErrorCodes.h](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/ErrorCodes.h).
This is an independent narrow implementation, not linked/copied PPSSPP code.
Counts and ownership are authoritative in guest RAM. Attributes 0/0x100/0x200/0x300
and null options are supported, but priority has no scheduling effect without
waiters. Nonrecursive relocking, bad counts, overflow, unlock underflow and wrong
owner return the corresponding checked errors. Invalid addresses, options,
unknown attribute bits, reused/overlapping workareas, modified metadata, nonzero
timeout pointers and contention stop explicitly before changing lock state.
These stops are diagnostic limitations, not firmware error-code emulation.
No waiting/rescheduling, timer charges, callbacks, deletion or teardown exists.

The --mutex native trace creates one object at 0x08AF3F08, then the translated
memory-check routine and wrappers complete a lock/unlock pair. The game recursion
counter and workarea both return to zero. Execution stops at untranslated
0x088F68C4, RA 0x088F0E98, SP 0x09FDFA00. Corpus: 80 routines, 217 import wrappers.
All 39 startup constructor entries, heap bounds, stdout and interrupt checks pass.

Focused tests cover RAM layout/guards, ownership changes, recursion, errors,
runtime isolation, aliases, guest-side count updates and explicit unsupported
paths without state mutation. After the boot checkpoint, synthetic calls to
the actual recompiled game wrappers lock twice/unlock twice and check both
the PSP workarea and game's own counter, owner, stack and saved register.
Existing recompiled malloc tests also pass afterward; the boot trace is never
resumed after these tests. No interpreter/JIT, renderer, title screen or saves.

## Recompiled startup objects and manager allocations

The --mutex mode now translates startup routine 0x088F68C4 and nine dependencies:
the object constructor, manager mode query/allocation, block unlink, node-pool
construction/initialization/take and object-mutex construction/dispatch. The
indirect mutex constructor target was read from the relocated game's table at
0x08ACA200, not replaced with a host shortcut. Corpus: 90 routines.

At the new boot checkpoint the game has created two real modeled lightweight
mutexes and completed 12 lock/unlock pairs. Startup allocation uses its own
manager inside the earlier libc allocation; the host does not allocate objects
on its behalf. The object graph includes the root, child object, two node-pool
objects/descriptors/data/bitmaps and the second mutex. Pointer/size and initialized
field checks validate their links against the used-block list.

A bounded walker validates the used/free lists together: valid aligned headers,
predecessor/data pointers, no cycles, no overlap or gaps, complete coverage of the
manager payload, and matching used/free byte and block counters. The observed
checkpoint has 12 blocks and 432 used payload bytes. The 64-byte manager header
and all 16-byte block headers are accounted for separately.

Post-checkpoint synthetic calls execute the actual mode setter and allocator in
both directions, validating exact split positions, returned blocks, alignment,
byte/block accounting, callee-saved registers and stack restoration. Previously
allocated startup payloads are snapshotted and compared byte-for-byte afterward.
The mode setter is void; its RAM flag changes and v0 preservation are checked,
then the original mode is restored. No boot resumes after synthetic tests.

Current stop: untranslated 0x088F8A58, RA 0x088F0EA0, SP 0x09FDFA00. Existing
constructor, stdout, interrupt, libc-allocation and mutex tests still pass.
The next routine requests a count of eight and allocates a 16-byte-per-entry
buffer; its runtime behavior is not yet verified. Manager free/coalescing,
exhaustion/error printing, teardown and further pool operations remain unsupported
or untested. No new PSP service, general scheduler, rendering, title screen,
gameplay, save support, interpreter or JIT is claimed.

## Buffer setup, partial device constructor and callback creation

Reviewed and translated 0x088F8A58 (eight-entry, 128-byte sample buffer setup),
0x088FE328 (device object setup) and 0x088FE26C (its callback constructor).
Corpus: 93 routines. The game records the buffer, allocates/zeroes a 128-byte
device root and allocates its 300-byte child (304 bytes after rounding).
The child constructor has not returned, so the root's links remain zero.
New checks verify these allocations against the manager used list, distinct
addresses, count/global state and the explicitly zero-filled root. The earlier
startup object graph remains checked. Current manager: 15 blocks, 992 used bytes;
two mutexes and 15 balanced lock/unlock pairs.

Added only ThreadManForUser sceKernelCreateCallback (0xE81CAF8F). It creates a
per-runtime object with a unique diagnostic UID in 0x3000–0x3FFF, bounded name,
owner thread, entry address, common argument and zero notification count/argument.
Per-thread UID lists retain ownership. Creation neither executes the callback
nor installs a host replacement or requires an already translated entry.
Null names and high-nibble entry addresses return checked PSP errors; extra
zero/misaligned/unmapped entry, invalid name, absent owner and capacity cases
stop explicitly. These extra checks/caps are diagnostic limitations.

Behavioral reference: [PPSSPP sceKernelThread.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
sceKernelCreateCallback around lines 2849–2871 at inspection. No implementation
source was copied or linked. Unit checks cover metadata, names, distinct IDs,
duplicate names, per-thread/runtime isolation, untouched argument/saved registers,
invalid inputs/capacity, acceptance of an untranslated entry without executing
it and an explicit missing-import stop for notification.

The --mutex baseline now stops at missing CreateCallback, PC 0x08A2F778,
RA 0x088FE29C, SP 0x09FDF9D0. New --callbacks mode creates MyCB-MS (UID 0x3000,
owner 0x100, entry 0x088FE4C4, argument 0) and verifies that the game records its
ID in the child and passes it to device control on the stack. That callback
entry is still untranslated and has never executed. Current --callbacks stop:
missing IoFileMgrForUser sceIoDevctl, PC 0x08A2F948, RA 0x088FE2D4,
SP 0x09FDF9D0, device fatms0:, command 0x02415821, four-byte input UID and no output.

The [PPSSPP sceIo.cpp reference](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceIo.cpp)
identifies this request as Memory Stick insertion/ejection callback registration;
an inserted device can notify immediately. It remains unbound here. Next work
needs real device registration and notification state plus eventual recompiled
callback delivery, not an unconditional success return. There is no storage
mount, savedata, callback notification/dispatch/cancellation/deletion/wait support,
general scheduler, interpreter or JIT. All nine probes and earlier synthetic
checks pass at their explicit incomplete checkpoints.

## Memory Stick registration and retained pending notification

The new --memstick mode binds sceIoDevctl (0x54F5FB11) only for fatms0: command
0x02415821, with no output buffer. It retains callback IDs in a per-device list,
including duplicates, up to the inspected 32-registration limit. Input must be
at least four bytes and fully mapped; its first word must name a callback in
this runtime. Invalid input/ID/capacity returns 0x80010016 without state mutation.
Other devices/commands/output contracts stop explicitly. Unregister and other
commands are not blanket-success handlers.

The probe explicitly chooses an emulated inserted/FAT-ready profile, not host
hardware detection or a working mounted filesystem. Successful registration
queues a notification: increment that callback's pending count and retain the
latest argument (1 for this profile). An absent-card profile registers without
notification; inserted but FAT-unassigned queues argument 0. The notification
helper is internal only: guest NotifyCallback, delivery and callback-enabled
wait APIs remain unbound. A diagnostic signed-count cap stops with registration
rollback instead of silently overflowing or claiming delivery.

Behavioral references, inspected directly without copying/linking source:
[PPSSPP sceIo.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceIo.cpp)
(fatms0: registration), [sceKernelThread.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
(__KernelNotifyCallback pending count/latest argument), and
[MemoryStick.h](https://github.com/hrydgard/ppsspp/blob/master/Core/HW/MemoryStick.h)
(card and FAT state values). Wait wakeups and rescheduling from the reference
are not implemented here; current boot uses only its single running thread.

The actual recompiled constructor now returns and links its child and mutex to
the root. It sets the inspected child defaults, creates a third modeled mutex,
and reaches untranslated 0x088F0D0C, RA 0x088F0EB0, SP 0x09FDFA00. Corpus remains
93 routines. Manager checks pass with 16 blocks and 1056 used bytes. Boot has
16 balanced lock/unlock pairs. All three mutex workareas are checked unlocked.
The callback still has count=1/argument=1, its entry remains untranslated, and
the game's notification counter is zero. Post-checkpoint synthetic manager,
mutex and libc tests preserve that pending signal and do not resume boot.

New tests cover registration state, duplicates/capacity, repeated notification
aggregation, per-runtime isolation, absent/FAT-unready profiles, input/register
preservation, invalid ranges/IDs, explicit unsupported requests, missing target
and notification-cap rollback. All ten probes pass. No filesystem, savedata,
dynamic insertion/ejection fanout, callback dispatch, interpreter or JIT exists.
Next untranslated routine is startup exit-callback setup; delivery remains a
required task when callback checking/waits are reached, not a completed feature.

## Exit/power callback registration and first additional thread request

Translated the startup system-callback routine (0x088F0D0C), seven-entry thread
group launcher (0x089324E0) and its create/start helper (0x0893241C). Corpus now
contains 96 routines. The --memstick baseline creates the exit callback but stops
at missing LoadExecForUser sceKernelRegisterExitCallback, PC 0x08A2F8E8,
RA 0x088F0D4C, SP 0x09FDF9F0, ID 0x3001. It retains the pending MS callback.

New --system-callbacks mode implements LoadExecForUser 0x4AC57943 and scePower
0x04B7766E as stateful registration services. Exit registration stores/replaces
a valid callback ID without notifying or executing it. For invalid IDs the
inspected SDK boundary 0x03090500 selects error 0x800200D2 versus legacy ignored
success; that ignored case never changes the registered ID. An unknown SDK with
an invalid ID stops explicitly. Valid registration does not require SDK state.

Power registration maintains sixteen user slots, selects the first empty slot
for -1, returns its index for automatic selection or zero for an explicit slot,
and queues an initial power-status notification. The probe explicitly models
AC power, an existing battery and 100 percent charge: argument 0x10E4. This is a
static virtual profile, not host battery detection or suspend/power emulation.
Invalid/private/full/taken slots and null IDs return inspected errors. Nonzero
unknown callback IDs stop because the reference marks that validation unresolved.
Notification refusal or invalid profile leaves the slot unclaimed. Unregister,
HOME/exit dispatch, suspend/resume and callback-enabled waits remain unbound.

Behavioral references: [PPSSPP sceKernelThread.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
sceKernelRegisterExitCallback, and [scePower.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/scePower.cpp),
scePowerRegisterCallback and power constants. No implementation source was copied
or linked. Focused tests cover SDK boundary/unknown state, replacement, isolation,
explicit/automatic slots and return values, capacity/errors, pending status,
register preservation, virtual profile and refusal without a taken slot.

Native startup creates callbacks 0x3000 (MS), 0x3001 (exit, entry 0x088F0CB8) and
0x3002 (power, entry 0x088F0CE4), all owned by 0x100 with common argument zero.
Exit ID=0x3001, power slot 0=0x3002, all other slots empty. Pending counts/arguments
are MS 1/1, exit 0/0, power 1/0x10E4. All callback bodies remain untranslated.
The callback setup returns success; its thread launcher then stops at the narrow
CreateThread handler's attributes/options guard. Current PC 0x08A2F7D0,
RA 0x08932488, SP 0x09FDF9D0. Request: name pointer 0x08A70518, entry 0x08932B1C,
priority 0x6F, stack 0x2800, attributes 0, options 0. No worker object/stack is
created. The existing child ID/stack and shared allocation map remain unchanged.

All eleven modes and existing state/object/manager/mutex/libc checks pass at
explicit incomplete checkpoints. The manager still has 16 blocks and 1056 used
bytes; boot performs 16 balanced lock/unlock pairs. Both pending signals survive
post-checkpoint synthetic tests. Next requires reviewed support for attributes 0
and worker start/scheduling beyond the original root-to-user_main handoff.
No callback delivery, general scheduling, renderer, title screen, gameplay,
filesystem/saves, interpreter, JIT or publishing is claimed.

## Ordinary worker creation and nonpreempting ready state

Added opt-in --workers support for the observed attributes 0 as well as the
existing 0x80000000. All other attributes (including the later table's 0x4000)
and nonzero options still stop before allocation. Worker mode fills reserved
stacks at creation, and again when starting, using the modeled stack metadata.
The shared arena keeps them disjoint from ELF/BSS, root/user_main stacks and
UserSbrk. A diagnostic UID limit below 0x1000 avoids current partition handles;
capacity refusal releases the tentative reservation without consuming an ID.

StartThread still accepts only zero arguments. After locating the sole running
thread, it compares PSP priorities: an equal/lower-priority child is initialized
and made ready without running or preempting the current thread. A higher-priority
start stops before context/stack/reset changes or a success return. Ambiguous
scheduling state also stops. These are explicit limitations, not PSP error codes.
A ready queue retains registration order; it is not a priority dispatcher.

Bootstrap activation is now an explicit operation after native root frames unwind.
It consumes the one ready root child, clears stale readiness and marks user_main
running; the harness copies its context separately. The same path is tested in
all older modes. Initialized contexts retain entry/GP/K0/SP/FP/RA and zero startup
arguments. Registered host return traps stop on unimplemented exit lifecycle;
they do not substitute for worker code. Thread exit/delete/waits remain absent.

Behavioral reference: [PPSSPP sceKernelThread.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
create attribute handling, stack reset and StartThread priority comparison.
The reference immediately schedules a better-priority child; this implementation
explicitly refuses that case. No source implementation was copied or linked.
Kernel priorities, creation/start timing charges, dispatch suspend/resume, timers,
interrupt preemption and callback-aware waits are not modeled.

The native --workers trace creates UID 0x101, MyThread-BackGroundProcess,
entry 0x08932B1C, priority 0x6F, stack [0x09FD3800,0x09FD6000). Its zero-argument
start returns successfully to game code and commits ID 0x101 in table slot 17.
It remains ready, with context PC at its untranslated entry. Then UID 0x102,
MyThread-DevModule, entry 0x08932CD4, priority 0x18, reserves
[0x09FCB800,0x09FD3800). Its StartThread request needs preemption of user_main
(priority 0x20), so it remains dormant and table slot 1 remains -1.
Current stop: Worker start requires priority handoff, PC 0x08A2F798,
RA 0x089324A0, SP 0x09FDF9D0, arguments (0x102,0,0), unchanged v0=0x102.

Checks validate queue/state, stack boundaries and metadata, saved contexts,
return traps, game ID commits, unchanged caller registers/stack, runtime isolation,
repeat starts, strict legacy mode and rejected preemption/arguments/attributes.
Additional tests cover stale bootstrap readiness and UID-cap allocation rollback.
All twelve probes and existing memory/object/mutex/callback checks pass. Corpus
remains 96 routines. Pending MS and power notifications are retained; no worker
or callback body has run. Next: safe priority context handoff after native frames
unwind, then translate/execute the device worker and implement its real waits.

## Deferred StartThread priority handoff and actual device-worker execution

Added opt-in --handoff support for an immediate StartThread priority switch.
The service validates a sole running caller, enabled modeled CPU interrupts,
zero arguments and a mapped/aligned return continuation. It prepares the child,
sets the parent's syscall result to zero and PC to its return address, saves the
full AllegrexContext, records a pending handoff and stops Runtime::run. It does
not overwrite live registers with the child while native caller frames exist.

Only after run returns does the harness complete the handoff: validate the
unchanged saved parent, ready target and priority, move parent/child readiness,
copy the child's register context and update the framework's diagnostic thread
identity/generation. Execution restarts with a new Runtime::run call. The queue
remains registration order, not a general priority dispatcher. A bounded harness
loop handles StartThread handoffs only; no wait/yield/timer scheduler is implied.
Disabled interrupts, malformed continuations and inconsistent state are explicit
stops/refusals. Other modes retain the earlier priority-handoff refusal baseline.

Context validation compares GPRs, PC, HI/LO, FCR31, FPR/VFPU bits and VFPU controls;
floating NaN payloads compare by bits. Focused synthetic registered-function tests
prove that the child runs only after the parent's native frame exits, that the
parent's continuation does not execute early, and that register/control payloads
survive child activity. Tests include single consumption, queue states, generation
changes, interrupt guards, invalid continuation and mutated-checkpoint refusal.

The framework's actual generated import wrappers were inspected: they avoid
advancing a stopped import or reusing a changed execution context. The behavioral
priority reference remains [PPSSPP sceKernelThread.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
__KernelStartThread's priority comparison. Source was not copied/linked.
Thread services are PSP kernel emulation on one host execution thread; game
instructions run as generated native code, with no interpreter or JIT fallback.

Translated device entry 0x08932CD4, initialization 0x0891D470, constructor
0x0891D358 and indirect semaphore constructor 0x0893213C (100 routines total).
Native execution switches from UID 0x100 to 0x102, starts at SP 0x09FD36C0,
performs three manager allocations/lock pairs and initializes eight slots to
(-1,0). Its new synchronization object's type is 3; its PSP semaphore does not
exist yet. The new object's constructor remains in progress, so the device root
global 0x08AC9CD0 remains zero. Existing Memory Stick objects stay complete.

Current stop: missing ThreadManForUser sceKernelCreateSema (0xD6DA4BA1),
PC 0x08A2F768, RA 0x08932164, SP 0x09FD3660. Arguments: name 0x08A6EB78,
attributes 0, initial/max count 1/1, options 0. Saved parent: PC 0x089324A0,
SP 0x09FDF9D0, v0=0. Its table ID for the worker is still -1 because that
continuation has not resumed. The background worker remains ready and unexecuted.

Native checks verify TLS UID, worker/parent states, registered parent continuation,
19 manager blocks/1200 used bytes, device slots and missing-service call shape.
All three mutexes finish unlocked after 19 balanced boot lock/unlock pairs.
Synthetic recompiled mutex calls additionally verify owner UID 0x102. The paused
parent's entire 40 KiB stack and full context compare unchanged after worker and
synthetic allocation activity. MS/power notifications remain pending. All thirteen
probes and previous tests pass. No callback body, semaphore wait/wakeup, parent
resumption in-game, renderer/title screen, saves or general scheduler is claimed.

## Binary semaphore state, blocking sleep and actual parent resumption

The --semaphores mode binds CreateSema 0xD6DA4BA1, WaitSema 0x4E3A1105,
WaitSemaCB 0x6D212BAC and SignalSema 0x3F53E640. Scope is the observed FIFO binary
contract: attributes/options 0, maximum 1, initial 0/1, wait/signal count 1 and
null timeout. Objects use diagnostic UIDs 0x4000–0x4FFF. Names and count/state
are retained, not replaced by success stubs. Unreviewed creation/count/timeout
contracts stop. Known null-name/invalid-attribute, wait-count, unknown-ID and
overflow errors return inspected PSP codes. Delete/cancel/status remain unbound.

An available permit is consumed. An unavailable permit records a FIFO waiter and
saves the thread's continuation, then defers a blocking context switch until
native frames unwind. A signal grants its token directly to the first waiter,
makes it ready and preempts the signaler if required by priority. Failed wake
preconditions leave the waiter and token intact. With no runnable target the
model stops explicitly instead of inventing idle progress. WaitSemaCB checks
only the current owner's pending callbacks and stops before consuming or blocking
if delivery would be needed. Plain WaitSema leaves callbacks pending.

Added GetThreadId (Kernel_Library 0x293B45B8) from the sole running thread and
SleepThreadCB (0x82826F70) for the observed no-pending-callback/no-wakeup-credit
case. Sleep saves its return continuation and removes the thread from readiness.
WakeupThread is unbound, so no unimplemented credits/events can be accepted.
SleepThreadCB stops if its owner has pending callbacks; it never discards them.
Thread wait state distinguishes semaphore blocking from sleep and rejects start
of either as non-dormant. Priority selection scans ready threads, preserving
registration order for equal priorities. This remains bounded service-driven
scheduling: no timer, idle, timeout, suspended-thread or interrupt-wakeup engine.

Behavioral references: [PPSSPP sceKernelSemaphore.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelSemaphore.cpp)
(create/wait/signal), [sceKernel.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernel.cpp)
(WaitSemaCB NID), and [sceKernelThread.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
(SleepThreadCB). GetThreadId/SleepThreadCB names were also checked by NID hashes.
The implementation is independent and deliberately narrower than those sources;
priority-ordered semaphores, multi-count signals and timeout semantics are not
claimed. No implementation source was copied/linked.

Translated seven additional functions: device getter/process, indirect sync
lock/unlock dispatch, semaphore wrappers and sleep wrapper (107 routines total).
The actual game creates semaphore 0x4000, acquires it once and signals it once,
then finds all eight device slots idle and calls SleepThreadCB. This is an
uncontended semaphore path (zero semaphore blocks); the actual blocking event
is sleep. Kernel thread-ID and sleep state are used, not host-only shortcuts.

The deferred transitions are 0x100 -> 0x102 (start), 0x102 -> 0x100 (sleep),
then 0x100 -> 0x106 (start). The parent really resumes: game table IDs for device,
disc, decode and data workers become 0x102–0x105. The sound worker's ID commit
remains -1 because its start preempted the parent. UID 0x102 sleeps at continuation
0x089327C8. UID 0x106, MyThread-Sound-Main, is selected at its untranslated entry
0x08932DCC, SP/RA 0x09FC3EC0. Its body has not executed; no audio is supported.
Seven thread objects exist, with shared stack reservations and one sleeping device.

Checks validate the completed device object/semaphore, count=1, no waiters,
game ID commits, three transitions, ready/sleeping states and unchanged prior
objects. Parent stack/context are checked immediately before real resumption;
each subsequently paused stack/context is checked after further progress and
synthetic allocator/mutex tests. Heap remains 19 blocks/1200 used bytes. Pending
MS/power callbacks remain owned by 0x100 and unchanged.

Focused synthetic syscall/continuation tests exercise actual contention: blocking
to the best ready parent, executing its continuation, signaling/waking/preempting
back to the waiter and executing its continuation. Tests also cover FIFO order,
nonpreempting wakes, no lost token on refusal, counts/overflow, isolation,
callback-owner guards, unsupported contracts, idle refusal and unknown IDs.
All fourteen probes pass. Native semaphore contention/wakeup has not been observed;
the unit checks do not claim it has. This was the checkpoint before sound startup.
No callback delivery, WakeupThread, rendering/title screen, gameplay, saves,
interpreter or JIT fallback is claimed.

Sound startup now adds the reviewed worker entry (0x08932DCC, 0x9C bytes) and
state initializer (0x0892C2F8, 0xEC bytes), bringing the corpus to 109 routines.
The same --semaphores mode executes their real allocation/zero-fill calls and
stops at untranslated object constructor 0x0892BF90, RA 0x0892C3B4,
SP 0x09FC3EA0, UID 0x106. No new host service was added. Two more manager
lock/unlock pairs execute, for 21 balanced pairs before synthetic checks.

The sound state at global 0x08ACA174 owns 544 bytes (540 requested and cleared);
the pending constructor receives a distinct 0x8BF0-byte block (0x8BE8 requested).
The object global 0x08ACA178 remains zero because its constructor has not run.
Checks verify exact allocation sizes, cleared state, both live return frames,
complete heap partition/accounting (21 blocks, 37568 used bytes), old device
objects and unchanged paused stacks/contexts and callback notifications.
The kernel/service implementations remain the same bounded PSP HLE models;
there is no audio backend, interpreter or JIT fallback. Later sound code is
not established compatible by these allocations.

The next increment adds the complete sound-object constructor and nine reachable
slot/list, volume and lightweight mutex helpers (119 routines). Native execution
now returns from the constructor, commits global 0x08ACA178 and reaches
untranslated subworker setup 0x08928E98, RA 0x0892C3C8, SP 0x09FC3EA0,
UID 0x106, argument index 0. This does not create or execute a sound subworker.

The constructor creates two real modeled lightweight mutexes (UIDs 0x2003/0x2004),
a 256-byte buffer and 32 separately allocated slot objects (68 bytes requested,
80 aligned). Each slot has its own serial ID, derived vtable and cleared links.
The checked graph also includes the 32-entry sentinel table and float/integer
volume values: 1.0 / 127 and 0.7 / 2867. Those values are only initialized in
guest RAM. The real stream-presence query sees a null stream root and skips
stream volume-update calls; no audio service is being faked or exercised.

The complete heap has 56 blocks/40512 used bytes, five lightweight mutexes and
57 balanced boot lock/unlock pairs. Checks retain the old device/semaphore graph,
live sound frames, thread states, paused stacks/contexts and pending callbacks.
No host service contract changed in this increment. Later worker argument
copying, audio channel allocation/output, timing and playback remain unimplemented.

Subworker setup/constructor, its mode helper and the regular kernel-mutex
constructor wrapper are now translated (123 routines). Execution enters the
first subworker constructor but stops at missing ThreadManForUser NID
0xB7D098C6, sceKernelCreateMutex, PC 0x08A2F850, RA 0x08932050,
SP 0x09FC3E40, UID 0x106. The mode helper has not executed yet. The four-byte
StartThread argument path has not been reached; the existing zero-argument
restriction remains in force.

This request uses name pointer 0x08A6FFCC, attributes 0x300, initial count 0
and options 0. The NID also matches the first little-endian SHA-1 word of
sceKernelCreateMutex. The regular kernel-mutex API creates a UID-managed object;
it is separate from the lightweight mutex workarea API already modeled here.
Attributes 0x300 request priority ordering and recursion. These semantics were
reviewed in [PPSSPP sceKernelMutex.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelMutex.cpp),
not copied into the project. Kernel mutex services remain unbound; no success,
UID or lock state is fabricated.

The game allocated a 224-byte subworker and 64-byte sync object (56 requested),
bringing the complete heap to 58 blocks/40800 used bytes. The sync object's
type/name fields are initialized, but its UID remains -1 and all three subworker
globals remain zero. No new thread exists. Five lightweight mutexes still exist,
with 59 balanced boot lock/unlock pairs. Checks retain the complete main sound
graph, live nested call frames, device/semaphore state and paused contexts.
Next requirements are an independent kernel-mutex model and its tests, then
actual thread argument copying when reached. There is still no audio output,
interpreter or JIT fallback.

### Regular kernel-mutex increment

The new --kernel-mutexes mode enables an independent regular-mutex HLE model.
The earlier --semaphores mode retains its missing-CreateMutex checkpoint. The
new service implements CreateMutex (B7D098C6), plain LockMutex (5BF4DD27) and
UnlockMutex (6B30100F). Objects have separate names, attributes, initial/current
counts and owner UIDs; an unlocked regular mutex has owner -1. Creation supports
attributes 0/0x100/0x200/0x300 and null options. Priority ordering is only a
retained attribute: no regular-mutex waiter queue is implemented.

Uncontended acquisition, recursive ownership, partial/full release, unknown
IDs, invalid counts, nonrecursive relocking, overflow/underflow and wrong-owner
unlock have explicit behavior. Contention, timeout pointers, unsupported legal
attributes/options, missing/ambiguous current-thread ownership and diagnostic
capacity exhaustion stop without success or object mutation. LockMutexCB,
delete/cancel/status and thread-exit cleanup remain unbound. No compatibility
hacks from other games are included. Behavioral references:
[PPSSPP mutex implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelMutex.cpp)
and [error definitions](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/ErrorCodes.h).
No source was copied or linked.

Two game lock/unlock wrappers were translated (125 routines). Actual sound
startup creates UID 0x5000, acquires/releases it once and returns from the mode
helper and subworker constructor. The object at global 0x08ACA068 is committed
with index 0; the other two subworker globals remain null. The sync object stores
UID 0x5000 and recursion counter 0; the modeled mutex is unlocked/count 0.
The main sound graph and heap remain intact at 58 blocks/40800 used bytes.

The next strict stop is Unsupported worker start arguments at PC 0x08A2F798,
RA 0x089324A0, SP 0x09FC3E60, still running UID 0x106. The game has created
UID 0x107, MyThread-Sound-Bgm0, entry 0x08932EB8, priority 0x21, 32 KiB stack
[0x09FB4000,0x09FBC000). It requests four bytes from parent stack 0x09FC3E80,
containing index 0. That thread is dormant, with no start context or argument
copy; the game table ID remains -1. Eight threads exist, with the same three
completed context switches. No Bgm0 code, audio output or interpreter/JIT ran.

Checks validate the completed subworker fields, real mutex operations, start
arguments, dormant stack/TLS reservations, uncommitted game thread ID and live
parent call chain. Synthetic HLE tests exercise recursive counts, ownership
transfer, errors, isolation, names/capacity and refusal without state changes.
They do not claim regular-mutex contention/wakeup works. Next: real StartThread
argument marshaling before permitting the new thread to become ready.

### Thread argument copying

New --thread-args mode enables positive-length, valid-address StartThread
arguments. The child receives a private byte copy immediately below K0/TLS,
rounded up to a 16-byte reservation; a0 is the original byte count and a1 is
the child's copy address. SP/FP/RA point 64 bytes below that reservation. The
existing explicit return trap still stops on unsupported thread exit; it does
not implement a PSP exit lifecycle. Behavioral reference:
[PPSSPP thread setup](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
(FillStack and __KernelStartThread). No implementation source was copied/linked.

All source ranges and stack capacity are checked before mutation. Stack capacity
preserves the TLS block, entry frame and bottom 16 bytes. Arguments are snapshotted
before child-stack reset, including a source inside the child reservation. Unknown
source/size combinations, null/nonpositive nonempty requests, inaccessible ranges,
high-bit addresses and oversized requests stop without changing the dormant
context, stack, readiness, counters or return value. Zero/zero remains supported;
zero-size/non-null and positive-size/null contracts remain explicitly unsupported.
Scheduling/preemption guards also precede mutation. Earlier modes keep argument
support disabled and retain their strict checkpoints.

Actual game execution now completes both subworker objects and starts Bgm0/Bgm1
(UIDs 0x107/0x108) with four-byte index copies 0/1. Their entry remains untranslated
0x08932EB8, priority 0x21; both are ready and unexecuted. The parent reuses its
0x09FC3E80 argument slot for index 1 while Bgm0's copy still contains 0. Game table
entries 9/10 now contain those IDs. Both child contexts have a0=4, a1=K0-16 and
SP/FP/RA=K0-80; TLS, module GP, padding and return traps are verified.

Nine thread objects exist, with the same three prior context switches. Two
regular mutexes are unlocked after two acquire/releases; lightweight mutexes
have 61 balanced boot pairs. Heap partition/accounting is 60 blocks/41088 used
bytes. The next strict stop is untranslated initialization 0x0892666C,
RA 0x08932DEC, SP 0x09FC3EB0, still UID 0x106. No Bgm worker body, audio,
interpreter or JIT has run. Corpus remains 125 routines.

Synthetic argument tests exercise different lengths/alignment, independent data,
source aliasing, actual synthetic native entry consumption, deferred handoff
after parent-frame unwind and refusal rollback. These do not claim native game
worker execution. Existing heap/object, paused-stack/context and callback checks
continue to pass. Next: inspect the newly reached sound-main initialization.

The next increment translates initialization 0x0892666C, its vector-state
constructor and three node-container helpers (130 routines total). The existing
--thread-args mode executes them without new host services. It allocates a
40-byte state object (48 aligned), with pointers to its two inline three-float
vectors, zero vectors/scalar and a cleared flag. Global 0x08AC9D88 is committed.

Globals 0x08AC9D8C/0x08AC9D94 hold node containers backed by 64/128-entry pools
of 16-byte nodes. Each container takes two nodes and constructs their sentinel
fields; the first bitmap word is 3 and the remaining bitmap words are zero.
Global 0x08AC9D90 holds a separate empty 64-entry pool of 72-byte records, with
a clear bitmap. Checks validate all pool descriptors, exact backing allocations,
node locations/fields and twelve distinct allocated blocks. This adds 8000 used
bytes: the complete heap is now 72 blocks/49088 used bytes.

The next strict stop is untranslated 0x08928930, RA 0x08932DF4,
SP 0x09FC3EB0, current UID 0x106. Nine threads and the same three context
switches remain; Bgm0/Bgm1 are ready and unexecuted, retaining separate index
copies. Regular mutexes remain at two balanced acquire/releases; lightweight
mutexes have 73 balanced boot pairs. No audio import or output was added or
exercised by this new path. Prior object graphs, paused stacks/contexts, pending
callbacks and argument copies remain checked. Next: review 0x08928930 and its
first helper 0x0892811C, which static inspection shows setting up another pool.
That helper has not run. No renderer/title screen, gameplay, saves, interpreter
or JIT fallback is claimed.

The following increment translates 0x08928930, its pool helper 0x0892811C and
object constructor 0x0892FE14 (133 routines). The same --thread-args mode now
returns from this initializer using existing services. Global 0x08AC9DA0 holds
a 448-entry pool of four-byte records. Global 0x08AC9DA8 points to an eight-byte
root (16 aligned), containing a 48-byte object and a descriptor for a 64-entry
pool of 64-byte records. Both new pool bitmaps are clear.

The new object uses the existing base constructor: its game-generated serial
ID is 33, its final vtable is 0x08AF3370, and its initialized link/state fields
are zero. The original 32 slots retain their own IDs and vtables. Checks validate
the exact eight new allocations, both descriptors/backing buffers/bitmaps,
root/object links and initialized object fields, plus the prior twelve pool
allocations as twenty distinct blocks. Used heap bytes increase by 6128 to
55216; the complete partition now has 80 blocks. Lightweight mutexes have 81
balanced boot lock/unlock pairs, with the regular mutexes still at two each.

The next strict stop is untranslated 0x08927910, RA 0x08932DFC,
SP 0x09FC3EB0, current UID 0x106. Bgm0/Bgm1 remain ready and unexecuted;
their copied arguments and committed IDs remain checked. No new HLE, audio
service, interpreter or JIT was introduced. This validates fresh initialization
only: the optional existing-pool cleanup branch in 0x0892811C has not run and
its cleanup target remains untranslated. Next: review 0x08927910 and its
reachable constructor 0x08927680. No audio output or title screen is supported.

The next increment adds initializer 0x08927910, its 0x08927680 constructor,
three collection helpers at 0x08A2BAC8/0x08A2BC10/0x08A2BD58 and getter
0x0892DBA8 (139 routines). Fresh native startup now completes all four
initialization calls at the start of MyThread-Sound-Main. The getter returns
the real main sound object; the worker's loop takes its zero-flag processing
branch and stops at untranslated 0x0892D8BC, RA 0x08932E28, SP 0x09FC3EB0,
UID 0x106, with a0 equal to global 0x08ACA178. The processing function has not
executed and no iteration is complete.

Global 0x08AC9D98 now points to a root (4 bytes requested/16 aligned) and
collection object (28 requested/32 aligned). The collection contains three
16-byte containers, each with a 32-entry pool of 16-byte nodes and one initialized
sentinel. Their bitmaps have only bit 0 set. It also holds a type-2 sync object
with real lightweight mutex UID 0x2005 and two empty 32-entry pools of 12-byte
and 8-byte records. Checks validate descriptors, exact backing allocations,
bitmaps, root/container/sentinel links, initialized node fields, collection flag,
sync fields and host/guest mutex association.

This adds 21 allocations and 2656 used bytes. The checked heap is now 101 blocks/
57872 used bytes; collection/pool checks cover 41 distinct allocation blocks
across the earlier and new graphs. Six lightweight mutexes have 102 balanced
boot lock/unlock pairs. Both regular mutexes remain unlocked after two each.
No HLE service was added: existing memory, pool and lightweight mutex models
handled this observed setup. Wider container fallback/lifecycle behavior is
not established by the successful 32-entry construction path.

Nine threads and the prior three context switches remain. Bgm0/Bgm1 are ready
and unexecuted, retaining copied indices and committed IDs. Earlier objects,
paused stacks/contexts and pending callbacks remain checked. Next: inspect and
translate the main processing function. No audio import/output, title screen,
gameplay, saves, interpreter or JIT fallback is claimed.

The processing increment adds 0x0892D8BC, its first-state handler 0x0892C3E4,
device-present/request helpers 0x0891D4F4/0x0891D51C and thread-table lookup
0x08932610 (144 routines). Native execution takes the real seven-entry jump-table
dispatch for state 1, observes the initialized device object and begins the first
of three device requests, using index 0 from the game's constant table.

The request acquires semaphore 0x4000, marks slot 0 pending and resolves device
thread UID 0x102 from the committed game table. It then stops at missing
sceKernelWakeupThread (ThreadManForUser NID 0xD59EAD2F), PC 0x08A2F760,
RA 0x0891D58C, SP 0x09FC3E70, current UID 0x106. The name/NID was verified
by the first little-endian SHA-1 word. No wakeup HLE was bound or success returned.

At this in-progress checkpoint, semaphore count is 0 with two acquisitions and
one signal, zero semaphore waiters and sync-wrapper recursion count 1. Slot 0
is (-1,1); the other seven slots remain (-1,0). The device's accepted-request
counter is still 0 because the wake call has not returned. The device thread
remains asleep at its old continuation and the sound state remains 1. Checks
require this held-token/pending-request state, the target UID and the complete
live processing/handler/request call chain; they do not force an unlock for a
tidy diagnostic result.

Heap accounting stays at 101 blocks/57872 used bytes, with six lightweight
mutexes and 102 balanced boot pairs. Other thread states, pool/object graphs,
child argument copies, paused stacks/contexts and pending callbacks remain
checked. Only the first state/request is exercised; other processing handlers
remain untranslated. No complete iteration, device work, audio output or title
screen is claimed. Next: implement real wakeup/readiness and wake-credit behavior
after checking its service contract. No interpreter/JIT fallback is involved.

### Wakeup and sleep credits

New --wakeups mode binds sceKernelWakeupThread, retaining the earlier
--thread-args missing-service checkpoint. A supported sleeping target becomes
ready without a credit increment. A supported live ready target gains one credit
per wake call. SleepThreadCB consumes one credit without blocking when callbacks
are not pending; its callback guard runs before consumption. New starts reset
credits. Self and unknown-ID errors are explicit. Behavior was checked against
[PPSSPP WakeupThread/SleepThread](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp),
without copying/linking implementation source.

Waking a sleeper uses priority/FIFO ready selection. A required preemption is
deferred until native frames unwind, with caller continuation/result saved.
Unsupported priority/IRQ/callback states stop before readiness changes. Credit
targets are deliberately limited to valid live ready threads; dormant targets,
other wait kinds, suspended states and cancel-wakeup behavior are unsupported.
Credits are bounded to 0x7FFFFFFF; exceeding that diagnostic capacity stops rather
than claiming unspecified overflow behavior. No idle/timer engine is added.

Actual sound processing now accepts all three device requests, marks slots
0/1/2 pending, increments the device request counter to 3 and releases the sync
semaphore after each request. The first wake makes UID 0x102 ready; two further
wakes leave it with two credits. Sound state becomes 2. Semaphore count is 1,
with four acquisitions/four signals including the earlier idle device pass,
zero semaphore waiters and game sync recursion count 0. The wake call itself
does not execute device work. Device priority 0x18 is lower than active sound
priority 0x12, so the device has not resumed and the prior three switches remain.

The next strict stop is missing ThreadManForUser::sceKernelDelayThreadCB,
NID 0x68DA9E36, PC 0x08A2F7F8, RA 0x0892D978, SP 0x09FC3EA0,
current UID 0x106, a0=100 microseconds. No delay elapsed or scheduling transition
is fabricated. The processing function has not returned, so no full iteration
is claimed. Corpus remains 144 routines. Heap remains 101 blocks/57872 used
bytes; earlier object graphs, Bgm argument copies, paused contexts/stacks and
pending callbacks remain checked. Bgm0/Bgm1 remain ready and unexecuted.

Synthetic tests cover nonpreempting wake, credits and their sleep consumption,
deferred native continuation, selection of a better already-ready thread,
self/unknown errors, isolation, callback guards and rollback on refused states.
They do not establish general wake/suspend/timing support. Next: a real timed-wait
model before allowing DelayThreadCB to return. No audio, title screen, gameplay,
saves, interpreter/JIT or publishing is implied.

### Diagnostic virtual timed wait

New --timed-waits mode binds DelayThreadCB with a bounded virtual deadline and
separate delay state. The previous --wakeups mode retains its missing-delay
checkpoint. The delay saves the eventual return continuation/result, blocks
the caller and defers selection of the best ready thread until native frames
unwind. Delayed threads cannot be started or selected as ready; the existing
sleep, semaphore and WakeupThread contracts do not silently release a delay.

The timing profile follows reviewed [PPSSPP delay normalization](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp):
requests below 200 us use 210 virtual us, others add 10 us. This is an explicit
diagnostic profile, not a hardware-accurate PSP clock. Zero/one-us behavior,
pending callbacks, idle-only waits, a second outstanding delay and overflowing
deadlines are unsupported and stop before wait-state mutation. No source was
copied or linked. There is no automatic instruction/cycle accounting, host-time
sleep or native game-clock advancement in this increment.

An explicit host diagnostic boundary can advance the virtual clock only after
Runtime::run has returned with reason Virtual clock boundary. Unknown stops
and pending switches refuse advancement. A deadline makes its waiter ready only
when reached; required priority preemption uses the existing deferred switch.
Expiry with unsupported callback/IRQ state refuses without clock/readiness changes.
This boundary API is tested synthetically and is not called in the native probe.

Actual native execution now blocks UID 0x106 with saved PC 0x0892D978,
SP 0x09FC3EA0 and deadline 210 at virtual time 0. It switches to UID 0x102,
verifies its paused context/stack before resumption and returns from the device's
earlier idle/sleep pass. The device then stops at missing
sceDisplayWaitVblankStartCB (sceDisplay NID 0x46F186C3), PC 0x08A2F6B8,
RA 0x08932CFC, SP 0x09FD36B0. The API name/NID was checked by SHA-1.
No vblank occurred and sound-main's timer has not expired. Its saved return
value 0 is pending, not an executed return.

There are four actual switches, two caused by waits. Device request count 3,
pending slots 0/1/2, two wake credits and all heap/object/mutex state remain
unchanged; the queued device work has not been processed after this wake.
Paused contexts now belong to user_main and sound-main, rather than the resumed
device. Both Bgm workers remain ready and unexecuted. Corpus remains 144 routines.
Next: review vblank wait semantics and expand virtual timing deliberately; the
single-delay diagnostic model is not a general PSP scheduler or display emulator.
No audio output, rendered frame, title screen, interpreter/JIT or publishing.

### Overlapping virtual vblank and delay waits

New --vblank-waits mode enables multiple virtual deadlines and binds
sceDisplayWaitVblankStartCB. Existing modes retain the single-delay guard and
their previous frontiers. The virtual cadence is 60000/1001 Hz with phase zero
and integer-microsecond deadlines rounded upward using rational arithmetic;
the first starts are 16684, 33367 and 50050 us. This is a defined diagnostic
profile, not GPU scanout or hardware-accurate initial display phase.
The wait behavior and cadence were reviewed in
[PPSSPP sceDisplay.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceDisplay.cpp).
No implementation code was copied/linked.

Delay and vblank waiters share the virtual deadline queue but retain distinct
wait types and expiry counters. Expiry orders deadlines first, then wait
registration order; ready selection still uses priority/FIFO. Callback/IRQ or
other unsupported expiry conditions refuse the whole batch before clock or
readiness mutation. The explicit safe-boundary rule remains: no automatic
CPU/host-time accounting, idle engine or advancing across unknown stops.
No display mode, framebuffer, rendering, vblank interrupt or callback delivery
is implemented by this wait API.

Native device UID 0x102 now waits until virtual 16684 us, with saved continuation
0x08932CFC/SP 0x09FD36B0. Sound-main UID 0x106 remains delayed until 210 us.
Virtual time is still 0 and neither wait expired. The scheduler selects and
actually resumes user_main UID 0x100, which commits sound-main ID 0x106 at game
table index 5 and then requests table index 0. The next strict stop is unsupported
CreateThread attributes/options, PC 0x08A2F7D0, RA 0x08932488,
SP 0x09FDF9D0. Arguments are name 0x08A703D0, entry 0x08932904, priority
0x20, stack 0x8000, attributes 0x4000, options 0. No new thread/stack is allocated.

PSPSDK identifies 0x4000 as enabling VFPU access:
[pspthreadman.h](https://github.com/pspdev/pspsdk/blob/master/src/user/pspthreadman.h).
That flag remains explicitly rejected pending review of VFPU initial state and
the pinned framework's instruction support; retained VFPU registers alone do
not establish correct VFPU execution.

Five native switches have occurred, three caused by waits. Nine thread objects,
101 heap blocks/57872 used bytes, semaphore/device requests, object graphs,
mutexes and copied Bgm arguments remain checked. Paused contexts belong to
sound-main and the device; Bgm workers remain ready/unexecuted. Synthetic tests
verify simultaneous deadlines, rational cadence/overflow, no early expiry,
registration-order release, actual continuation after expiry and atomic refusal.
No native timer expiry, audio, rendered frame, title screen or interpreter/JIT.

### Opt-in VFPU thread creation

The pinned decoder, emitter, CPU helpers and tests were inspected for actual
VFPU lowering and unsupported stops. New --vfpu-threads mode admits the observed
0x4000 flag with null options, preserving the old nineteen modes. Started VFPU
threads receive neutral prefixes and reviewed control values, plus explicit
diagnostic NaN lane poison; they do not inherit the parent's VFPU state.
This does not implement disabled-coprocessor faults or ChangeCurrentThreadAttr.
The reference profile and instruction-coverage limits are in
[vfpu-review.md](vfpu-review.md). No source was copied/linked.

The separate Build-VfpuProbe.ps1 generates a synthetic ELF and AOT C++, compiles
and executes vector-add, vector zero/identity and integer-immediate operations.
It also requires an unknown VFPU encoding to stop without changing lane data.
Tests verify all initial controls/lanes and preservation of parent state. The
lane poison is a diagnostic choice, not a hardware guarantee. Other VFPU
families/edge behavior remain unvalidated; successful synthetic arithmetic does
not establish game-side VFPU compatibility.

Native startup creates UID 0x109, MyThread-Main, entry 0x08932904, priority 0x20,
attributes 0x4000, stack [0x09FA4000,0x09FAC000). It is ready with neutral
controls, independent lanes, SP/FP/RA 0x09FABEC0 and K0 0x09FABF00. It has not
executed: its equal priority does not preempt active user_main. The game commits
table index 0 to 0x109. Ten threads now exist; five switches and the pending
virtual delay/vblank deadlines remain unchanged at time zero.

Two reviewed startup-status helpers are translated (146 game routines). They
reach missing sceKernelGetThreadExitStatus, NID 0x3B183E26, PC 0x08A2F7B8,
RA 0x08932584, SP 0x09FDF9E0, current UID 0x100, queried UID 0x101.
The name/NID was verified by SHA-1. No exit status is fabricated. All prior
heap/object, callback, mutex, child argument and paused-stack/context checks
remain. Next: implement the observed thread-status query contract. Native VFPU
execution, timer expiry, audio, rendering, title screen and interpreter/JIT remain absent.

### Read-only thread exit-status query

New --exit-status mode binds sceKernelGetThreadExitStatus (0x3B183E26).
Unknown IDs return 0x80020198 with no implicit UID-0 self alias. A created,
never-started dormant thread returns 0x800201A2; a known running, ready, sleeping,
semaphore-waiting or timed-waiting thread returns 0x800201A4 (not dormant).
The start transition now records that a thread has started. A started thread
with no represented live state stops because its completed lifecycle/status is
unknown. Inconsistent flags also stop; no exit value is guessed.
Behavior was reviewed in [PPSSPP GetThreadExitStatus](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp).
No implementation source was copied/linked.

The query changes only its return register and a bounded diagnostic UID trace;
it does not change readiness, perform a switch, write guest memory or advance
time. The trace stops at 4096 queries rather than silently dropping evidence.
Tests cover represented live states, initial dormancy, unknown IDs with an active
caller, isolation, read-only guards, inconsistent states, unknown completion
lifecycle and diagnostic-capacity refusal.

Native startup queries UIDs 0x101/0x102/0x103/0x104/0x105/0x106/0x109 in order.
The real game helpers consume their not-dormant results and return to user_main,
which calls sceDisplayWaitVblankStartCB. That call stops at its existing pending-
callback guard: PC 0x08A2F6B8, RA 0x088F0EE0, SP 0x09FDFA00, current UID
0x100. User_main owns pending memory-stick and power notifications; neither is
delivered/discarded and no new vblank wait is enqueued. The earlier sound delay
and device vblank wait remain pending, virtual time is zero and the prior five
switches are unchanged.

Ten threads, 146 game routines, the 101-block/57872-byte heap, object graphs,
mutexes, copied arguments and paused contexts/stacks remain checked. Main/Bgm
workers remain ready and unexecuted. Next: owner-specific callback delivery and
its real game/service requirements, without acknowledging callbacks through
fake bodies. Thread exit/termination remain unimplemented. No game-side VFPU
execution, audio, rendered output, title screen or publishing has occurred;
no interpreter/JIT is enabled.

### Separate callback body execution probe

The new callback probe executes the real pending memory-stick and power bodies
in owner 0x100's context, at the unwound startup stop. Both return zero, and
their expected game-memory effects are checked. Captured notifications transfer
to an in-flight record before execution; new notifications remain independent.
Verified returns restore the entire interrupted CPU. Unsupported bodies preserve
their actual stop and in-flight evidence; nonzero-return deletion stops.
All protected owner-stack bytes and all other thread stacks/contexts remain
intact, with unchanged ready queue, switches and virtual time.

This separate experiment ends before enrolling/resuming the native vblank wait.
The standard boot checkpoint still has pending callbacks. General callback wait
integration, deletion, nesting and cross-module GP remain unsupported. See
[callback review](callback-review.md) for the code review, arguments, effects,
test coverage and unexecuted paths. This uses 149 AOT game routines, bounded PSP
service models and no interpreter/JIT; no audio or rendered output is claimed.

### Initial running-owner callback/vblank continuation

The separate --callback-wait mode records the owner/context/time/deadline before
the two real callback bodies. It re-enters the actual vblank wrapper only after
verified callback returns, no remaining notifications and unchanged complete CPU,
owner and virtual time. The existing handler stages a real wait; user_main stays
blocked and the scheduler selects Main. This adds one vblank wait and the sixth
switch, without expiry or returning user_main past its wait.

Main's actual 32-byte entry prologue now runs and stops at missing
sceKernelChangeCurrentThreadAttr (a0=0, a1=0x4000). That service remains unbound.
The new corpus has 150 game routines; earlier corpora/checkpoints are preserved.
The mode checks the precise new stop, Main CPU/stack state, all three paused
contexts/stacks, callback effects, wait records, unchanged time and startup heap.
This narrow zero-elapsed diagnostic continuation does not implement general
callback scheduling, elapsed/near-boundary timing or display hardware. See
[callback wait review](callback-wait-review.md). No game-side VFPU execution,
rendered output, title screen, audio, interpreter/JIT or publishing is claimed.

### Observed current-thread VFPU attribute request

The separate --main-attributes mode validates sceKernelChangeCurrentThreadAttr
(0xEA748E31), rejecting illegal mask bits with 0x80020191. A known consistent
running owner may retain existing attributes without resetting CPU/vector state;
the accepted masks and before/after values are recorded. Actual permission-bit
toggles remain explicit unsupported stops, as do inconsistent owner/identity or
trace exhaustion. This supports Main's actual request (0, 0x4000) on its already
VFPU-enabled thread; it does not establish runtime VFPU permission enforcement.

Actual Main FPU-control setup now runs, then the recompiled readiness helper
returns zero from the real zero-valued game global. Main blocks on vblank rather
than advancing initialization. A seventh switch selects Disc UID 0x103, stopping
at its untranslated entry 0x08932BF4. All four paused stacks/contexts and exact
Main register/FCR31 effects remain checked. The corpus has 151 game routines;
no native timer expiry, vector instruction execution, audio or rendered output
has occurred. See [thread attribute review](thread-attribute-review.md) for
primary references, accepted cases, tests and limits.

### Disc startup and UMD callback registration

The 153-routine --disc-start probe executes actual Disc entry/initialization and
creates callback 0x3003 (entry 0x08902140, common zero) under owner 0x103. The
game saves its ID at 0x08AC97B0, then reaches missing sceUmdRegisterUMDCallBack.
This callback's body remains untranslated/unexecuted, with no pending signal.

The --umd-registration mode validates the prior exact checkpoint, binds only
that registration service and records the real callback in a single drive slot.
Known callback IDs can replace the slot; invalid IDs return 0x80010016. Ownership,
pending notifications and guest memory remain unchanged. No notification is
invented. Trace exhaustion stops before mutation. The next real game call stops
at unbound sceUmdCheckMedium, PC 0x08A2F500 / RA 0x08902238.

This registration model does not report media presence, activate/mount a disc,
read the ISO or satisfy a drive wait. Four paused stacks/contexts, all pending
waits, ready queue and zero virtual time remain checked. Readiness is still zero,
and there is no rendered output/audio or interpreter/JIT fallback. Primary
review, test coverage and next requirements: [Disc review](disc-start-review.md).

### Verified dump-backed medium presence

The separate --umd-medium binary binds sceUmdCheckMedium only after verifying
the previous missing-query checkpoint and opening the user's actual reviewed
ISO read-only. It streams and matches the entire pinned image hash through a
held handle, checks size/primary-volume fields and returns inserted=1 from
that backing image. Failed/unreviewed inputs stop, never masquerade as an empty
drive or a successful insertion. The explicit-empty profile is unit-tested only.

The real inserted branch reaches unbound sceUmdActivate(1, "disc0:") at
PC 0x08A2F528 / RA 0x08902258. No readiness, activation success, notification,
wait satisfaction or filesystem result is invented. The query changes only its
return value and bounded host query count; preserved contexts/stacks, scheduling,
zero time/expiry and heap remain checked. Windows read sharing prevents ordinary
conflicting writes/delete/rename while held. Media identity verification reads
the host ISO; recompiled game code has not read its asset files. Detailed source
review, actual identity and test coverage: [medium review](umd-medium-review.md).

### Pending verified-image activation request

The --umd-activate mode validates mode/name, owner, compiled SDK, backing image,
callback and capacity before accepting the actual mode-1 "disc0:" request.
It queues one owner-0x103 notification (callback 0x3003, argument 0x32), records
an unexpired 4000-us activation deadline and returns request acceptance. Mode 2,
completion, mounting and general drive readiness remain unsupported. The
deadline is not yet integrated into global timer delivery; activated stays false.

The game next calls unbound sceUmdWaitDriveStat(0x20) at PC 0x08A2F510 /
RA 0x08902260. No new wait enrolls or completes, and no callback runs. Existing
thread waits, paused stacks/contexts, readiness, heap and zero time remain
checked. The notification argument is distinct from an implemented drive-status
query or completed filesystem activation. Source review, naming differences,
tests and remaining requirements: [activation review](umd-activation-review.md).

### Initial unsatisfied non-CB UMD drive wait

The --umd-drive-wait mode supports only the actual pending-activation mask 0x20
case. The import stages a deferred UMD handoff, saving Disc's continuation, and
the scheduler commits the wait only after guest frames unwind. Disc retains a
distinct waiting_umd mask and its pending notification; it neither returns past
the wait nor delivers a callback. No drive readiness or completion is supplied.

The eighth switch selects Decode UID 0x104; execution stops at its untranslated
entry 0x08932BA4. All five full paused contexts/stacks, switch history, existing
waits, notification, heap and zero time remain checked. Thread selection, status,
restart/wakeup/timer guards recognize the new wait; unrelated wake mechanisms
cannot release it. General/satisfied/CB/timeout waits and completion remain
unsupported. Reference review and tests: [drive wait](umd-drive-wait-review.md).

### Actual Decode object and pool construction

A separate 156-routine corpus adds Decode entry/initialization/construction.
The game allocates its real object and eight-record pool through previously
translated helpers, commits its pointer and calls untranslated 0x0892FF50.
No new HLE success, fabricated object or readiness result is supplied. The
routine's registration role is inferred from inspected root/link operations.

Manager accounting now verifies 105 blocks/92176 used bytes, the four distinct
new allocations and every previous used allocation's unchanged payload. Native
checks validate object/descriptor/bitmap/serial/vtable fields, live frames,
paused contexts/stacks and unchanged scheduling, Disc wait/notification and
pending activation. No Decode processing or completed registration is claimed.
Existing PSP service models remain; execution has no interpreter/JIT fallback.
Detailed inspection, limits and next step: [Decode review](decode-start-review.md).

### Actual Decode shared-root registration

The 157-routine --decode-register corpus adds the inspected registration body.
Game code allocates/constructs a shared root, links the Decode object through
the existing AOT helper and returns from initialization. No host replacement or
synthetic readiness is supplied. The next stop is untranslated 0x088FB8D8.

Native checks verify forward/back links, distinct 48-byte root allocation,
serial/vtable/frame effects, 106 manager blocks/92224 used bytes, prior payloads
and all five paused full stacks/contexts. The nonempty-root branch is compiled
but unexercised. Existing PSP service models and pending activation remain;
no processing or game compatibility is claimed. Details:
[registration review](decode-registration-review.md).

### Actual Decode empty-list path and sleep

The 160-routine --decode-idle mode executes the real pointer-based readiness
test/getter and pending-work routine. With the actual work list empty, game code
looks up Decode's UID, sets its own sleep flag and reaches the existing
SleepThreadCB service. No readiness result, work record or new HLE success is
invented. The ninth switch commits Decode's sleep and selects Data UID 0x105,
stopping at untranslated entry 0x08932B54 before Data executes.

Native checks require the UID-bearing row, sleep-flag transition, live frames,
six paused full stacks/contexts, unchanged heap/links/payloads and pending Disc
wait/notification/activation. The populated-record branches and actual decoding
remain untested. Existing PSP service models and all media limitations remain;
there is no interpreter/JIT fallback. Details: [idle review](decode-idle-review.md).

### Actual Data state construction

The separate 163-routine --data-start corpus executes Data's real constructor
through existing AOT helpers and the established lightweight-mutex service.
Its root, mutex, two base records and 64-slot pool add seven allocations. Native
checks require 113 manager blocks/98880 used bytes, object/bitmap/serial/mutex
fields and byte-for-byte preservation of all prior allocation payloads.

Game code commits the root pointer at 0x08AC96C8, then reaches untranslated
0x088F8F80. Main's previous vblank wait remains; no host readiness result or
resumption is forced. The six paused full contexts/stacks, pending media state,
ready queue and zero time remain checked. Data initialization/file access is
still incomplete, with no new HLE/fallback added. Details:
[Data startup](data-start-review.md).

### Data auxiliary pools and real initialization return

The 165-routine --data-pools corpus adds the actual two-pool initialization
helper and Data getter. Native game code builds 80-by-40-byte and 64-by-1-byte
pools, returns from initialization, executes the real pointer-based readiness
test/getter and calls untranslated processing entry 0x088FB1F0.

Six additional allocations bring manager totals to 119 blocks/102272 used
bytes. Descriptor/data/bitmap sizes, empty bitmaps, distinct allocations, all
prior payloads and six paused full contexts/stacks remain checked. Main and
media waits remain untouched at time zero. No host readiness, new HLE success,
processing or filesystem result is invented. Details and limitations:
[Data pools](data-pools-review.md).

### Actual Data empty-list mutex/idle sleep

The 166-routine --data-idle mode executes the Data processing routine's real
empty-list branch. It locks/unlocks its existing mutex, records no progress,
sets its own UID-bearing row's sleep flag and reaches established SleepThreadCB.
No record, filesystem result or HLE idle-success replacement is fabricated.

The tenth switch commits Data's sleep and selects Bgm0 UID 0x107, stopping at
untranslated entry 0x08932EB8 before it executes. Seven full paused stacks/
contexts, heap/pool/mutex invariants, switch history and pending media state
remain checked at time zero. Record-processing branches and audio remain
untested. Source inspection and limits: [Data idle](data-idle-review.md).

### Actual Bgm0 entry and channel lookup

The 168-routine --bgm-start mode executes the actual Bgm0 thread entry and
channel-table lookup. It reads channel zero from its owned argument copy,
obtains the existing sound-worker object and passes it to untranslated
processing routine 0x0892A78C. No audio operation or HLE service is added.
Full live CPU/stack effects, all prior heap payloads, seven paused contexts,
thread queues and pending media/timers remain checked. Virtual time stays zero.
Details and limits: [Bgm0 startup](bgm-start-review.md).

### Actual Bgm0 empty-work processing

The 169-routine --bgm-process mode executes Bgm0's actual processing body on
the initial empty-work state. Existing translated synchronization helpers and
the uncontended kernel mutex model handle two real lock/unlock pairs. The game
then computes idle handler 0x08929E1C through its table and stops before that
untranslated handler executes. There is no replacement indirect-call result.

Full CPU/stack effects, unchanged heap payloads, kernel mutex counters and final
ownership, seven paused contexts and pending media/timers remain checked.
No new HLE service or audio work is added. Scope: [Bgm0 processing](bgm-process-review.md).

### Actual Bgm0 idle handler and sleep

The 170-routine --bgm-idle mode executes the real idle handler through the
existing indirect call. It uses the established kernel mutex model for a third
lock/unlock pair, then sets its own thread row's sleep flag through the actual
worker wrapper and calls SleepThreadCB. No new service is implemented.

The eleventh switch commits Bgm0's sleep and selects Bgm1 0x108. The diagnostic
checkpoint ends before Bgm1's already translated entry executes. Eight full
paused stacks/contexts, full live CPU/stack effects, unchanged heap payloads,
mutex counters/ownership and pending media/timers remain checked. No audio is
established. Scope and untested branches: [Bgm0 idle](bgm-idle-review.md).

### Actual Bgm1 channel-one startup and sleep

The --bgm1 mode uses the same 170-routine corpus to run Bgm1 through its actual
copied channel-one argument, separate worker/mutex, initial empty-work branch
and real SleepThreadCB path. No new HLE or translated routine is added.
Three additional lock/unlock pairs bring kernel counts to eight of each with
both mutexes unlocked. The twelfth switch reaches untranslated Background entry
0x08932B1C before any of its instructions executes. Nine full blocked stacks/
contexts, all used heap payloads and pending media/timers remain checked.
No audio work is established. Details: [Bgm1](bgm1-review.md).

### Actual Background initializer and queue

The 174-routine --background-start mode executes Background's cold initializer,
constructor and getter. Existing manager/pool/mutex helpers create six real
allocations, an eight-slot pool with one occupied sentinel and lightweight mutex
UID 0x2007. Guest state and host registration must agree; no service is added.
The initializer returns and the getter passes the published root to untranslated
processor 0x08931CD8, stopping before its body. Nine full blocked stacks/contexts,
exact deadlines, prior heap payloads and pending media remain checked at time
zero. Scope and limits: [Background startup](background-start-review.md).

### Actual Background empty queue and unsupported last-thread sleep

The 178-routine --background-idle mode executes queue cleanup and index-zero
lookup on the real empty sentinel list. Actual game code obtains no job,
releases its mutex, sets its own thread-row flag and requests SleepThreadCB.
The existing scheduler refuses because there is no ready thread to switch to;
tests require other switch prerequisites valid. No HLE behavior is added.

Background remains running at the refused import, with no staged handoff or
success return. The earlier nine blocked contexts/stacks and exact deadlines,
queue/mutex/heap invariants and pending media remain checked at time zero.
Automatic idle parking/time advancement is the next missing service behavior,
not established by this checkpoint. Details: [Background idle](background-idle-review.md).

### Opt-in last-thread sleep and earliest-timer resume

The --idle-resume mode enables a staged SleepThreadCB idle transition. After
native frames unwind, the new bounded commit API parks the last runnable thread,
expires only the earliest timer group and restores the priority/FIFO-selected
full context. Earlier modes retain their refusal. This is project-owned PSP
service emulation; no game function, interpreter or JIT is substituted.

An external-event horizon prevents advancing past or coinciding with unhandled
media events. Invalid stops/contexts/timers, callbacks, missing deadlines and
interrupt-disabled state refuse before committing. Independent tests cover
those boundaries, CPU preservation and expiry ordering.

Actual Background sleep now leads to SoundMain's existing 210-us delay expiry,
the thirteenth switch and real recompiled continuation, stopping at untranslated
state-two routine 0x0892C46C. Vblank waits and 4000-us UMD activation remain
pending. General idle event delivery and last-thread delay/vblank remain
incomplete. Scope and evidence: [Idle resume](idle-resume-review.md).

### Actual SoundMain state-two completion polling

The 180-routine --sound-state2 mode executes the real three-request polling
loop and completion predicate. Existing semaphore services handle three real
acquire/release pairs, ending at count one with no waiters. All three slots
remain pending, so actual game code retains state two and calls DelayThreadCB(100).
No completion result or new HLE behavior is supplied.

The empty ready queue causes the current timed-wait model to refuse. SoundMain
remains running at the import, no second deadline is installed, and time remains
210 us. Nine blocked stacks/contexts, unchanged heap, pending media/vblank and
prior registry checks remain intact. Next missing behavior: last-runnable timed
wait, distinct from the implemented last-thread sleep. Scope: [Sound state two](sound-state2-review.md).

### Opt-in last-runnable timed waits

The --idle-delay mode stages a timed idle wait with the actual continuation,
prospective deadline and timer order, then commits only after native unwinding.
The earliest existing or newly staged thread timer controls expiry; equal-time
selection uses priority/FIFO. Self resumes preserve full CPU state and do not
inflate guest-thread handoff counters. Independent sleep/delay/vblank tests
and new timed-idle refusal/ordering tests cover this extension.

Actual SoundMain performs eighteen additional timer resumes and real polling
iterations, ending at time 3990. The next staged deadline 4200 cannot commit
past the earlier UMD event at 4000. Activation and requests remain pending.
Full SoundMain stack/CPU, nine blocked contexts, heap and prior service checks
remain validated. External-event delivery and last-thread vblank are still
incomplete. Scope and counts: [Idle delay](idle-delay-review.md).

### Backed activation event and non-CB drive-wait wake

The --umd-event mode validates real ISO9660 lookup/metadata reads from the same
locked hashed image before completing the scheduled 4000-us activation event.
The new scheduler commit installs SoundMain's 4200 timer and wakes the observed
single non-CB readable waiter, Disc, without another notification or callback
delivery. No earlier/tied timer or backend failure is skipped.

Disc's actual continuation reaches missing sceUmdUser::0x87533940
(sceUmdReplaceProhibit). Full CPU/stack, nine other blocked contexts/deadlines,
heap and prior registry checks remain validated. Callback 0x3003 and game UMD
status globals stay untouched. The filesystem backend is a bounded host-side
read-only subset; guest IO handles, disc0: mounting and other UMD operations
remain incomplete. Sources/tests/limits: [UMD event](umd-event-review.md).

### Replacement prohibition and real Disc initializer

The --umd-prohibit mode binds sceUmdReplaceProhibit to explicit initially-disabled
replacement policy. Prohibition clears permission and returns its documented
idempotent success; tests cover both transition and already-prohibited cases.
Permit, swap/eject and host replacement integration remain unsupported.

The 182-routine corpus then executes the game's zero-flag readiness getter and
real Disc initializer. It allocates one 272-byte payload and stops before
constructor 0x088FBCDC, leaving the publishing global zero. No readiness or
constructed-object result is supplied. Nine blocked stacks/deadlines, all older
payloads and pending callback remain checked at time 4000. Scope: [UMD prohibition](umd-prohibit-review.md).

### Actual Disc constructor prefix and first record

The 183-routine --disc-ctor mode executes the constructor's actual prefix,
existing lightweight-mutex service and record initialization helpers. It creates
mutex UID 0x2008 and the first record, with checked host/guest state and one
real serial-counter increment, then calls untranslated aligned allocator
0x08930D4C for 0x30000 bytes. No service or allocator result is substituted.

The global object remains unpublished; the first buffer and later constructor
work have not executed. Manager accounting is 128 blocks/102960 used bytes,
with old payloads, nine blocked contexts/deadlines and pending notification
checked at time 4000. Scope and next step: [Disc constructor](disc-ctor-review.md).

### Actual aligned Disc buffer allocations

The 184-routine --disc-buffer mode adds the game's 64-byte alignment allocator
and uses existing manager/mutex services. Real game code constructs two records
and allocates two separate 192 KiB buffers plus alignment overhead. Markers,
records, restored manager mode and exact heap partition/accounting are checked:
131 blocks/496368 used bytes. No host allocator result substitutes for game code.

Execution stops before untranslated helper 0x088FBBE8. The object is still
unpublished, with no file handle/asset read or readiness result. Nine blocked
contexts/deadlines and pending UMD callback remain checked at time 4000. There
is no interpreter/JIT fallback. Scope: [Disc buffers](disc-buffer-review.md).
### Disc constructor return and object publication

The 185-routine --disc-finish mode adds the complete helper at 0x088FBBE8.
On the observed zero-argument path it writes a field and returns without a PSP
service call. Real constructor/initializer code clears final flags, restores
its caller's registers/stack and publishes the constructed object at 08AC96F0.
Existing object graph, buffers, mutex and manager checks remain in force.

Execution stops at untranslated existence test 0x088FC08C, before file IO or
virtual processing. Other helper paths can call missing device control and
are untested. This step adds no host service or fallback; PSP service models
remain necessary. Scope: [Disc completion](disc-finish-review.md).
### Disc processing and explicit pending-callback stop

The 188-routine --disc-process mode adds the real existence/accessor and
virtual processor. The tested empty-state path locks/unlocks its existing
mutex, then the worker wrapper calls sceKernelSleepThreadCB (82826F70).
The pending UMD callback triggers the service's existing explicit unimplemented
delivery stop, before wait enrollment. Callback count/argument, all other
contexts and timers remain intact; scheduler resume refuses this stop.

No service was faked or relaxed. Game UMD flags stay zero until the callback
actually executes. Next: implement and test callback-enabled sleep delivery
and continuation. Scope: [Disc processing](disc-process-review.md).
### UMD callback and bounded SleepThreadCB continuation

The 189-routine --umd-callback-sleep mode adds the real UMD callback body and
an explicit unwound running-owner continuation. Existing dispatch executes the
callback with its actual count/argument/common values; recompiled code sets
the game media flags. Full CPU restoration precedes retrying the real sleep
import. Disc then stays sleeping while the scheduler selects SoundMain at
4200; its real polling reaches the next staged 4410 delay.

This adds a bounded callback/wait integration path, not a replacement for game
code or a general asynchronous callback scheduler. Nested/elapsed callbacks,
already-sleeping owners, nonzero-return deletion and wake-credit/ready-competitor
continuations remain unsupported. No guest asset IO or audio completion is
claimed. Tests/scope: [UMD callback sleep](umd-callback-sleep-review.md).
The same mode then performs 59 more real SoundMain polling cycles and selects
DevModule's saved continuation at the first 16684-us vblank timer boundary.
Three vblank waits expire; user_main and MyThread-Main become ready, SoundMain
stays delayed to 16800 and Disc stays asleep. No next DevModule instruction or
rendered frame is claimed. Final checks cover 241 semaphore pairs, all stacks,
CPU contexts and the unchanged heap before an explicit diagnostic stop.
### First DevModule request and missing utility-module loader

The 190-routine --dev-resume mode adds the real module-ID mapper and executes
DevModule after its first vblank. Request zero maps to AVCODEC (300) and stops
at unbound sceUtilityLoadModule (2A2B3DE0). The device semaphore remains held,
with 242 acquires/241 signals; all three requests stay pending. No module load
or already-loaded state is faked. The ready threads, SoundMain's 16800 deadline,
UMD flags, heap and other contexts remain intact at time 16684.

The pinned VCS profile has potentially reusable partial audio support, but it
is not linked into FFIV and has missing imports/data-path limitations. A
stateful real backend and loader contract are needed before advancing these
requests. See [DevModule resume](dev-resume-review.md) and
[audio backend assessment](audio-backend-assessment.md).
### Provider-gated utility-module contract and memory decoder foundation

The new FF4_MODULE_CONTRACT probe retries the real utility import through a
stateful loader with explicit providers. No game provider is registered yet,
so AVCODEC is refused with full CPU/RAM preserved; requests remain pending.
Unit fixture providers test success/duplicate/dependency/failure/lifetime
contracts but are never installed in the game host.

A separate memory-only ATRAC3+ decoder now produces tested nonzero PCM from
the user's private disc-menu sample. It has explicit malformed/input/decode
errors and no host-file lookup. It is not wired to PSP ATRAC APIs, streaming,
loop/seek/trimming or playback, and it does not imply module availability.
Scope: [module and decoder review](module-contract-review.md).
### Isolated SAS PCM mixing backend

SasPcmMixer now provides stateful 32-voice PCM dry/send mixing with explicit
envelope input, signed gains, looping/pause/end state, raw plane layout,
stereo input and saturation. Validation/staging preserves guest RAM and voice
positions on unsupported input. No PSP SAS ABI, ADSR or reverb result is faked;
no module provider is registered. The native AVCODEC stop is unchanged.
Tests and exact limits: [SAS PCM review](sas-pcm-review.md).

### Bounded VAG source backend

The isolated mixer can now consume raw mono VAG blocks as well as PCM. Five
predictors, signed shifts, explicit loop markers/history, genuine EOF and
transactional failure/retry are tested. Unsupported headers throw rather than
silently ending audio. Audio source/output buffers explicitly require main
RAM; extra VRAM mirrors are unsupported. There are still no PSP SAS bindings,
envelope/pitch/effect implementations or module provider. The game remains at
the AVCODEC capability gate. Details: [VAG review](sas-vag-review.md).

### Explicit envelope numerical backend

SasEnvelope now models six configured curves and key-on/attack/decay/sustain/
release state with tested grain-height checkpoints, strict phase boundaries
and whole-batch rollback. It is separate from the mixer's source/voice state;
automatic ownership, PSP controls/packed SimpleADSR and timing/quantization
parity remain incomplete. No SAS import/provider is registered and AVCODEC
availability is unchanged. Details: [envelope review](sas-envelope-review.md).
### Coordinated owned-envelope voices

The isolated mixer now owns envelope/source/decoder/start state per voice and
commits them with output only after successful rendering. Pause freezes all;
source EOF clears the envelope and finished release stops a looping source.
Both late corrupt-block and late envelope-domain failures preserve complete
RAM and hidden voice state, with repair/retry matching an untouched control.
This is backend integration, not PSP service binding or proven source-timing/
quantization parity. The AVCODEC gate remains unchanged. Scope:
[voice integration review](sas-voices-review.md).
### Staged envelope/sample/gain quantization

Both mixer paths now round Q30 envelope height to Q15, round the enveloped
sample, then apply dry channel gains separately. Raw send buses retain Q12
fractions until all voices are summed. Signed ties, small samples, independent
numeric-oracle sweeps and 32-voice dry/send clipping pass. These are reference
arithmetic checks, not PSP hardware-parity proof. No SAS service/provider is
bound and the native AVCODEC stop is unchanged. Remaining controls and exact
limits: [quantization review](sas-quantization-review.md).
### Packed and masked envelope backend controls

Added SimpleADSR packed-word translation, selected rate/mode updates and
bounded sustain updates. Controls preserve live envelope/source/decoder state;
late invalid values cannot partially change earlier parameters. Independent
packed vectors, all low words individually, all masks and live PCM/VAG changes
pass. These are backend operations, not PSP bindings/default/error semantics.
All game SAS imports remain unbound and AVCODEC availability unchanged. Scope:
[envelope-control review](sas-envelope-controls-review.md).
### Gated SAS core/query adapter

An isolated adapter now validates initialization and implements state queries
through Runtime imports in tests. Valid production initialization explicitly
stops because the complete 3616-byte guest layout/defaults are not implemented;
no guessed 64-byte clear or driver pointer is used. Synthetic test layouts
exercise exact commit, identity, real mixer-derived queries and rollback, and
are never installed in the game. This adapter remains unbound in the FFIV
host. Scope: [core adapter review](sas-core-services-review.md).
### Actual FFIV SAS initialization wrapper

A separate probe now executes the game's recompiled 08A27818 wrapper against
the guarded adapter. Static callers supply grain 512; the real import receives
core 08B08980, 32 voices, stereo and 44100 Hz. Exact missing-layout refusal,
invalid-grain epilogue and already-initialized game guard pass with full-RAM
checks. This is isolated AOT evidence, not normal-boot progress or a successful
PSP init. Scope: [game init investigation](sas-game-init-review.md).
### Core-reference audit and isolated direct-access guard

A relocation audit finds 21 paired core-base constructions in argument register
4 and no relocated pointer words into the object. Reused low halves remain
505 unresolved candidates, not confirmed accesses or proof of safety. A guard
now surrounds scalar translated memory operations in the isolated game-init
probe. Alias/partial-overlap tests and an actual AOT positive-control trap pass;
the ordinary three probe cases still pass. The normal boot build is unguarded
and unchanged. Scope: [memory audit review](sas-memory-audit-review.md).
### Wider guarded wrapper probe

An isolated 0x700-byte AOT unit now tests 18 game wrapper entry points in 46
scenarios, reaching 21/24 direct SAS call sites. Exact argument forwarding,
stack/flag writes, CPU preservation and guard-return paths pass with poisoned
core bytes untouched. A marked mode-query fixture exercises effect branches;
other service boundaries stop without successful results. Three post-init
loop calls and normal-boot coverage remain unproven. Scope:
[wrapper guard review](sas-wrapper-guard-review.md).
### Compile-restricted host-owned core experiment

In the guarded isolated build, real init now creates host control defaults and
the recompiled FFIV wrapper completes/sets its flag without writing opaque
firmware bytes. Six actual parameter handlers store/synchronize volume, unity
pitch and envelope controls transactionally. Real queries replace fixtures in
these new host-core cases. Playback/effects/render and unsupported domains
still stop. Normal builds cannot select the compile-restricted enable method
and retain the layout/module gates. Scope:
[host-core experiment](sas-host-core-review.md).

Follow-up (2026-11-15): bounded VAG source/key/pause service bindings now pass
isolated guarded game-wrapper tests. Render/timing/output, PCM setup, active
replacement and release retrigger remain gaps. Normal boot is unchanged.
See [VAG playback review](sas-playback-review.md) for evidence and limits.


Follow-up (2026-11-15): guarded VAG key-on during release now restarts actual
decoder/envelope state and repeats tested PCM. Active replacement, PCM setup
and render/timing/output remain gaps; normal boot is unchanged. See
[release restart review](sas-release-restart-review.md).


Follow-up (2026-11-15): identical VAG setup now preserves full decoder/envelope
state during playback, pause, release and EOF. Changed active sources remain
unsupported; normal boot is unchanged. See
[identical-source review](sas-source-identity-review.md).


Correction (2026-11-15): automatic release no longer implies key-off. The mixer
tracks held-key state explicitly, with actual-wrapper regression coverage.
See [key-state review](sas-key-state-review.md). Normal boot is unchanged.


Follow-up (2026-11-15): established VAG sources can change while keyed, paused
or releasing without resetting the envelope/gains. Startup handover remains
blocked; normal boot is unchanged. See
[active-source review](sas-active-source-review.md).


Audit (2026-11-15): PCM is imported but has no direct caller in the reviewed
scan; indirect use remains unresolved. Render callers hold a lightweight mutex
through mixing, then query envelope heights. SAS job completion/scheduling is
not implemented; see [render contract review](sas-render-contract-review.md).


Follow-up (2026-11-15): an exclusive diagnostic render job now stages real
samples/voice state and tests guarded completion/cancel. Caller/deadline/lock
are explicit fixtures, not PSP scheduler integration. See
[render-job review](sas-render-job-review.md). Normal boot is unchanged.


Follow-up (2026-11-15): actual lower FFIV render/mix wrappers now complete real
staged output and resume through AOT epilogues under explicit test dispatch.
Outer mutex callers and PSP scheduling remain absent; normal boot unchanged.
See [render-resume review](sas-render-resume-review.md).


Follow-up (2026-11-15): actual outer callers now pass registered lock/render/
unlock/height-copy tests with explicit manager/thread/timing fixtures and
inactive control rows. Ordinary uncontended lock import is modeled; waits
remain unsupported. See [outer-render review](sas-outer-render-review.md).


Follow-up (2026-11-15): an exclusive single-thread sound-event adapter now
models waiting, virtual expiry and checked resume using ThreadServices. The
AOT outer probe creates/starts its worker through modeled PSP imports. 400us
latency remains a test policy; no default latency or normal binding exists.
See [idle-render review](sas-idle-render-review.md).


Follow-up (2026-11-15): opt-in unity VAG timing now uses a pinned reference
model for explicitly supplied 222/222/111 clocks, with pending policy-identity
guards. This is not locally measured hardware timing or normal-game clock
provenance. See [timing review](sas-vag-timing-review.md).


Audit (2026-11-15): actual game clock requests come through a parameter-driven
wrapper. Equal CPU MHz skips the setter and does not prove PLL/bus; captured
requests are not completed transitions. No normal clock provider added. See
[clock-provenance review](power-clock-provenance-review.md).


Follow-up (2026-11-15): the actual recompiled command dispatcher selects the
clock handler through an unmodified relocated table for command 0x80. Command/
argument data remain fixtures; normal clock provenance is still unresolved.
See [indirect dispatch review](power-dispatch-review.md).

Follow-up (2026-11-15): the native AOT command loop now fetches a synthetic
clock/end stream and dispatches through the original relocated tables. All
28 isolated branch cases pass. Actual script data and normal clock provenance
remain unknown; no normal provider or successful clock transition added. See
[command-stream review](power-command-stream-review.md).
Follow-up (2026-11-15): actual built-in boot script data now yields a literal
333/333/166 clock request through the native AOT decoder and command loop in
an isolated probe. Current CPU and allocation context remain fixtures; the
transition is captured, never completed. The 222 MHz sound estimate remains
opt-in and does not cover this request. See [boot-script review](boot-script-clock-review.md).
Follow-up (2026-11-15): actual PAC1 archive containers now have three fully
decoded ATRAC3+ representatives, with deterministic and failure regressions.
The main game's fully-buffered ATRAC setup/ATRAC3 fallback path is inspected;
module-load timing and PSP ID/sample/loop ABI remain missing. No normal module
provider enabled. See [archive audio review](archive-audio-review.md).
Follow-up (2026-11-15): a bounded complete-buffer ATRAC3+ playback layer now
normalizes observed fact/loop metadata and returns real trimmed float PCM,
with finite/infinite cached loops and transactional failures tested on four
private samples. PSP IDs/output ABI, integer conversion, loop-seam parity and
service timing remain missing; no provider enabled. See
[buffered playback review](buffered-atrac-review.md).
Follow-up (2026-11-15): a direct two-ID diagnostic adapter now tests actual
signed PCM transfers, metadata queries and checked guest buffers with source/
alias/range refusals and independent playback cursors. SetData/DecodeData HLE
imports remain unbound pending staged timing; no module provider enabled. See
[buffer-interface review](atrac-buffer-interface-review.md).
Follow-up (2026-11-15): ATRAC decode can now prepare invisible scratch output
and publish only at a checked diagnostic completion boundary, with registry
leases, full CPU/RAM guards and cancellation tests on all four real samples.
Deadlines remain fixtures; no HLE/provider, PSP latency or scheduler enabled.
See [staged decode review](atrac-decode-job-review.md).
Follow-up (2026-11-15): an isolated DecodeData import now waits/resumes through
modeled thread records and generated import trampolines, publishing checked
real PCM only at event completion. Delay/identity are fixtures; the normal
multi-thread game remains unsupported. SetData/module timing and real latency/
shared-ME policy remain missing. See [idle decode review](atrac-idle-decode-review.md).
Follow-up (2026-11-15): the complete native FFIV grain caller and its real
config/copy/fill helpers now pass isolated decode/wait/resume, cached grain,
ring wrap and genuine EOF tests on four samples. Manager initialization and
400us delay remain fixtures; no normal binding/provider or title progress
claimed. See [native caller review](atrac-caller-review.md).
Follow-up (2026-11-15): the actual shared-manager constructor proves 512-frame/
2048-byte defaults before its explicit missing-in-probe allocator boundary.
Native caller tests now cover those values and multiple/refill decode waits
on all four sources. Full manager initialization was already exercised by the
canonical boot harness; its real allocated/published manager now passes the
same refill cases without rewriting the configuration or global pointer.
Outer processing, source loading and real timing remain unintegrated. See
[manager context review](atrac-manager-context-review.md).

Staged complete-buffer loading is now covered by AtracSetDataJob (2026-11-15).
It prepares real owned PCM privately, then requires exact caller/deadline and
unchanged CPU/RAM before replacing the track and returning v0=0. It shares the
exclusive registry lease with decode jobs. Four sample tests and old decode/
idle regressions pass; failed/cancelled replacement retains old playback.
This is not a normal SetData binding, shared-ME/mixer model or module provider.
See [SetData job review](atrac-setdata-job-review.md).

The exclusive SetData wait and native setup probe now pass (2026-11-15): real
kernel mutex construction/dispatch, ID acquisition, staged load and original
continuation through five setup states and metadata queries on four sources.
No normal binding was enabled. Source record/worker/timing and source-cache
coherency remain explicit probe assumptions; normal loading, shared-ME mixing
and module capability registration remain missing. See
[native setup review](atrac-setup-review.md).

Real player factory/worker allocation is now exercised in live boot state
(2026-11-15), using the existing game allocator and host/guest mutex/thread
registries. It creates the player and aligned buffers, then actually starts a
separate playback worker and takes the priority handoff. The worker stops at
untranslated outer processor 0892BB30; the parent factory/table commit remains
pending. This is a separate 196-unit experiment, not a normal startup provider
or playback success. See [player construction review](player-construction-review.md).

The separate player probe now reaches the real blocking Output2 import
2D53F36E via native outer/post-processing (202 routines, 2026-11-15). Its
inactive-source ring/control/volume path and unlocked mutex states pass;
no decoder call or successful audio submission occurs. Output remains unbound,
with channel reservation, queue/waits, consumption and timing still missing.
Normal boot remains AVCODEC-blocked. See [outer worker review](player-outer-review.md).

Output2 queue groundwork now passes isolated tests (2026-11-15): bounded
two-descriptor 512-frame stereo state, deferred guest-buffer reads, explicit
wait receipts and frame-driven FIFO/gain consumption. A native reserve prefix
using checked manager RAM performs a real diagnostic reservation, then stops at
missing SDK initialization 08A1E944. Blocking output remains unbound; there is
no DMA/event/scheduler or Windows device integration. See
[Output2 queue review](output2-channel-review.md).

The Output2 reserve experiment now follows the original SDK initializer through
real modeled mutex creation to the existing SAS guest-layout refusal
(2026-11-16). Exact CPU/RAM and uninitialized core/flags pass; the guarded
opaque-core option is not enabled and no normal provider is added. This connects
previously separate checks rather than establishing sound readiness. See
[SDK chain review](output2-sdk-chain-review.md).

Exclusive Output2 import/event integration now passes isolated tests
(2026-11-16): real first-return/second-wait behavior, exact sample/queue/CPU
completion and guarded thread resumption. It supports one worker with explicit
fixture events; there is no DMA phase, call-cost model, normal output binding,
general cancellation or Windows sink. Pending destruction reports unresolved
state instead of faking completion. See [Output2 wait review](output2-idle-review.md).

An explicit ideal-sample Output2 timeline now passes independent tests
(2026-11-16): phase-preserving 64-frame deadlines, ongoing queue consumption,
late FIFO catch-up, restart epochs and atomic overflow/stale-event refusal.
It remains separate from the fixture wait adapter and normal HLE services;
CPU-cycle rounding, shared audio phase and actual scheduler integration are
not implemented. See [sample-clock timeline review](output2-timeline-review.md).

A new exclusive adapter now connects that timeline to actual modeled thread
waits and import returns (2026-11-16). Running-boundary ticks and intermediate
waiting ticks preserve phase; only descriptor completion resumes the caller.
Synthetic PCM and strict state/refusal tests pass. Instruction-time advances
are still supplied by the harness; normal multi-thread events, SDK/SAS layout
and device output remain missing. See [timed wait review](output2-timed-idle-review.md).
