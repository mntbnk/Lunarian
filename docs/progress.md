# Investigation log

## 2026-11-13 — initial setup and feasibility

### Working and verified here

- Empty project inspected; initial tool inventory recorded in setup.md.
- Git initialized on main; owner-supplied local identity configured. No remote.
- Five public candidate source snapshots inspected. Selected core and separate
  PRX decryptor built using checksum-verified portable CMake/GCC.
- Owner's ISO listed and hashed; only metadata/main executable/movie PRXs extracted.
  Private directories and all downloaded sources/tools are ignored by Git.
- Main decrypted ELF identified, relocated and analyzed. Module metadata recovered
  after a loader patch; 217 imports across 24 libraries found.
- Upstream framework CTest suite passes (one executable containing many checks).
- Additional synthetic PRX tests pass: stripped module offset, high-bit offset,
  invalid/truncated bounds, and explicit rejection of compressed relocations.

### Failures and corrections

1. Sandboxed Git downloads failed with `getaddrinfo() thread failed to start`.
   Downloads succeeded using approved network access; no game data uploaded.
2. Python/py were app aliases and failed to execute. Current pipeline uses
   PowerShell/C++ and does not pretend Python is installed.
3. Initial standalone compiler call could not find `as`; a later direct CMake
   call could not find `cc1plus`. Build scripts now prepend the portable tool bin
   directory to process PATH. These were environment failures, not compiler bugs.
4. Upstream CTest initially failed renaming generated files in the sandbox's
   redirected temp directory (permission denied). A Windows rename workaround
   was tried, but failed too. Moving TEMP/TMP to `local/tmp` resolved it. The
   unnecessary rename code change was removed and tests passed again.
5. Initial main analysis reported no module and zero imports. Root cause: stripped
   section names. Patch uses bounded program-header module metadata; synthetic
   tests pass. Initial “no imports” report is invalid and has been superseded.
6. Movie module analysis initially reported zero relocations for psmf and failed
   reading libpsmfplayer's unrelocated imports. Both use PT_PSPREL2 streams the
   loader skips. Patch now rejects both explicitly; the analysis script removes
   stale success reports before attempts. No relocation implementation is faked.
7. Decryptor compilation emitted upstream `ec.c` array overread warnings in the
   ECDSA signing routines. This adapter performs decryption, not signing; no full
   upstream safety audit was performed. Warnings are retained in private logs.

### Evidence locations (ignored)

- `local/reports/game-inventory.json`: disc identity, module headers and hashes.
- `local/reports/iso-list.txt`: disc file inventory.
- `local/reports/main.json`, `main_imports.csv`, discovery CSVs: main analysis.
- `local/reports/framework-final-build.log`: passing build/tests.
- `local/reports/decryptor-build.log`: separate tool build warnings.
- `local/reports/game-analysis.log`: main analysis and explicit PRX failures.
- `local/decrypted/`: private decrypted executables; never stage or publish.

### Not achieved at the initial setup checkpoint (superseded below)

No game code has been executed. No game AOT corpus or FFIV host has been built.
No window, collection menu, title screen, gameplay or save operation is verified.
The framework test result establishes tooling behavior only. No interpreter/JIT
has been used to run FFIV in this project.

### Next work, in order

1. Validate relocation and code/data boundaries, resolve missing NID names from
   reliable metadata, and inventory archives for additional executable code.
2. Choose the FFIV host integration with a per-import support/semantics ledger.
   Consider reusable host components from the inspected projects without bringing
   in game-specific patches or silently enabling interpreter fallback.
3. Resolve compressed PRX relocation requirements or provide real HLE movie-player
   behavior. Decide this from the actual boot path, not guessed dependencies.
4. Generate local AOT, compile a strict minimal host, and stop at the first genuine
   missing call/target. Record each execution failure and implement incrementally.
5. Prove cold-boot title/menu before gameplay, saves and enhancements.

Bootstrap is pinned/repeatable; no bit-identical binary claim. No publishing
approval has been requested because there is not yet a proposed GitHub upload.

## 2026-11-13 — first narrow AOT execution

- Reviewed relocated entry disassembly from `0x089FE9B0` through `0x089FEACC`.
  This includes the return/delay slot and tail block before the next routine.
  Only this 0x120-byte region is manually selected; whole-game code boundaries
  and broad automatic discovery remain unvalidated.
- Added a headless diagnostic host with no PSP service registrations. It loads
  and relocates the main ELF, uses its GP, and supplies provisional module_start
  arguments (zero/null) and a stack within the modeled RAM. This does not validate
  the actual PSP loader's argument or stack layout.
- Generated one routine plus 217 import wrappers, compiled to a Windows executable,
  and executed actual recompiled entry instructions. It stops at the first import:
  `SysMemUserForUser::0x1B4217BC`, at `0x08A2F870`.
- Verified stop reason, PC, return address `0x089FE9E4`, stack `0x09FEFFE0`, and
  first argument `0x06030510`. These checks agree with the inspected instruction
  sequence; no emulator/hardware trace comparison has been made yet.
- Repeated generation produced identical source SHA-256
  `18A66414A3232C75B66063B2AB63C1D26F35A91ED81AEDEC9203798398754E72`.
  A second fresh process reached the same stopped state.
- Yakumo's inspected NID metadata names this import
  `sceKernelSetCompiledSdkVersion603_605`; its host uses a success-only handler.
  This project has not copied that handler or assumed its semantics are complete.
  Searches of PPSSPP's sceKernel.cpp/sceKernelMemory.cpp did not resolve this
  particular mapping. Verify the SDK setter's behavior before implementing it.

Evidence: `local/reports/boot-probe.log` and ignored generated source. No
interpreter/JIT, service emulation, renderer, assets or fake success handlers are
involved in this probe. No title/menu/gameplay/save is reached. Exit 10 is the
expected incomplete diagnostic state, and any other stop/register state fails.

Next: verify and implement the SDK/compiler version state services with focused
tests; continue the strict entry trace to thread creation. Broader function
discovery and archive inspection remain pending.

## 2026-11-13 — version services reach thread creation

Added two per-runtime stateful version setters, based on verified reference
behavior, with focused binding tests. See services.md for provenance and limits.
The no-service baseline remains passing. The version-enabled probe now reaches
sceKernelCreateThread for `user_main`, with SDK/compiler values and stopped
register state checked. Both runs pass in Build-BootProbe.ps1. Evidence is in
ignored local/reports/boot-probe-versions.log. No title screen or game thread has
run, and no unknown service returns fake success. Next: thread lifecycle and
translation of its requested entry routine. No external publication performed.

## 2026-11-13 — dormant thread creation reaches StartThread

Inspected the requested user_main entry instructions and PSP reference creation/
start semantics. Added narrow user-thread creation with a persistent dormant
record, unique ID and bounded dedicated stack reservation. Focused validation/
allocation tests pass, together with both earlier probe modes. See services.md
for the explicit missing semantics and temporary memory layout.

FFIV accepts ID 0x100 and proceeds to sceKernelStartThread(0x100,0,null), where
it stops at 0x08A2F798 (RA 0x089FEAA0). The dormant record has the expected
entry and 40 KiB stack. Evidence: local/reports/boot-probe-threads.log (ignored).
No game thread execution or scheduler success is claimed. Next: translate the
thread's reachable startup code, initialize its PSP context/arguments, and add
an explicit scheduling boundary that cannot overwrite a restored thread context.

## 2026-11-13 — user_main executes to heap allocation

Added tested bootstrap-only zero-argument StartThread and a root-return boundary
before installing the child context. Translated reviewed user_main range
0x089FEAD0–0x089FEDB8 (exclusive), and first heap helper
0x089FEED0–0x089FEFC0 (exclusive). Earlier probe modes still pass.

Root completes and recompiled user_main reaches sceKernelAllocPartitionMemory
for a 20 MiB UserSbrk heap. Start-context tests pass. No interpreter/JIT or fake
allocator is used. Evidence: local/reports/boot-probe-start.log. Provisional
scheduling and register layout details are recorded in services.md.

Next: shared user-memory allocation with collision tests and relocated stacks,
then partition block allocation/address queries. No title screen reached.

## 2026-11-13 — shared allocator establishes the game heap

Added bounded user-memory allocation shared by stacks, ELF/BSS reservations and
the requested 20 MiB UserSbrk heap, plus valid block-head queries. The new --heap
probe moves the child stack and checks game-recorded heap base/end and intact
thread metadata. Earlier probes keep their old layouts and remain passing.

Translated the next missing 52-byte fill routine. Execution now stops at
untranslated 0x089FF368 (RA 0x089FEBB0). Allocator tests cover collisions,
overflow, alignment, exhaustion, reuse and handle queries. Guest free and other
partition types are still unimplemented. Evidence: local/reports/boot-probe-heap.log.
Next: inspect and translate the next startup routine. No title screen reached.

## 2026-11-13 — startup callbacks and conservative leaf translation

Translated reviewed callback registration/game-entry/startup routines, reaching
the constructor table. Added bounded straight-line recognition from its 39
explicit function pointers: 30 leaves emitted, nine entries require control-flow
review. Synthetic rejection/bounds tests pass. All existing service/memory probes
pass, and new checks confirm writes by initializers already executed.

Intermediate exact-stop assertions failed as intended when translation advanced
past the old checkpoints. Logs identified each new stop; final assertions now
check 0x0881F204 (RA 0x08A06A80, SP 0x09FDF9E0), plus initializer side effects.
Evidence: local/reports/boot-probe-startup.log and private leaf-initializers.csv.
No constructor is silently skipped. Translated 39 routines does not mean all
ran. Next: the first nonleaf initializer and its object-setup helpers, already
disassembled for review. No new PSP services, title screen or publishing.

## 2026-11-13 — all 39 startup callbacks observed

Translated the nine manually reviewed initializers and their used object/link/
array helpers, preserving indirect calls to actual recompiled targets. The long
0x08905CCC initializer was checked through its return rather than increasing the
leaf recognizer's bound. Corpus count is now 54 routines; executed callback
entry observations are separately checked at 39/39.

Critical review shortened one helper range from 0x254 to 0x20C bytes to exclude
an adjacent wrapper. A run exhausted the original 100-dispatch budget while
progressing through callbacks; raising the finite child budget to 10,000 then
reached game entry's formatting call. No stuck loop or timing compatibility is
claimed from that observation.

Current stop: untranslated 0x089FF284, RA 0x088F0E04, SP 0x09FDFA00. All previous
probes and allocator/start tests pass. New checks observe all constructor entries
and an initialized object word, alongside prior heap/K0/initializer checks.
Evidence: local/reports/boot-probe-objects.log. Reaching this call is not proof
that constructors are fully correct on PSP; no oracle trace comparison yet.
Next: formatted-text helper and its dependencies, then the game-entry setup
calls. No rendering, title screen, gameplay, saves or publication yet.

## 2026-11-13 — native formatting reaches the stdout service

Translated ten reviewed text/format/print helpers, including the used integer/
text body and character decoder. Corpus emits 64 routines. Synthetic calls to
the actual recompiled wrapper pass empty/literal/%s output, return and buffer
guard checks. The separate float body and unvisited helpers remain untranslated.

Intermediate stops identified missing dependencies, rather than being replaced
with host shortcuts. Current stop is sceKernelStdout, NID 0xA6BAB2E9, PC
0x08A2F898, RA 0x089FF05C, SP 0x09FDF8E0. Updated exact-stop checks and all earlier
service/memory/callback probes pass. Evidence: local/reports/boot-probe-format.log.
Formatting tests run after the boot stop and the trace is not resumed afterward.

Next: real standard-output descriptor/write behavior, then continue game-entry
setup. No stdout success stub, renderer, title screen, gameplay, save or upload.

## 2026-11-13 — real stdout capture and byte-counting writes

Bound descriptor-1 stdout to a per-runtime capture device and implemented its
synchronous byte writes. One game write produces 8 bytes, persisted locally in
binary mode. Tests verify binary append/counts, zero writes, invalid/quota
rejection, persistence and sink failures. Invalid cases stop explicitly; they
do not pretend to match all PSP error/partial-write semantics.

The new --stdout mode retains --heap as the earlier missing-stdout baseline.
It passes exact-stop checks at untranslated 0x089310D4, RA 0x088F0E88,
SP 0x09FDFA00, plus stdout counts, 39/39 callback and memory checks. All earlier
probes and format tests pass. Evidence: local/reports/boot-probe-stdout.log and
ignored local/reports/game-stdout.log. The extra persistence test was compiled
and run after that full probe pass.

Next: inspect/translate the game-memory initialization routine and its allocator
dependencies. No filesystem beyond the diagnostic output sink, title screen,
gameplay, saves, fallback interpreter/JIT or publishing is claimed.

## 2026-11-13 — recompiled game-memory setup reaches lightweight-mutex creation

Translated the allocator helpers used by manager setup. Added actual modeled
CPU interrupt-enable state for SuspendIntr/ResumeIntr, with nesting/restore/
isolation tests. The native path completes a balanced pair and records a real
manager block within the existing UserSbrk partition. No host allocator shortcut.

Synthetic calls to the actual recompiled malloc pass alignment, bounds,
disjointness from the manager/each other and data-preservation checks. They run
after the trace checkpoint and do not affect a subsequently resumed boot.
Corpus now emits 77 routines. The --stdout baseline stops at SuspendIntr;
--allocator continues to missing NID 0x19CFF145, identified as CreateLwMutex by
name hash and signature. PC 0x08A2F848, RA 0x08931948, SP 0x09FDF9E0.

All existing probes and new tests pass. Intermediate stops at heap-growth and
block-link helpers were resolved by translation. Interrupt delivery/timing,
general scheduling and unvisited allocator branches remain unsupported.
Evidence: local/reports/boot-probe-allocator.log. Next: real lightweight-mutex
workarea/state and uncontended lock/unlock semantics, with explicit stopping on
contention until a scheduler exists. No rendering/title screen/save/publication.

## 2026-11-13 — recompiled memory check completes lightweight mutex operations

Implemented creation and uncontended recursive lock/unlock with real workarea
state, current-thread ownership and checked count/ownership errors. Unsupported
contention, waiters, timeout pointers, options, metadata and lifecycle cases stop
explicitly; no scheduler success is fabricated. Reviewed and translated the
game's memory-check routine plus lock/unlock wrappers (80 routines total).

All eight execution modes and service tests pass through Build-BootProbe.ps1.
The new --mutex mode creates one mutex and observes one native lock/unlock pair;
workarea and game counter finish unlocked. It stops at untranslated 0x088F68C4,
RA 0x088F0E98, SP 0x09FDFA00. Additional post-checkpoint calls execute the actual
wrappers recursively and check both counts, owner and register preservation.
Allocator checks remain passing. Evidence: local/reports/boot-probe-mutex.log.

The first exploratory run intentionally failed the new probe assertion after
reporting the next stop; it did not count as a passing boot. The final run checks
that exact reviewed stop and its state. No generated/game files are tracked.
Next: translate the routine at 0x088F68C4, which allocates startup objects through
the game's manager (0x089312EC), and inspect the dependencies reached there.
No title screen, graphics/audio, gameplay, saves, fallback or publishing claimed.

## 2026-11-13 — native startup object graph and manager split checks

Reviewed ten more routines and the relocated indirect mutex-constructor table.
The recompiled startup path now constructs its root/child objects, two node
pools and a second lightweight mutex using its own manager allocation code.
Corpus: 90 routines. Boot reaches untranslated 0x088F8A58, RA 0x088F0EA0,
SP 0x09FDFA00, with two mutex creations and 12 balanced lock/unlock pairs.

Added full manager used/free list accounting and startup graph checks: 12 blocks,
432 used payload bytes, valid links, complete coverage and no overlap/gaps/cycles.
Synthetic front/back allocation tests check exact split positions, both returned
blocks, accounting, register preservation and all existing startup payload bytes.
They run after the boot checkpoint and never feed a resumed boot trace.

The exploratory build first stopped at the newly reached routine, failing the
old checkpoint as intended. A new synthetic test then failed because it assumed
the mode setter returned the previous mode. Disassembly showed a void setter;
the test was corrected to verify RAM flags and unchanged v0, not the game code.
Final evidence: local/reports/boot-probe-startup-objects.log, all eight modes and
existing service/allocator checks passing. No additional host service stubs.

Next: translate 0x088F8A58's buffer setup and inspect the subsystem at 0x088FE328.
Freeing/coalescing and manager failure diagnostics are still unverified. No title
screen, graphics/audio, gameplay, saves, interpreter/JIT or publishing claimed.

## 2026-11-13 — sample buffer and callback registry reach Memory Stick devctl

Translated the eight-entry buffer setup and two device-construction routines.
Corpus: 93 routines. The --mutex baseline now reaches actual CreateCallback;
the new --callbacks mode creates a real registry entry with owner/entry/argument
and reaches sceIoDevctl. No callback body has executed; its entry remains
untranslated. Device construction is still in progress at both checkpoints.

Added callback service tests covering IDs, duplicate names, ownership, isolation,
metadata, registers, name bounds, unsupported pointers/capacity and explicit
notification failure. Added buffer/partial-object checks and retained the full
manager/object graph checks: 15 blocks, 992 used bytes, two mutex objects and
15 balanced boot lock/unlock pairs. Recompiled manager/mutex/libc synthetic
checks still pass after the checkpoint; the boot trace is never resumed afterward.

Exploratory runs failed old/new placeholder checkpoint assertions as intended
while exposing the next service. Final Build-BootProbe.ps1 run passed all nine
modes and tests. Evidence: local/reports/boot-probe-callbacks.log. No generated
game code, decrypted modules, disassembly or captures are tracked.

Current stop: sceIoDevctl, PC 0x08A2F948, RA 0x088FE2D4, SP 0x09FDF9D0.
Request: fatms0:, 0x02415821, input is callback UID 0x3000 in four bytes at SP.
Reference inspection identifies Memory Stick insert/eject callback registration
and possible immediate notification. Next: model device registration and pending
notifications, then actual callback delivery when the game requests it. No
notification is discarded or fabricated as completed. No title screen, storage,
gameplay, saves, interpreter/JIT or publication claimed.

## 2026-11-13 — Memory Stick registration queues a real pending signal

Added a narrow fatms0: devctl handler for the observed callback-registration
command and internal pending notification state. The probe explicitly models a
virtual inserted/FAT-ready device, with no filesystem mounted. Registration
records UID 0x3000 and queues count=1/argument=1; no notification is consumed or
claimed delivered. Tests cover duplicates/capacity, absent/unready states,
aggregation/latest argument, isolation, guards, errors and rollback on refusal.

The new --memstick native path finishes the device constructor and creates its
third mutex. All ten probe modes and tests pass. Full manager/object checks now
verify 16 blocks, 1056 used bytes, completed child/mutex links/defaults and
16 balanced boot lock/unlock pairs. The callback remains pending, its body is
still untranslated, and the game's notification counter remains zero, including
after synthetic recompiled allocator/mutex checks. Corpus remains 93 routines.

The exploratory run failed the deliberate placeholder assertion at the new stop;
the final probe asserts PC/RA/SP and recorded state. Current stop: untranslated
0x088F0D0C, RA 0x088F0EB0, SP 0x09FDFA00. Evidence:
local/reports/boot-probe-memstick.log. Numeric heap diagnostics now reset to decimal
so hexadecimal CPU output cannot make block/byte counts ambiguous.

Next: startup exit-callback setup at 0x088F0D0C, then actual callback delivery when
requested. No filesystem/saves, dynamic card events, general scheduler, renderer,
title screen, gameplay, interpreter/JIT or publishing claimed.

## 2026-11-13 — exit/power callback state reaches additional thread creation

Reviewed and translated system-callback setup plus the thread-group launcher
and its create/start helper (96 routines total). Added real exit callback-ID
registration and a sixteen-slot power-callback registry. The explicit virtual
AC/battery/100-percent profile queues initial status 0x10E4; it does not read the
PC battery or implement power events. Both MS and power notifications remain
pending and all callback bodies remain untranslated.

Service tests cover SDK-dependent invalid exit IDs/replacement, slot selection
and return values, errors/capacity, isolation, initial status, register preservation
and failed notification/profile handling without claiming a slot. The native path
stores exit ID 0x3001 and power slot 0 -> 0x3002, then returns success from callback
setup. Its next thread-create request is explicitly rejected by the original
bootstrap-only attributes guard; no worker is fabricated or stack reserved.

Current stop: Unsupported thread creation attributes/options, PC 0x08A2F7D0,
RA 0x08932488, SP 0x09FDF9D0. Worker: MyThread-BackGroundProcess.
Observed request: entry 0x08932B1C, priority 0x6F,
stack 0x2800, attributes/options both 0. The former --memstick baseline now stops
at missing exit registration; --system-callbacks is the new eleventh mode.
All eleven modes/tests and existing heap/object/mutex/libc checks pass.
Evidence: local/reports/boot-probe-system-callbacks.log. Exploratory builds failed
old/placeholder assertions at the newly exposed exit registration, untranslated
thread-group entry, then unsupported attributes; these were not boot successes.

Next: support the observed thread attributes and extend worker start/scheduling
beyond the bootstrap handoff. Pending notifications must still be delivered by
real recompiled callbacks when requested. No title screen, renderer, gameplay,
general scheduler, storage/saves, interpreter/JIT or publication claimed.

## 2026-11-13 — worker stack/context readiness reaches priority handoff

Added opt-in attributes-0 worker creation and zero-argument nonpreempting start.
Worker stacks use the shared allocator and receive the modeled fill/metadata;
started contexts have real entry/GP/K0/SP/FP/RA state and explicit return traps.
Bootstrap activation now consumes its ready entry after native root frames unwind,
instead of leaving a stale ready ID. The ready queue tracks registration order,
not a complete scheduler. Higher-priority starts stop before mutation/success.

Native --workers mode creates background UID 0x101 (priority 0x6F), completes its
start and commits its game ID; it remains ready, not executed. Device worker
UID 0x102 (MyThread-DevModule, priority 0x18) is created but its start must preempt
user_main (0x20), so it remains dormant at Worker start requires priority handoff.
PC 0x08A2F798, RA 0x089324A0, SP 0x09FDF9D0; arguments (0x102,0,0).
Stacks: background [0x09FD3800,0x09FD6000), device [0x09FCB800,0x09FD3800).

Tests verify readiness/activation, caller preservation, stack/context boundaries,
metadata, return traps, game table commits, isolation, repeated starts and
unchanged worker memory/context on refused preemption. Rejected attributes,
arguments, ambiguous bootstrap state and ID-cap allocation rollback are covered.
All twelve modes and previous heap/object/mutex/callback checks pass. Corpus
remains 96 routines; no worker/callback has executed. MS/power signals stay pending.
Evidence: local/reports/boot-probe-workers.log. Exploratory placeholder failure
exposed the exact handoff request; no schedule or execution success was fabricated.

Next: priority handoff only after current native frames unwind, then actual
device-worker code and its blocking services. No general scheduler, callback
delivery, renderer, title screen, gameplay, storage/saves, interpreter/JIT or
publication claimed.

## 2026-11-13 — native device worker executes after deferred priority switch

Implemented opt-in StartThread priority handoff as a stopped-runtime boundary.
The HLE service saves the completed syscall continuation in the parent context;
the harness loads the child only after Runtime::run returns and native frames
unwind. Ready states and diagnostic identity/generation change at that boundary.
No context is overwritten underneath a live native guest caller.

Added synthetic registered-function tests for unwind ordering, saved continuation,
full integer/control/FP/VFPU state (including NaN payload bits), child isolation,
queue states, interrupt guards, single consumption and malformed/mutated state.
Translated four device-worker routines (100 total). Native UID 0x102 now executes
its initialization, allocates its state and initializes the eight-slot device
table. This is executed recompiled game code, not just a successful compile.

New --handoff mode stops at missing sceKernelCreateSema, PC 0x08A2F768,
RA 0x08932164, SP 0x09FD3660; attributes 0, initial/max count 1/1, options 0.
The saved parent is ready at PC 0x089324A0, SP 0x09FDF9D0, v0=0, and has not
resumed its game-side thread-ID commit. Background UID 0x101 has not executed.

All thirteen probes and prior tests pass. Checks verify active TLS/owner UID,
19 manager blocks/1200 used bytes, 19 balanced boot lock/unlock pairs, unchanged
existing object graphs and semaphore constructor state. The paused parent's
entire 40 KiB stack and full context remain unchanged after worker execution and
post-checkpoint synthetic allocator/mutex calls; callbacks remain pending.
Exploratory placeholder failure exposed the semaphore request before exact-stop
checks were accepted. Evidence: local/reports/boot-probe-handoff.log.

Next: real semaphore creation/count operations, blocking/wakeup scheduling and
parent resumption. StartThread-specific handoff is not a general scheduler;
callbacks, timing/IRQs, rendering/title screen, gameplay, storage/saves and
interpreter/JIT fallback remain absent. Nothing published.

## 2026-11-13 — semaphore counts, real device sleep and parent continuation

Implemented the observed FIFO binary semaphore contract and service-driven
blocking/wakeup scheduling. Added current-thread ID lookup and SleepThreadCB
for the no-pending-callback/zero-credit path. Callback delivery, WakeupThread,
timeouts/idle and wider semaphore contracts remain explicit unsupported cases.
Deferred switches still happen only after native frames unwind. Ready selection
uses priority, not simply the head of the registration queue.

Translated seven more device-process/sync/sleep helpers (107 routines). Native
execution creates semaphore 0x4000, acquires/releases it once, sees all eight
device slots idle and actually sleeps. Its semaphore never blocks on this path;
SleepThreadCB is the blocking event. The parent then resumes at its saved
continuation and commits thread IDs 0x102–0x105 while creating more workers.

Current stop: untranslated MyThread-Sound-Main entry 0x08932DCC, UID 0x106,
SP/RA 0x09FC3EC0. Its body has not run. Three transitions occurred:
0x100 -> 0x102 (start), 0x102 -> 0x100 (sleep), 0x100 -> 0x106 (start).
Device UID 0x102 sleeps with saved PC 0x089327C8. Seven thread objects exist.
Semaphore count is 1, with one acquire/signal and zero native semaphore waiters.

New synthetic syscall/continuation tests verify semaphore contention and FIFO
wakeup, actual parent and waiter continuation execution, wake preemption,
nonpreempting wakes, rollback/no lost tokens, counts/errors/isolation, owner-specific
callback guards, unsupported contracts and idle refusal. All fourteen probes and
prior checks pass. The native game has not yet exercised semaphore contention.
Heap stays at 19 blocks/1200 used bytes; existing object graphs and pending
MS/power notifications remain intact. Paused stacks/contexts are checked before
resumption and after further activity. Exploratory placeholder failure exposed
the new sound entry before its exact checkpoint was accepted.
Evidence: local/reports/boot-probe-semaphores.log.

Next: inspect/translate sound-thread startup and its real audio/service needs.
No sound, callbacks, general timing/idle, renderer/title screen, gameplay,
storage/saves, interpreter/JIT or publishing claimed.

## 2026-11-13 — first sound-thread allocations execute

Reviewed and translated sound entry 0x08932DCC and state initializer
0x0892C2F8 (109 routines total). The existing --semaphores mode now executes
these routines using the existing memory and mutex services. It allocates
540 bytes for the cleared sound state (544 after alignment) and 0x8BE8 bytes
for the pending sound object (0x8BF0 after alignment). The next strict stop is
untranslated constructor 0x0892BF90, RA 0x0892C3B4, SP 0x09FC3EA0, UID 0x106.
The constructor has not run and its global pointer is still uncommitted.

Checks now require exact live allocations, all 540 cleared bytes, intact live
return frames, complete manager partition/accounting (21 blocks/37568 used
bytes), 21 balanced boot mutex pairs, unchanged device objects, paused
threads and pending callbacks. The initial run deliberately failed the old
exact-stop assertion when execution advanced; that failure was not suppressed.
All fourteen probe modes and existing service tests pass with the new checkpoint.
Evidence: local/reports/boot-probe-sound-state.log.

Next: translate the sound-object constructor and its reachable helpers. Static
inspection also finds later sound-worker creation with a four-byte argument;
the current StartThread model supports zero arguments, so real argument
copying will be needed if execution reaches that call. This is a future
requirement, not working behavior. No audio import has been reached by this
new path. No new HLE, interpreter/JIT, title screen, gameplay, saves or publishing.

## 2026-11-13 — sound-object construction returns

Translated the reviewed constructor at 0x0892BF90 and nine reachable slot/list,
volume and lightweight mutex helpers (119 routines). Native execution now returns
from that constructor and commits the sound-object global at 0x08ACA178. The
next strict stop is untranslated subworker setup 0x08928E98, RA 0x0892C3C8,
SP 0x09FC3EA0, UID 0x106, argument index 0. No subworker has been created.

The sound graph contains two new lightweight mutexes, a 256-byte buffer and
32 distinct slot objects with serial IDs 1–32, derived vtables and cleared links.
Checks cover those allocations, the separate 32-entry sentinel table, both live
return frames and initialized float/integer volume values. The stream query
finds no stream root, so the actual game skips stream volume-update calls.
These memory changes do not imply sound output or an audio backend.

Manager accounting is 56 blocks/40512 used bytes. There are five lightweight
mutexes and 57 balanced boot lock/unlock pairs. Device semaphore/sleep state,
parent commits, prior objects, paused stacks/contexts and pending callbacks
remain checked. No new HLE or fallback was added. The exploratory run correctly
failed the old frontier assertion after advancing to 0x08928E98; its log is
local/reports/boot-probe-sound-object-discovery.log. The final validation log is
local/reports/boot-probe-sound-object.log.
All fourteen probe modes and existing service tests pass at this checkpoint.

Next: inspect/translate subworker setup and its constructor. It later asks the
thread launcher to start index 9 with four argument bytes; real argument copying
is still missing. Audio services, general timing/idle, callback delivery, title
screen, gameplay and saves remain unimplemented. Nothing published.

## 2026-11-13 — sound subworker reaches missing kernel mutex

Reviewed and translated subworker setup 0x08928E98, constructor 0x08928D60,
mode helper 0x08928CA8 and regular kernel-mutex constructor wrapper 0x0893202C
(123 routines). Native execution enters the first subworker constructor and
stops at missing sceKernelCreateMutex (ThreadManForUser NID 0xB7D098C6),
PC 0x08A2F850, RA 0x08932050, SP 0x09FC3E40, UID 0x106. The mode helper
has not executed. This is earlier than StartThread's four-byte argument path.

The request has attributes 0x300, initial count 0, options 0 and name pointer
0x08A6FFCC. The function name/NID was checked by SHA-1; the regular versus
lightweight mutex contracts and priority/recursive flags were reviewed in
PPSSPP's primary implementation (linked in docs/services.md). No implementation
was copied or added: the service remains missing rather than returning fake success.

Checks verify exact 224/64-byte partial allocations, initialized sync fields,
the uncommitted UID (-1), all three uncommitted subworker globals, the complete
live call chain and intact main sound graph. Heap partition/accounting is now
58 blocks/40800 used bytes; five lightweight mutexes have 59 balanced boot
lock/unlock pairs. There are still seven threads and no sound subworker.
Existing paused stacks/contexts, pending callbacks and device state remain checked.

The exploratory run failed the prior frontier assertion as expected:
local/reports/boot-probe-sound-subworker-discovery.log. Validation evidence:
local/reports/boot-probe-sound-subworker.log. Next: implement and test the
observed kernel-mutex contract, including real ownership/count semantics and
honest unsupported waits, then address argument copying when reached. Audio,
general timing/idle, title screen, gameplay, saves and interpreter/JIT fallback
remain absent. Nothing published.
All fourteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-13 — real regular kernel mutex and completed Bgm0 object

Added an independent uncontended kernel-mutex model for creation, plain lock
and unlock, with real object IDs, owner/count state and recursive acquisition.
Behavior and error codes were reviewed against PPSSPP primary sources (linked
in docs/services.md), without copying/linking implementation code. Contention,
timeouts, callback locks, broader object lifecycle and thread-exit cleanup remain
explicitly unsupported. No semaphore or lightweight mutex model was substituted.

New --kernel-mutexes mode preserves the old --semaphores checkpoint and adds
two translated game lock/unlock wrappers (125 routines). Native execution now
creates mutex 0x5000, acquires/releases it once, returns from the mode helper
and finishes the first sound subworker object. It commits global 0x08ACA068
with index 0 and creates thread 0x107, MyThread-Sound-Bgm0. That thread has
entry 0x08932EB8, priority 0x21 and a separate 32 KiB stack; it remains dormant.

The next stop is Unsupported worker start arguments at PC 0x08A2F798,
RA 0x089324A0, SP 0x09FC3E60, current UID 0x106. The actual request passes
four bytes containing index 0 from 0x09FC3E80. No argument copy or StartThread
success is fabricated, and the game thread-table ID remains -1. There are now
eight threads, with the prior three transitions unchanged.

Focused tests cover creation/initial ownership, recursion, partial/full release,
ownership transfer, count/error rules, isolation, name handling, capacity,
unknown IDs and unsupported-contract rollback. Checks retain the main sound
graph, completed subworker fields, actual mutex count/owner, dormant stack/TLS,
live call chain, heap partition (58 blocks/40800 used bytes), paused threads,
prior device objects and pending callbacks. Five lightweight mutexes still have
59 balanced boot lock/unlock pairs.

The initial exploratory run deliberately failed its unreviewed frontier guard:
local/reports/boot-probe-kernel-mutex-discovery.log. Final evidence:
local/reports/boot-probe-kernel-mutex.log. Next: implement and test actual
StartThread argument copying, then inspect the next reachable sound startup.
No audio, title screen, gameplay, saves, interpreter/JIT or publishing claimed.
All fifteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-13 — actual thread argument copies and both Bgm start commits

Added opt-in positive-length StartThread argument copying and --thread-args mode.
The PSP layout was checked in PPSSPP primary code: 16-byte argument reservation
below TLS, then a 64-byte entry frame, a0=count/a1=child copy. All validation and
scheduler guards run before mutation; the source is snapshotted before stack
reset. Invalid/unmodeled source/size/capacity contracts stop honestly. Existing
fifteen probe modes retain their earlier behavior. No new AOT routines (125 total).

The game now completes subworker objects 0/1, creates and starts Bgm0/Bgm1 with
private four-byte index arguments and commits their game table IDs 0x107/0x108.
Both threads are ready, priority 0x21, entry 0x08932EB8; neither body has executed.
The reused parent slot holds 1 while the first child's copy retains 0. The
sound-main thread remains UID 0x106 and returns from the state initializer.
Next stop: untranslated 0x0892666C, RA 0x08932DEC, SP 0x09FC3EB0.

Checks cover both complete subworker graphs, distinct copied arguments, startup
registers, stack alignment/padding, TLS/GP, return traps, actual ID commits and
ready queues. Nine threads exist with the same three prior switches. Two regular
mutexes are unlocked after two acquire/releases; five lightweight mutexes have
61 balanced boot pairs. Heap remains a complete partition at 60 blocks/41088 used
bytes. Paused contexts/stacks, old device objects and callbacks remain intact.

New synthetic tests cover argument lengths 1/4/16/29, independent copies, child
source aliasing, native entry consumption, deferred handoff and no-mutation
refusals. The test harness initially failed compilation because framework
function registration requires named, noncapturing function pointers; corrected
before tests ran. The exploratory game run then deliberately failed its
unreviewed-frontier guard at the new stop. Evidence:
local/reports/boot-probe-thread-args-discovery.log and
local/reports/boot-probe-thread-args.log. All sixteen probe modes and existing
service tests pass. Next: inspect/translate 0x0892666C and its reachable helpers.
No audio output, title screen, gameplay, saves, interpreter/JIT or publishing.

## 2026-11-13 — sound vector state and three pools initialize

Reviewed and translated initialization 0x0892666C, vector-state constructor
0x0892661C and node-container helpers 0x08A2B210/0x08A2B144/0x08A2B1F4
(130 routines). Native execution uses the existing manager/pool helpers and
commits globals 0x08AC9D88–0x08AC9D94. No new HLE or probe mode was needed.

The new graph is a 40-byte state object (48 aligned), two node containers with
64/128-entry pools of 16-byte nodes, and an empty 64-entry pool of 72-byte
records. Both containers construct two distinct sentinel nodes, setting bitmap
bits 0/1; all other allocation bits remain clear. Checks validate exact allocated
sizes, inline vector pointers and cleared fields, descriptor capacity/stride,
bitmaps, sentinel fields and twelve distinct allocation blocks. Used bytes grow
by 8000 to 49088, across 72 blocks in a complete checked heap partition.

Next strict stop: untranslated 0x08928930, RA 0x08932DF4, SP 0x09FC3EB0,
still UID 0x106. Nine threads exist; Bgm0/Bgm1 remain ready and unexecuted.
Their copied index arguments and committed game IDs remain intact. Two regular
mutexes remain unlocked after two acquire/releases; five lightweight mutexes
have 73 balanced boot pairs. Prior objects, paused stacks/contexts and pending
callbacks remain checked. No audio service is exercised by these allocations.

The exploratory run failed the old exact-stop assertion as execution advanced:
local/reports/boot-probe-sound-pools-discovery.log. Validation evidence:
local/reports/boot-probe-sound-pools.log. Next: translate 0x08928930 and its
reachable helpers; initial static inspection shows a call to another pool setup
at 0x0892811C, which has not executed. Audio, renderer/title screen, gameplay,
saves, interpreter/JIT and publishing remain absent.

The first graph-validation run also exposed a stale assertion on the parent's
old 0x09FC3E80 argument slot. That slot belonged to a returned frame and later
initialization legitimately reuses it. Removed that expired-data expectation;
both children's owned argument copies and startup-register checks remain
required. Failure evidence: local/reports/boot-probe-sound-pools-stale-frame.log.
All sixteen probe modes and existing service tests pass after that correction.

## 2026-11-13 — two additional sound pools and object initialize

Reviewed and translated initializer 0x08928930, pool setup 0x0892811C and
object constructor 0x0892FE14 (133 routines). Native execution now completes
this fresh-initialization path using existing manager, pool and base-object
helpers. No host service or probe mode was added.

Global 0x08AC9DA0 holds a 448-entry pool of four-byte records. Global 0x08AC9DA8
holds a 16-byte allocation (eight requested) pointing to a 48-byte object and
a 64-entry pool of 64-byte records. Both bitmaps are clear. The object has
game-generated serial 33, final vtable 0x08AF3370 and cleared initialized
link/state fields. The original 32 slots remain intact. Exact allocation,
descriptor, bitmap, root/object link and serial/vtable checks cover eight new
allocations, combined with the prior twelve pool allocations as twenty distinct
blocks. Heap partition/accounting is 80 blocks/55216 used bytes (+6128 bytes).

The next strict stop is untranslated 0x08927910, RA 0x08932DFC,
SP 0x09FC3EB0, UID 0x106. Nine threads and the prior three transitions remain;
Bgm0/Bgm1 are still ready and unexecuted. Two regular mutexes remain unlocked
after two acquire/releases, while five lightweight mutexes have 81 balanced
boot pairs. Earlier objects, paused stacks/contexts and callback state remain
checked. The optional existing-pool cleanup branch has not executed and is not
claimed supported.

The exploratory run failed the prior exact-stop assertion as execution advanced:
local/reports/boot-probe-sound-records-discovery.log. Validation evidence:
local/reports/boot-probe-sound-records.log. Next: inspect/translate 0x08927910
and its reachable helpers. No audio output, title screen, gameplay, saves,
interpreter/JIT fallback or publishing claimed.
All sixteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-13 — sound-main initialization reaches processing-loop call

Translated initializer 0x08927910, constructor 0x08927680, three pooled-collection
helpers and the main sound getter 0x0892DBA8 (139 routines). All four initialization
calls at the start of MyThread-Sound-Main now return. The worker reaches its loop,
checks the real object's flag and calls untranslated processing function
0x0892D8BC. Current RA is 0x08932E28, SP 0x09FC3EB0, UID 0x106, with a0
equal to the real main object. The processing function has not executed and
no iteration/audio output is complete.

The new collection at global 0x08AC9D98 has a 16-byte root, 32-byte object,
three 16-byte containers with 32-entry node pools and one sentinel each,
a type-2 sync object/lightweight mutex 0x2005, and empty 32-entry pools of
12-byte/8-byte records. Exact allocations, descriptor capacity/stride, bitmaps,
node fields, object links and host/guest mutex association are checked. There
are 21 new allocations/2656 used bytes, bringing the complete checked heap to
101 blocks/57872 used bytes. Combined collection/pool checks cover 41 distinct
allocated blocks. Six lightweight mutexes have 102 balanced boot pairs.

Existing services handle this path; no new HLE was added. Nine threads and the
same three context switches remain, with Bgm0/Bgm1 ready and unexecuted. Their
copied arguments/game IDs, old object graphs, paused stacks/contexts and pending
callbacks remain checked. Container fallbacks and lifecycle are not established
by this observed fresh-initialization path.

The exploratory run failed the old frontier assertion after advancing:
local/reports/boot-probe-sound-collections-discovery.log. Validation evidence:
local/reports/boot-probe-sound-collections.log. Next: inspect/translate 0x0892D8BC
and identify its real service needs. Audio, title screen, gameplay, saves,
interpreter/JIT and publishing remain absent.
All sixteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-14 — first processing state reaches missing device wakeup

Translated main processing, its first-state handler, device-present/request
helpers and game thread-table lookup (144 routines). Native execution now
dispatches through the real jump table for sound state 1 and begins its first
device request. It acquires semaphore 0x4000, marks slot 0 pending and resolves
device UID 0x102. The request stops at missing sceKernelWakeupThread,
ThreadManForUser NID 0xD59EAD2F, PC 0x08A2F760, RA 0x0891D58C,
SP 0x09FC3E70, still running UID 0x106. The name/NID was checked by SHA-1.

No wake result, device counter increment or semaphore release has occurred.
The device stays asleep, sound state stays 1, slot 0 is (-1,1), and the other
seven slots are (-1,0). Semaphore count is 0 with two acquisitions/one signal,
zero semaphore waiters and game sync recursion count 1. New checks require
this actual in-progress state, target UID and live nested call frames. Nothing
is unlocked or acknowledged artificially to make the probe pass.

No HLE was added. The existing three thread transitions, nine threads, full
heap partition (101 blocks/57872 used bytes), six lightweight mutexes/102
balanced boot pairs, old object/pool graphs, child copies, paused contexts/
stacks and pending callbacks remain checked. Bgm0/Bgm1 are ready and unexecuted.
Only the first processing state/request is covered; other state handlers remain
untranslated. No full iteration, device work or audio output has completed.

The exploratory run failed the previous exact-stop assertion as expected:
local/reports/boot-probe-sound-request-discovery.log. Validation evidence:
local/reports/boot-probe-sound-request.log. Next: research and implement real
WakeupThread state/credit semantics and test wakeup without fake success.
Title screen, gameplay, saves, interpreter/JIT and publishing remain absent.
All sixteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-14 — device wake and retained credits reach missing timed delay

Reviewed WakeupThread/SleepThread in PPSSPP primary code and implemented an
independent bounded model for sleeping/ready targets. A sleeper becomes ready;
further wakes on a ready target add credits. SleepThreadCB consumes credits
before blocking, with callback guards before consumption. Preempting wakeups
use deferred native-frame unwinding and preserve the caller continuation/result.
Unsupported target/IRQ/callback states and credit capacity refuse without state
changes or success. Dormant/other-wait/suspended targets and cancel-wakeup remain
unsupported. The reference is linked in docs/services.md; no source was copied.

New --wakeups mode retains the earlier sixteen probes. Actual sound processing
now accepts three device requests, sets slots 0/1/2 pending, increments its
accepted-request counter to 3 and releases the semaphore after each request.
The device becomes ready on the first wake and holds two credits from the next
two calls. It has not resumed: active sound priority 0x12 outranks device 0x18.
Sound state advances to 2. Semaphore count is 1 with four acquisitions/four
signals total, no waiters and game sync recursion count 0.

Next stop: missing sceKernelDelayThreadCB (NID 0x68DA9E36), PC 0x08A2F7F8,
RA 0x0892D978, SP 0x09FC3EA0, current UID 0x106, requested delay 100 us.
No delay elapsed, switch or full processing iteration is fabricated. Nine threads,
the prior three switches, 144 routines, 101 heap blocks/57872 used bytes, six
lightweight mutexes/102 balanced boot pairs and two regular mutexes remain.
Old object graphs, copied child arguments, paused contexts/stacks and pending
callbacks remain checked. Bgm workers are still ready and unexecuted.

Synthetic tests cover ready-state wake, credit retention/consumption then real
sleep blocking, deferred native continuation, best-ready priority selection,
error codes, isolation, callback guards and no-mutation refusals. The exploratory
run failed its unreviewed frontier guard at the timed delay. Evidence:
local/reports/boot-probe-wakeups-discovery.log and local/reports/boot-probe-wakeups.log.
Next: implement a real timed-wait model, not an immediate-success delay stub.
Audio output, title screen, gameplay, saves, interpreter/JIT and publishing remain absent.
All seventeen probe modes and existing service tests pass at this checkpoint.

## 2026-11-14 — pending virtual delay and real device resumption

Added --timed-waits mode and a bounded DelayThreadCB model, preserving the prior
seventeen checkpoints. The caller receives a saved return continuation/result
but remains delayed until its virtual deadline. Thread readiness/start/wait
guards distinguish delayed state from sleep and semaphore waits. Only one
outstanding delay is supported; callback, tiny-delay, overflow and idle-only
contracts stop without fabricated success.

The explicit profile uses the reviewed PPSSPP normalization: below 200 us maps
to 210 virtual us, otherwise request+10. It is not hardware timing. A diagnostic
boundary API can expire the deadline and defer priority preemption, but only
after native frames unwind at a known clock boundary. Unknown stops cannot
advance time. There is no automatic CPU/cycle accounting, host sleep or idle
engine, and the native probe does not call the clock-advance API.

Native sound-main UID 0x106 now blocks at deadline 210, virtual time 0, saved
PC 0x0892D978/SP 0x09FC3EA0. The scheduler verifies and resumes the device's
saved sleep continuation. The device returns from that old idle pass and stops
at missing sceDisplayWaitVblankStartCB, NID 0x46F186C3, PC 0x08A2F6B8,
RA 0x08932CFC, SP 0x09FD36B0, current UID 0x102. The API name/NID was
checked by SHA-1. There are four real switches/two wait switches. No native
timer expiry, vblank event or new queued device work is claimed.

The new tests exercise native-frame unwind, blocking, no early expiry, deadline
expiry, actual synthetic continuation, overflow/IRQ/callback/idle refusals and
refusal to advance across unknown stops. Current main delay remains pending
with return value 0 saved for its eventual continuation. Heap stays at 101
blocks/57872 used bytes; mutexes, accepted device requests, credits, old graphs,
child arguments and callbacks remain checked. Paused contexts/stacks now belong
to user_main and sound-main; Bgm workers remain ready/unexecuted. Corpus stays 144.

The exploratory run failed its unreviewed frontier guard at the vblank import.
Evidence: local/reports/boot-probe-timed-waits-discovery.log and
local/reports/boot-probe-timed-waits.log. Next: inspect vblank waiting and extend
timing beyond this single-delay diagnostic model. Audio, rendered output, title
screen, gameplay, saves, interpreter/JIT and publishing remain absent.
All eighteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-14 — overlapping vblank/delay waits return execution to user_main

Reviewed vblank-start wait behavior and cadence in PPSSPP and implemented a
bounded wait-only model. New --vblank-waits mode opts into multiple timers;
the old eighteen modes keep their previous guards/frontiers. Virtual vblank
starts follow rational 60000/1001 Hz cadence at integer-us ceilings, phase zero.
It does not render, latch a framebuffer, deliver an interrupt or implement
hardware-accurate display phase. Unknown stops still cannot advance time.

Deadline expiry sorts by deadline/wait registration and preserves priority/FIFO
scheduling. Multiple due waiters are validated before any clock/state mutation.
Synthetic tests cover cadence/overflow, simultaneous delay and vblank waiters,
no early release, ordered expiry, actual continuation, atomic callback refusal
and IRQ wait rejection. No GPU or native timer completion is inferred from those tests.

The device now blocks at virtual deadline 16684 with saved PC 0x08932CFC;
sound-main remains delayed until 210. Virtual time is 0 and neither expired.
The scheduler really resumes user_main, which commits sound-main ID 0x106,
then stops on table-index-0 thread creation: PC 0x08A2F7D0, RA 0x08932488,
SP 0x09FDF9D0, current UID 0x100. The request is entry 0x08932904,
priority 0x20, 32 KiB stack, attributes 0x4000, options 0. No new thread/stack
was created. PSPSDK identifies the flag as VFPU access (source linked in the
service ledger). It remains rejected until initial state/instruction support
is reviewed; register preservation does not prove VFPU compatibility.

Five native switches/three wait switches, nine threads, 144 routines and the
101-block/57872-byte heap remain checked. Device requests/credits, mutexes,
object graphs and child arguments remain intact. The device and sound-main
contexts/stacks are paused and checked; Bgm workers remain ready/unexecuted.

The exploratory run failed its unreviewed frontier guard at the creation flag.
Evidence: local/reports/boot-probe-vblank-discovery.log and
local/reports/boot-probe-vblank.log. Next: review VFPU thread initialization
and framework instruction coverage. No virtual expiry, audio, rendered output,
title screen, gameplay, saves, interpreter/JIT or publishing claimed.
All nineteen probe modes and existing service tests pass at this checkpoint.

## 2026-11-14 — reviewed VFPU start profile and ready main game thread

Inspected the pinned framework's decoder/emitter/context helpers and VFPU tests.
It has genuine AOT lowering for multiple families and explicit unsupported
stops, but broad VFPU correctness is unestablished. Added an opt-in start profile
for the observed 0x4000 thread flag, with neutral prefixes, reviewed control
values and independent diagnostic NaN lanes. Reserved contents/poison are not
claimed as hardware behavior. References and limitations: docs/vfpu-review.md.
No source was copied/linked; no interpreter/JIT was enabled.

Build-VfpuProbe.ps1 creates a standalone synthetic ELF, generates/compiles C++
and executes nonuniform vector addition, zero/identity and immediate loading.
Tests check initial state, independent parent/child data and explicit rejection
of an unsupported VFPU opcode without lane changes. This is limited synthetic
coverage; it does not prove native game VFPU compatibility.

New --vfpu-threads mode creates MyThread-Main, UID 0x109, entry 0x08932904,
priority 0x20, attr 0x4000, a separate 32 KiB stack and expected controls/TLS.
The equal-priority thread becomes ready without preempting user_main and has
not executed. Table index 0 is committed to 0x109. Ten threads now exist; the
five prior switches and pending delay/vblank deadlines remain at virtual time 0.

Translated two startup-status helpers (146 game routines). Current stop is
missing sceKernelGetThreadExitStatus, NID 0x3B183E26, PC 0x08A2F7B8,
RA 0x08932584, SP 0x09FDF9E0, UID 0x100, querying background UID 0x101.
The name/NID was verified by SHA-1; no status is guessed. Heap remains 101 blocks/
57872 used bytes, with all previous graphs, mutexes, callbacks, Bgm arguments
and paused contexts/stacks checked.

Exploratory guards exposed untranslated 0x089325B0, then the missing status
service after reviewing/translating its helpers. Evidence:
local/reports/boot-probe-vfpu-discovery.log,
local/reports/boot-probe-vfpu-status-discovery.log and
local/reports/boot-probe-vfpu-threads.log. Next: the actual status-query contract.
No game-side VFPU execution, native timer expiry, audio, rendered frame, title
screen, gameplay, saves or publishing claimed.
All twenty probe modes, existing service tests and the generated-code VFPU fixture pass.

## 2026-11-14 — actual live-thread status queries reach callback guard

Reviewed GetThreadExitStatus in PPSSPP primary code and added a read-only model.
It distinguishes initial never-started dormancy, represented live states and
unknown IDs, with no UID-0 self alias. Started-but-unrepresented completion and
inconsistent flags stop explicitly rather than inventing exit values. A bounded
4096-query trace records accepted queries. No implementation source was copied.

New --exit-status mode preserves the older twenty checkpoints. Native startup
queries UIDs 0x101, 0x102, 0x103, 0x104, 0x105, 0x106 and 0x109 in order.
The real status helpers consume their not-dormant results and user_main reaches
sceDisplayWaitVblankStartCB. Current stop is its existing callback guard,
PC 0x08A2F6B8, RA 0x088F0EE0, SP 0x09FDFA00, current UID 0x100. Pending
memory-stick/power notifications remain owned by user_main; delivery is missing.
No notification is discarded, wait enqueued or time advanced to bypass the guard.

Tests verify live/initial-dormant/unknown results, current-thread alias rules,
read-only register/memory/state behavior, isolation, unknown lifecycle and
capacity/inconsistent-state refusal. Native checks require the exact seven-query
trace and pending callbacks. Ten threads, five switches, 146 game routines,
101 heap blocks/57872 used bytes and the prior object graphs, mutexes, child
arguments and paused stacks/contexts remain intact. Main/Bgm workers are still
ready and unexecuted; the two earlier virtual waits remain pending at time zero.

The exploratory run failed its unreviewed frontier guard after reaching the
callback condition. Evidence: local/reports/boot-probe-exit-status-discovery.log
and local/reports/boot-probe-exit-status.log. Next: implement owner-specific
callback delivery and inspect the reached callback bodies/services honestly.
Thread exit/termination, native VFPU execution, audio, rendered output, title
screen, gameplay, saves, interpreter/JIT and publishing remain absent.
All twenty-one probe modes, existing service tests and the generated-code VFPU
fixture pass. Final review and whitespace checks passed.

## 2026-11-14 — execute the two actual pending callback bodies separately

Inspected both callback entry bodies and the power-flags helper from the user's
decrypted executable, including tail blocks. Reviewed the entry convention and
notification transfer/return lifecycle against primary PPSSPP code, without
copying or linking implementation source. A separate 149-routine corpus adds
three AOT functions to the existing 146-routine boot corpus.

Added a bounded diagnostic dispatcher and --callback-bodies mode. It runs only
after startup has stopped/unwound and its state checks pass, before synthetic
allocator/mutex experiments. It calls owner 0x100's actual memory-stick callback
with (1, 1, 0), then its actual power callback with (1, 0x10E4, 0).
Both return zero through a diagnostic return sentinel. The memory-stick counter
becomes 1, inserted flags become 1 and power flags become 0x10E4. Full CPU state,
owner stack at/above interrupted SP, other thread stacks/contexts and scheduling
state remain preserved. Neither additional timer expiry nor a wait/switch occurs.

The first complete Build-CallbackProbe run passed: all 21 existing modes and
their service tests, the generated-code VFPU fixture, callback dispatcher tests
and both actual callback returns/effects. Evidence:
local/reports/callback-body-probe.log. Dispatcher tests include notification
transfer/renotification, complete register restoration including NaN payloads,
boundary/owner/stack refusal, nested dispatch refusal, unknown-body failure and
nonzero/inconsistent returns. Review tightened ownership-list validation and
preservation of original body-failure reasons before the final probe compilation.
Final review added a test that reaches a genuinely unbound import inside a
callback; the original failure and captured notifications remain visible with
no completion/restoration. The strengthened dispatcher tests also pass.

This is an independent callback execution experiment, not completed native
CB-wait integration. The ordinary boot mode retains its pending-callback stop;
this new probe finishes before vblank continuation. Main/Bgm workers remain
unexecuted; native virtual time remains zero. Deletion, nested/general callback
scheduling and cross-module GP are unsupported. No title screen, rendered output,
audio, gameplay, saves, interpreter/JIT or publishing. Next: integrate proven
owner-specific delivery with vblank wait continuation and inspect its next real
frontier. Details and unexecuted callback paths: callback-review.md.

## 2026-11-14 — callback wait continuation starts actual Main code

Reviewed the callback-enabled vblank enrollment contract in primary PPSSPP code
and inspected the complete Main entry through its final return. Added a separate
150-routine corpus and --callback-wait mode, preserving both older corpora and
all earlier checkpoints. No implementation source was copied or linked.

The new continuation records owner, complete CPU, identity, virtual time and
deadline at the pending-callback stop. After both actual callbacks return and
their state-preservation checks pass, it re-enters the real vblank import wrapper.
The existing handler stages a blocking wait; the deferred scheduler switch occurs
only after native guest frames unwind. user_main stays waiting at deadline 16684
with its full continuation saved at PC 0x088F0EE0. The sixth switch selects
MyThread-Main UID 0x109. Its actual AOT prologue saves s0-s3/RA and requests
sceKernelChangeCurrentThreadAttr(0, 0x4000). This is unbound and stops at
PC 0x08A2F780, RA 0x08932928, SP 0x09FABEA0, K0 0x09FABF00.

The exploratory run reached that new stop and failed the deliberately unreviewed
frontier guard. Final checks now require that precise missing service and all
CPU/stack effects of the real Main prologue. They also verify three unchanged
paused stacks/contexts, all three virtual waits, the remaining ready queue,
completed callback effects and unchanged 101-block/57872-byte startup heap.
user_main and DevModule wait for vblank 16684; SoundMain waits until 210.
Virtual time is still zero: no expiry, vblank event or display output occurred.

Build-CallbackWaitProbe.ps1 passes: the 21 earlier modes and service tests,
generated-code VFPU fixture, callback body/dispatcher tests, separate callback
body execution and new continuation tests/execution checkpoint. Evidence:
local/reports/callback-wait-discovery.log and local/reports/callback-wait-probe.log.
Continuation tests verify enrollment/blocking without expiry and refusal when
notifications remain, time/context/owner changes, a callback fails, interrupts
are disabled or the import boundary is incorrect. They also check one-shot use.

Main has now begun executing; its FPU-control and VFPU setup have not run. This
is a bounded zero-elapsed, initial running-owner callback wait path, not a general
callback scheduler or accurate PSP cycle/display model. General nested/deletion/
cross-module/waiting-owner callbacks and near-frame-boundary timing are unsupported.
No audio, rendered output, title screen, gameplay, saves, interpreter/JIT or
publishing. Next: review and implement the requested thread-attribute transition
with real state validation, then inspect the next native frontier. Detailed
scope and reference: callback-wait-review.md.

## 2026-11-14 — real Main readiness wait selects Disc

Reviewed sceKernelChangeCurrentThreadAttr and its illegal-mask result in primary
PPSSPP code, plus the game's actual import record. Added a bounded service for
unchanged current-thread attributes with strict masks, owner/identity/start-state
validation and a recorded before/after request. Main's actual request is
(clear=0, set=0x4000) on an already 0x4000 thread. It succeeds without resetting
its CPU/vector state. Actual VFPU permission toggles remain explicit stops;
permission traps and lazy ownership are still unimplemented. No source copied.

Inspected/translated the complete 0x1C-byte readiness helper at 0x088FACD4.
A new separate 151-routine probe first verifies the previous exact missing-
attribute checkpoint, then binds the new service and re-enters its actual import
wrapper. Main executes cfc1/ins/ctc1 and changes FCR31 from 0xE00 to zero. The
real helper returns false from the zero-valued game global at 0x08AC96C8; Main
takes its real vblank-wait branch. No flag, readiness result or startup success
is invented. Its saved continuation is PC/RA 0x0893294C, SP 0x09FABEA0, v0=0.

The seventh switch (fifth blocking switch) selects Disc UID 0x103. The final
explicit stop is No recompiled function registered at 0x08932BF4. Disc's initial
context is unchanged and none of its instructions has run. Main, user_main and
DevModule wait for vblank 16684, with timer orders 4, 3 and 2; SoundMain's delay
remains at 210/order 1. Virtual time is zero with no expiry or vblank event.
All four paused full stacks/contexts, exact Main CPU/FCR31 effects, ready queue,
callback effects and 101-block/57872-byte startup heap remain checked.

The initial discovery run reached Main's pending wait and failed the unreviewed
frontier guard as intended. After review, the targeted probe passed through the
seventh switch and untranslated Disc stop. Evidence:
local/reports/main-attribute-discovery.log and local/reports/main-attribute-check.log.
Service tests cover every VFPU mask combination, unrelated existing bits,
illegal masks/order, unchanged vector controls/NaN payloads, unknown/inconsistent
owners, pending handoffs, identity mismatch and diagnostic trace exhaustion.

No later game-side VFPU instructions, graphics, audio, title screen, gameplay,
saves, interpreter/JIT or publishing. Next: translate/review Disc's actual entry
and its first called routine (0x08902200), then follow the real initialization
requirements. The writer of Main's readiness state still needs investigation.
Details and primary references: thread-attribute-review.md.
Final Build-MainAttributeProbe.ps1 run passes: all 21 original modes/service
tests, generated-code VFPU fixture, callback body and wait probes/tests, new
attribute tests and the complete new execution checkpoint. Final evidence:
local/reports/main-attribute-probe.log. Review and whitespace checks passed.

## 2026-11-14 — actual Disc startup reaches the medium query

Inspected Disc's entire entry through its return and its first initializer.
A separate 153-routine corpus adds Disc entry 0x08932BF4/0x70 and UMD initializer
0x08902200/0x7C. --disc-start preserves the older 151-routine untranslated-entry
checkpoint while executing those two actual game bodies. Disc creates callback
0x3003 under UID 0x103, entry 0x08902140/common zero, and the game stores its ID
at 0x08AC97B0. It stops at missing sceUmdRegisterUMDCallBack, PC 0x08A2F518,
RA 0x08902230, SP 0x09FCB6A0. The callback body is untranslated and unexecuted.

Reviewed registration in primary PPSSPP UMD code and verified the import record.
Added only a single-slot UMD callback registry: valid known callbacks register
or replace the slot, invalid IDs return 0x80010016, trace exhaustion stops before
mutation. Registration neither transfers ownership nor signals a callback.
No implementation source was copied/linked. --umd-registration validates the
missing-registration checkpoint before binding it, then the actual game request
registers 0x3003 and proceeds to unbound sceUmdCheckMedium at PC 0x08A2F500,
RA 0x08902238, same SP/UID. No disc-presence result is supplied.

The first full startup run passed the new Disc checkpoint. Its build script had
already been loaded before the added registration test/mode was appended, so
the extended entry point was run separately and then the final full script was
rerun. Targeted UMD registration execution and service tests pass. Evidence:
local/reports/disc-start-probe.log and local/reports/disc-umd-registration-check.log.
Tests cover unknown IDs, untranslated entries, one-slot replacement/repetition,
owner/pending-notification/context/memory isolation and capacity refusal. Native
checks derive the exact full Disc CPU and saved returns, verify the game callback
ID store and owner metadata, and preserve all four paused full stacks/contexts.

Seven switches/five blocking switches, four pending waits, callback effects,
101-block/57872-byte startup heap and zero virtual time/expiry remain checked.
Main's readiness state remains zero. UMD media, activation, drive waits and game
filesystem reads are not implemented. No rendered output, audio, title screen,
gameplay, saves, interpreter/JIT or publishing. Next: investigate dump-backed
media/filesystem requirements and the real medium/activation/wait contracts;
do not force presence/readiness to bypass them. Details: disc-start-review.md.
Final Build-DiscProbe.ps1 run passes the complete preceding chain, service tests,
both new execution modes and UMD registration tests. Evidence:
local/reports/disc-probe.log. Final review and whitespace checks pass; no game
executables, dumps, modules or generated game code are tracked in Git.

## 2026-11-14 — verified dump backs the actual medium query

Inspected existing ISO inventory/hash handling and the framework hash helper.
The latter materializes whole files; added a native Windows read-only reader
with one-megabyte streaming CNG SHA-256 instead. It holds one shared-read handle
from identity verification through the medium experiment, denying ordinary
conflicting writes/delete/rename. The actual 880771072-byte user dump matches
the previously reviewed full hash. Additional limited primary-volume/endian/
root-extent checks pass. This is not yet a guest filesystem or full ISO parser.

Reviewed PPSSPP's inserted/absent query, Microsoft handle/hash contracts and
ECMA-119 primary-volume fields. No implementation source copied/linked. The
separate media binary keeps the same 153 AOT game routines and adds only host
media services; preceding builds retain their dependency setup. The user path
is passed privately through the process environment and restored afterward.

After verifying the exact previous missing-medium checkpoint, --umd-medium
opens/verifies the real image and answers inserted=1 from that held backing.
The actual game branch skips the absent-disc wait and requests
sceUmdActivate(1, "disc0:"). It stops at that genuinely unbound import:
PC 0x08A2F528, RA 0x08902258, SP 0x09FCB6A0, UID 0x103. No activation success,
ready state, notification, wait completion or asset-file read is invented.
Input/identity/format failures stop rather than being reported as absence or
presence. Explicit-empty-drive behavior is tested separately, not used natively.

Full CPU/branch effects, four paused stacks/contexts, ready queue, seven
switches, four pending waits, zero time/expiry, zero Main readiness and
101-block/57872-byte startup heap remain checked. Extended the UMD callback
registry object's lifetime to the harness scope so its handler remains valid
across the added media step. Synthetic fixtures test independent hash agreement,
Windows sharing, handle release on failed validation, missing/wrong/invalid
inputs, out-of-range root extents, backed/empty results and preservation/capacity
refusal. Review strengthened the root-range fixture to corrupt both endian
copies consistently, so it actually reaches the extent-bounds check.

The targeted real-dump probe and final Build-MediaProbe.ps1 chain both pass,
including all earlier modes/service tests, VFPU fixture, new media tests and
the final exact unsupported activation checkpoint. Evidence:
local/reports/umd-medium-check.log and local/reports/umd-medium-probe.log.
Review/whitespace and tracked-game-file checks pass. No game files/assets/code
or user dump paths were added to Git; nothing published.

The host read the ISO for identity/header verification; recompiled code still
has no activated/mounted disc0: or asset-file access. PSP hardware/service models
are still required, and there is no interpreter/JIT fallback, rendered output,
audio, title screen, gameplay or saves. Next: review the real activation and its
timing/notification contract, then implement dump-backed filesystem operations
as requested by executed game code. Details: umd-medium-review.md.

## 2026-11-14 — accept pending activation, stop at the real drive wait

Reviewed the primary PPSSPP activation/notification path, status bit definitions
and PSPSDK UMD interface. Distinguished asynchronous request acceptance from
completed activation/readability and noted differing names for bit 0x20.
No implementation source copied/linked. Added only the verified-image mode-1
request profile, with exact user-space disc0: name, owner/start/identity, SDK,
backend, callback, capacity and deadline validation. Invalid arguments return
their reviewed error; unsupported states stop without request/result mutation.

The new --umd-activate mode keeps the same 153 AOT game routines and verifies
all preceding checkpoints/full locked-image hash first. The real game request
records owner 0x103, callback 0x3003, time 0 and pending activation at 4000 us.
It queues one owner-specific callback notification with argument 0x32 from the
known nonzero SDK profile, then returns request acceptance. activated remains
false. The callback body is still untranslated/unexecuted, and game-side UMD
status fields remain zero. No mounting, completed activation or ready/readable
drive result is supplied.

The actual game return path calls sceUmdWaitDriveStat(0x20), which is genuinely
unbound. Exact new stop: PC 0x08A2F510, RA 0x08902260, SP 0x09FCB6A0, UID 0x103.
No new thread wait has enrolled. All four prior full paused stacks/contexts,
ready queue, seven switches, four prior waits, zero time/expiry, zero Main
readiness and 101-block/57872-byte startup heap remain checked. The activation
deadline is only a pending diagnostic record; it is not yet in a unified global
event coordinator and no completion handler exists.

Tests cover accepted/repeated scheduling, SDK-zero argument 0x22, no registered
callback, invalid modes/names/pointers, unsupported mode 2, unknown SDK/owner,
unstarted or mismatched owner, missing/failed backend, pending handoff, invalid
callback lifecycle, notification/trace capacity and deadline overflow. Refused
requests preserve CPU/vector/NaN state, notification counts, request records,
deadline and clock; backend errors retain their actual reason. The targeted
real-image activation probe passes. The final Build-MediaProbe.ps1 run passes
the complete earlier chain, original medium mode, media/activation tests and
new exact execution checkpoint. Evidence:
local/reports/umd-activation-check.log and local/reports/umd-activation-probe.log.
Review and whitespace checks pass.

Next: enroll the actual non-CB UMD drive wait and coordinate readiness/completion
with existing thread deadlines. Filesystem-backed completion and actual UMD
callback execution remain required before claiming a readable drive. No guest
asset reads, rendered output, audio, title screen, gameplay, saves, interpreter/
JIT or publishing. Detailed semantics/limits: umd-activation-review.md.

## 2026-11-14 — actual Disc drive wait selects Decode

Reviewed the non-CB sceUmdWaitDriveStat contract in primary PPSSPP code. Added
only the observed unsatisfied mask-0x20 case while the verified-image activation
is pending at a future deadline. Invalid masks with no waitable bits return the
reviewed error; other masks, satisfied/expired states, unsafe contexts, failed
backend and idle scheduling remain explicit stops. No implementation copied.

Added waiting_umd to thread state and a UMD handoff kind. Updated current/ready
selection, status/start, semaphore/sleep wake guards, timer expiry and handoff
validation so a UMD waiter cannot accidentally become running/ready or be
released by another wait mechanism. The new field is appended to preserve older
aggregate fixture layout. The wait stages its real continuation and unwinds
before the existing scheduler commits the transition. Pending owner callbacks
remain untouched by this non-CB service.

In --umd-drive-wait, Disc UID 0x103 now genuinely blocks with mask 0x20, saved
PC/RA 0x08902260, SP 0x09FCB6A0, v0=0. Its notification remains count 1/argument
0x32; the callback body is still untranslated/unexecuted. The eighth switch
(sixth blocking switch) selects Decode UID 0x104 and is appended to switch
history. Exact final stop: No recompiled function registered at 0x08932BA4.
Decode's full initial CPU is unchanged, proving none of its instructions ran.

There are five blocked threads and five preserved full stacks/contexts: Disc's
UMD wait plus SoundMain's delay and the three vblank waits. Ready queue is
0x101/0x105/0x107/0x108. Activation stays pending at 4000 and activated is false;
the existing thread timer serial remains 4 and virtual time is zero. No timer,
activation, callback or filesystem completion occurs. The 101-block/57872-byte
heap and real zero readiness state remain checked.

Tests cover deferred enrollment/switching, complete CPU continuation, live
thread status, restart/sleep/semaphore/timer isolation, contradictory wait/ready
flags and refusals for masks, activation deadlines/state, dispatch/idle/backend,
identity, continuation and capacity. Review added real conflicting semaphore
and due-timer cases to prove they refuse before releasing a UMD waiter. These
tests pass, as does targeted real-image execution. Final Build-MediaProbe.ps1
passes the complete preceding chain, original media/activation modes and all
new wait tests/execution checks. Evidence:
local/reports/umd-drive-wait-check.log and local/reports/umd-drive-wait-probe.log.
Review and whitespace checks pass.

Inspected Decode's unexecuted 0x50-byte entry; its first call is 0x088FB818.
Next: translate/review that actual startup path, then coordinate UMD completion
with thread deadlines and a real filesystem backend. General masks/CB/timeout/
cancellation and drive-wake support remain absent. No readable/mounted disc0:,
game asset reads, rendered output, audio, title screen, gameplay, saves,
interpreter/JIT or publishing. Details: umd-drive-wait-review.md.

## 2026-11-14 — actual Decode object and eight-record pool

Inspected the complete Decode entry 0x08932BA4/0x50, initializer
0x088FB818/0xA0 and constructor 0x088FB76C/0xAC. Added a separate 156-routine
corpus and --decode-start mode after the preceding regression chain. No PSP
service implementation was added: these actual game routines reuse already
translated manager, base-object/link and pool helpers. Diagnostic labels do
not establish a particular codec/media pipeline or recovered debug symbols.

The real entry constructs its object and pool, assigns a vtable/new serial ID,
stores the pointer at 0x08AC96D8 and copies the source field at 0x08AC96DC.
Four new allocations have payload sizes 64, 32, 34192 and 16 bytes: the object,
descriptor, eight 0x10B0-byte record slots plus allocation padding, and bitmap.
The bitmap is zero; no record slot is checked out. Used payload grows by 34304
from 57872 to 92176, and manager blocks grow from 101 to 105.

The actual initializer then calls untranslated 0x0892FF50. Exact stop:
No recompiled function registered at 0x0892FF50, RA 0x088FB8A0,
SP 0x09FC8EA0, UID 0x104. Inspection suggests shared-root initialization/object
insertion, so its registration role is an inference. It has not executed and
the shared root remains unchanged. Constructor completion is not completed
registration or functional Decode processing.

Checks validate all new pointers/sizes/fields, span/stride/count, bitmap, serial
increment, vtable, saved frames, argument/callee/vector state and restored
allocation-mode flag. Every prior used allocation's payload is captured before
execution and compared byte-for-byte afterward, alongside the full manager
partition/list/accounting checks. Existing heap headers may legitimately change;
all old payloads remain intact. All five full paused stacks/contexts and thread
states/deadlines, eight switches, pending Disc wait/notification/activation,
virtual time zero and Main readiness zero remain checked.

The exploratory targeted run reached the unknown registration body and failed
the deliberately unreviewed guard. After inspection, targeted construction
checks passed. Final Build-DecodeProbe.ps1 also passes the complete earlier
chain and new execution checkpoint; its final executable was rebuilt after the
reviewed checks. Evidence: local/reports/decode-start-check-discovery.log,
local/reports/decode-start-check.log and local/reports/decode-start-discovery.log.
Review and whitespace checks pass. Earlier 153-routine modes retain their
original exact untranslated-Decode endpoint.

Next: translate the inspected registration body and validate its root/link
changes and any new allocations, then follow the actual worker startup.
There is still no Decode processing, readable/mounted disc0:, activation
completion, game asset read, audio, rendered output, title screen, gameplay,
saves, interpreter/JIT or publishing. Details: decode-start-review.md.

## 2026-11-14 — actual shared-root registration returns

Inspected the complete 0xBC-byte body at 0x0892FF50 through its return. Added a
separate 157-routine corpus and --decode-register mode after the complete older
regression chain. The original 156-routine checkpoint remains strict and stops
at untranslated registration. No HLE replacement or synthetic return was added.

The real registration finds the shared root empty, allocates 0x24 requested
bytes (48 payload bytes), constructs its base object and inserts Decode's object
using the existing AOT link helper. Direct checks verify the new global root,
root->child and child->root links, terminated next link, distinct allocation,
both serial IDs and preserved vtables/pool fields. The root takes the next
serial after Decode's object. The full manager partition/list/accounting now
contains 106 blocks/92224 used bytes; every payload that existed before Decode
startup remains byte-for-byte intact.

Registration and the actual initializer return. Decode calls readiness helper
0x088FB8D8, which remains genuinely untranslated. Exact new stop:
No recompiled function registered at 0x088FB8D8, RA 0x08932BBC,
SP 0x09FC8EB0, UID 0x104. The initializer frame has unwound, callee registers
are restored and the entry's saved return address remains checked. No readiness
value is fabricated and no Decode processing has started.

All five paused full stacks/contexts, thread states/deadlines, ready queue,
eight switches, pending Disc wait/notification/activation, virtual time zero
and Main readiness zero remain checked. The nonempty-root/multiple-child and
cleanup branches are translated but unexercised; this checkpoint validates only
the actual first insertion into an empty root.

Targeted native execution and final Build-DecodeRegistrationProbe.ps1 both pass.
The latter runs the complete preceding service/probe chain and validates the
new graph, heap and exact missing-readiness endpoint. Evidence:
local/reports/decode-registration-check.log and local/reports/decode-registration-probe.log.
Review/whitespace checks pass. No game files or assets added to Git; nothing
published. Next: execute the real readiness helper and inspect the worker's
next actual processing requirement. No mounted/readable disc0:, activation
completion, game asset read, rendering, audio, title screen, gameplay, saves
or interpreter/JIT. Details: decode-registration-review.md.

## 2026-11-14 — actual Decode empty-list sleep selects Data

Inspected the complete object-ready helper 0x088FB8D8/0x1C, object getter
0x088FB8F4/0x0C and pending-work routine 0x088FBAD8/0x108 through its return.
Added a separate 160-routine corpus and --decode-idle mode after the full older
chain. No HLE service or synthetic readiness was added; actual pointer-based
game logic reaches its empty-list path and the existing AOT sleep wrapper.

The real UID lookup selects Decode's row at 0x08ACA2F0 (row 3), verifies UID
0x104 and sets byte 0x08ACA30C from zero to one. My initial checkpoint assumed
row 4 from creation order; native tracing exposed that incorrect assertion.
Corrected the expected row/index and coupled it to the actual UID word, leaving
all game code/state untouched. The Data row's flag is still zero. Source-line
diagnostics now make checkpoint assertion failures easier to locate.

Decode stages its actual SleepThreadCB continuation at PC/RA 0x089327C8,
SP 0x09FC8E80. Checks verify the live entry/process/wrapper frames, saved returns,
argument/callee/vector state, empty list and free pool bitmap. The ninth switch
(seventh blocking switch) then commits Decode's sleep and selects Data UID
0x105. Exact next stop: No recompiled function registered at 0x08932B54.
Data's entire initial CPU remains unchanged; none of its instructions ran.

All six paused full stacks/contexts, ready queue 0x101/0x107/0x108, registration
links, object/pool/serial/vtable fields, every pre-Decode used payload and
106-block/92224-byte heap remain checked. Disc's wait and pending count-1/
argument-0x32 notification are intact. The four prior thread timers and pending
activation at 4000 remain unexpired; virtual time and Main readiness remain
zero. Decode's idle call neither consumes a record nor completes a media event.

Targeted corrected execution and final Build-DecodeIdleProbe.ps1 both pass,
including the complete earlier service/probe chain and new native checkpoint.
Evidence: local/reports/decode-idle-discovery.log (wrong-row assertion trace),
local/reports/decode-idle-check.log and local/reports/decode-idle-probe.log.
Review/whitespace checks pass. The 157-routine mode preserves its original
strict missing-readiness endpoint.

Next: inspect/translate Data's entry and actual initialization. Populated-record
iteration, virtual job calls, the progress/delay branch and decoding algorithms
are untested, with untranslated callees remaining explicit stops. No records
decoded, readable/mounted disc0:, activation completion, game asset read,
rendering, audio, title screen, gameplay, saves, interpreter/JIT or publishing.
Details: decode-idle-review.md.

## 2026-11-14 — actual Data constructor commits Main's first readiness pointer

Inspected complete Data entry 0x08932B54/0x50, initializer 0x088FAB1C/0x8C
and constructor 0x088FA958/0x1C4. Added a separate 163-routine corpus and
--data-start mode after the entire preceding regression chain. The original
160-routine mode retains its strict untranslated-Data endpoint. No new HLE
implementation or synthetic readiness was added.

Actual game code allocates its root, mutex, two base records and 64-record
pool through existing AOT helpers and the established lightweight-mutex model.
Seven new payloads are 32/64/48/48/32/6416/16 bytes, adding 6656 used bytes.
The independently traversed manager now has 113 blocks/98880 used bytes.
Checks require distinct new allocations, root links, two serial increments,
base-record vtables/empty fields, mutex name/kind/work-area/attributes/UID
0x2006 and pool span 6400/stride 100/count 64 with three zero bitmap words.
All earlier payloads, including Decode's new state, remain byte-for-byte intact.

The real initializer commits the root at 0x08AC96C8, the pointer Main's first
readiness helper tests. Main is still blocked and has not rechecked it. Data
then calls untranslated 0x088F8F80 and stops before its body executes:
No recompiled function registered at 0x088F8F80, RA 0x088FAB90,
SP 0x09FC66A0, UID 0x105. Global 0x08AC96C0 remains unchanged. Data's initializer
has not returned, and the new pointer does not establish usable file access.

Native checks validate live frames, arguments/callee/vector state, restored
allocator flags, all six full paused stacks/contexts and unchanged thread
states/deadlines/ready queue. Nine switches, zero virtual time/expiry and the
pending Disc wait/notification/activation remain intact. Data has not reached
its own idle path; its game-owned sleep flag remains zero.

The exploratory targeted run reached this helper and failed the deliberate
unreviewed-frontier guard. Reviewed construction checks then passed. Final
Build-DataProbe.ps1 passes the complete earlier service/probe chain and new
Data execution checkpoint. Evidence: local/reports/data-start-discovery.log,
local/reports/data-start-check.log and local/reports/data-start-probe.log.
Review and whitespace checks pass; nothing published or added from game assets.

Next: inspect/translate the actual 0x088F8F80 helper and validate its state and
allocations before following the initializer further. No record processing,
mounted/readable disc0:, activation completion, asset reads, rendered output,
audio, title screen, gameplay, saves or interpreter/JIT. Details:
data-start-review.md.

## 2026-11-14 — auxiliary pools complete and Data initializer returns

Inspected the complete 0x10C-byte helper at 0x088F8F80 and the 0x0C-byte Data
getter at 0x088FACF0. Added a separate 165-routine corpus and --data-pools mode,
preserving the earlier 163-routine missing-helper checkpoint. No HLE replacement
or synthetic readiness/result was added.

Actual game code cold-initializes pools at globals 0x08AC96C0/0x08AC96C4.
The first has stride 40/count 80/span 3200; the second stride 1/count 64/span 64.
Each has a 32-byte descriptor and 16-byte bitmap, with data payloads 3216 and
80 bytes. Six distinct new allocations add 3392 used bytes. All descriptor
fields and three zero bitmap words per pool are checked. The full manager now
has 119 blocks/102272 used bytes: 13 new allocations/10048 used bytes across
Data construction and auxiliary initialization. All earlier used payloads,
Data root/mutex/records, serial IDs and the original 64-slot pool remain checked.

The actual helper and Data initializer return. The existing pointer-based ready
test takes its real nonzero branch, then the new getter returns the actual root.
Data calls untranslated processing entry 0x088FB1F0 and stops before its body:
No recompiled function registered at 0x088FB1F0, RA 0x08932B84,
SP 0x09FC66B0, UID 0x105. Only the entry frame remains; saved return and callee/
vector state are checked. Main has not resumed from its earlier vblank wait.

Six paused full stacks/contexts, thread states/deadlines/ready queue, nine
switches, zero virtual time/expiry and pending Disc wait/notification/activation
remain intact. Targeted native execution passes. The pool initialization reuse
branch is translated but unexercised; tests require both globals initially zero.
Their higher-level role has not been established. No record is checked out or
processed, and no asset or filesystem result is supplied. Detailed scope:
data-pools-review.md.
Final Build-DataPoolsProbe.ps1 passes the complete earlier service/probe chain
and the new exact processing-entry checkpoint. Evidence:
local/reports/data-pools-check.log and local/reports/data-pools-probe.log.
Review/whitespace checks pass. Next: inspect/translate Data's processing entry
and follow its actual requirements. No mounted/readable disc0:, activation
completion, game asset read, rendering, audio, title screen, gameplay, saves,
interpreter/JIT or publishing.

## 2026-11-14 — Data empty-list processing sleeps; Bgm0 selected

Inspected Data processing entry 0x088FB1F0 through its final return/delay slot
(0x158 bytes), excluding the separate loop at 0x088FB348. Added a separate
166-routine corpus and --data-idle mode; earlier checkpoints remain intact.

Actual game code takes its empty-list branch, locks Data's existing mutex,
stores the no-progress boolean at root+16, unlocks and calls the existing
SleepThreadCB wrapper. It obtains UID 0x105 and sets the corresponding game
table flag at 0x08ACA32C. Native checks validate the unlocked mutex, three
live frames and saved registers/returns, heap/pools and all prior payloads.
No allocation is added: 119 blocks/102272 used bytes remain.

After native frames unwind, the tenth switch (eighth blocking switch) commits
Data's sleep and selects Bgm0 UID 0x107. Execution stops immediately at its
untranslated entry 0x08932EB8 with its entire initial CPU unchanged. Seven
paused full stacks/contexts are preserved; Background and Bgm1 remain ready.
Virtual time stays zero, with the earlier delay/vblank/Disc waits, queued UMD
notification and uncompleted activation record unchanged.

Targeted native execution and the complete Build-DataIdleProbe.ps1 regression
chain pass. Logs: local/reports/data-idle-check.log and
local/reports/data-idle-probe.log. Review and whitespace checks pass; no game
files or generated bodies are tracked. Details: data-idle-review.md.

Only the empty-list branch has run. Populated-record handling and its callees
remain untested/unsupported where untranslated. No new HLE service or invented
work result was added. Next: inspect Bgm0's actual entry and startup calls.
No readable/mounted disc0:, activation completion, guest asset read, rendered
output, audio, title screen, gameplay, saves, interpreter/JIT or publishing.

## 2026-11-14 — Bgm0 entry reads channel zero and looks up its worker

Inspected the complete thread entry at 0x08932EB8 (0x50 bytes) and the lookup
at 0x08929088 (0x18 bytes). Added a separate 168-routine --bgm-start corpus,
retaining the earlier untranslated-entry checkpoint. The shared Bgm entry's
presence is now explicitly checked against the selected mode during earlier
thread creation checks; this does not execute either worker prematurely.

Actual game code reads channel zero from Bgm0's owned StartThread argument
copy, loads its existing 224-byte worker through global 0x08ACA068, then calls
untranslated processor 0x0892A78C. The stop is before that processor executes:
PC 0x0892A78C, RA 0x08932EE4, SP initial minus 16, UID 0x107. Tests compare
the entire live CPU, the entire Bgm0 stack with only its two saved words changed,
the unchanged stored initial context and all earlier used heap payloads.
The heap remains 119 blocks/102272 used bytes.

Seven paused full stacks/contexts, ten switches/eight blocking switches,
ready queue, zero virtual time and pending media/timers remain checked.
No audio or scheduling service is invoked by this new segment. Targeted
native execution passes; evidence: local/reports/bgm-start-check.log.
Detailed scope and untested branches: bgm-start-review.md.

Build-BgmStartProbe.ps1 passes the complete preceding regression chain and
the new exact processing-entry checkpoint; evidence:
local/reports/bgm-start-probe.log. Review/whitespace checks pass. Game files
and generated bodies remain untracked; nothing is published.

Next: inspect the complete processing routine and its first helper 0x08931F54,
which uses a table-driven indirect call. No replacement success is added.
Null-argument return, processing loop, exit helper and Bgm1 execution remain
untested. No mounted/readable disc0:, activation completion, guest asset read,
rendering, audio, title screen, gameplay, saves, interpreter/JIT or publishing.

## 2026-11-14 — Bgm0 empty-work processing reaches its indirect idle handler

Inspected the complete 0x34C-byte processor at 0x0892A78C through its return
delay slot at 0x0892AAD4. Confirmed both synchronization dispatchers and their
kernel mutex wrappers were already in the corpus. Added only the processor
to a separate 169-routine --bgm-process mode, preserving earlier checkpoints.

Actual game code performs two mutex lock/unlock pairs, reads the initial zero
work flag and selects the first descriptor at 0x08ACA074. Its zero adjustment/
index and target 0x08929E1C are checked before execution. The real indirect call
reaches that untranslated target with the original worker pointer and stops:
PC 0x08929E1C, RA 0x0892A960, SP initial Bgm0 SP minus 64, UID 0x107.

The first investigative run intentionally stopped for checkpoint inspection;
it exposed the indirect target without a replacement result. Completed tests
then verified the entire live CPU, entire Bgm0 stack including residual helper
frames, unchanged stored initial context and every existing used heap payload.
Heap accounting remains 119 blocks/102272 used bytes. Kernel mutex counters
rise from two startup pairs to four total pairs; both objects end unlocked with
owner 0xFFFFFFFF. Seven paused full contexts/stacks and all pending waits/media
state remain checked at time zero. Targeted native execution passes:
local/reports/bgm-process-check.log. Detailed scope: bgm-process-review.md.

The selected idle handler's 0x64-byte body was inspected: it contains mutex-
protected conditional flag handling followed by the existing sleep wrapper.
It is not translated in this corpus and has not run. Next: translate it and
validate the actual sleep path before another switch. Populated-work branches,
later waits/loops and Bgm1 remain untested. No new HLE, invented work result,
mounted/readable disc0:, activation completion, guest asset read, rendering,
audio, title screen, gameplay, saves, interpreter/JIT or publishing.

Build-BgmProcessProbe.ps1 passes the complete preceding regression chain and
the new exact indirect-handler checkpoint. Evidence:
local/reports/bgm-process-probe.log. Review/whitespace checks pass. No game
files or generated bodies are tracked; nothing is published.

## 2026-11-14 — Bgm0 idle handler sleeps; Bgm1 selected before execution

Inspected the complete 0x64-byte idle handler at 0x08929E1C. Added a separate
170-routine --bgm-idle corpus, preserving the 169-routine missing-handler stop.
Actual game code acquires its existing mutex, skips the state-3 flag branch
because worker+32 is zero, releases the mutex and calls the worker sleep wrapper.
Bgm0 now performs three real lock/unlock pairs; total kernel counts are five
of each including startup. Both mutex objects end unlocked, owner 0xFFFFFFFF.

The actual sleep wrapper obtains UID 0x107, matches row 0x08ACA3B0 and changes
byte 0x08ACA3CC from zero to one. SleepThreadCB stages continuation PC/RA
0x089327C8, SP initial Bgm0 SP minus 96 (0x09FBBE50). Tests compare the whole
live CPU, entire Bgm0 stack including four live frames/residual mutex saves,
unchanged heap payloads and the stored wait context. Heap accounting remains
119 blocks/102272 used bytes. No new HLE or synthetic idle result is added.

After native frames unwind, the eleventh switch (ninth blocking switch) commits
Bgm0's sleep and selects Bgm1 UID 0x108. All eight paused full stacks/contexts
remain checked. Only Background 0x101 remains ready. No earlier wait, media
activation or notification completes, and virtual time remains zero.

This diagnostic checkpoint deliberately ends after the handoff, before Bgm1
executes its already translated entry 0x08932EB8. Its full CPU is still its
initial context and its independent argument still contains channel one. The
runtime retains the preceding wait-stop reason until another run begins;
there is no missing-function claim at this boundary. Expected incomplete
milestone exit remains 10. Targeted native execution passes; evidence:
local/reports/bgm-idle-check.log. Details: bgm-idle-review.md.

Next: run the actual Bgm1 channel-one entry and follow any differing behavior.
State-3 flag handling, queued work, post-wake continuation and Bgm1 execution
remain untested. No mounted/readable disc0:, activation completion, guest asset
read, audio, rendering, title screen, gameplay, saves, interpreter/JIT or
publishing.

Build-BgmIdleProbe.ps1 passes the complete preceding regression chain and the
new exact sleep/handoff checkpoint. Evidence: local/reports/bgm-idle-probe.log.
Review/whitespace checks pass; game files and generated bodies remain outside
Git. Nothing is published.

## 2026-11-14 — Bgm1 channel-one startup sleeps; Background selected

Added --bgm1 and a reproducible Build-Bgm1Probe.ps1 using the same 170-routine
corpus. No new game body or HLE is added. The shared Bgm checker now accepts
channel zero or one; channel-one coverage is restricted to the full actual
processing/idle path. Earlier channel-zero checkpoints retain their assertions.

Bgm1's real entry reads channel one from its independent argument, obtains its
separate 224-byte worker through global 0x08ACA06C, performs three mutex pairs,
follows the state-zero idle path and sleeps. The actual wrapper obtains UID
0x108, finds row 0x08ACA3D0 and changes byte 0x08ACA3EC from zero to one.
Continuation PC/RA is 0x089327C8, SP initial minus 96 (0x09FB3E50). The entire
live CPU, full Bgm1 stack including channel-dependent saves/residual helper
frames, stored wait context and all used heap payloads are checked.
Heap accounting stays 119 blocks/102272 used bytes. Total kernel mutex counts
are eight locks/eight unlocks, including two startup pairs and three per Bgm
worker; both objects end unlocked with owner 0xFFFFFFFF.

After native frames unwind, the twelfth switch (tenth blocking switch) commits
Bgm1's sleep and selects Background UID 0x101. Execution stops immediately at
untranslated entry 0x08932B1C with Background's full initial CPU unchanged.
Nine blocked full stacks/contexts remain intact and the ready queue is empty.
Virtual time remains zero, with no timer expiry, activation completion or
notification delivery. Targeted execution passes: local/reports/bgm1-check.log.
Detailed scope and limitations: bgm1-review.md.

Inspected Background's complete 0x38-byte entry; its first call is 0x08931B10.
Next: inspect that helper and translate Background's startup path. Queued work,
state-3 flags, post-wake behavior and Background execution remain untested.
No mounted/readable disc0:, activation completion, guest asset read, audio,
rendering, title screen, gameplay, saves, interpreter/JIT or publishing.

Review strengthened the final checkpoint with exact SoundMain/vblank deadlines
and timer ordering, Disc's 0x20 wait mask and the empty ready-queue marker.
Build-Bgm1Probe.ps1 passes the complete preceding regression chain and the
new exact Background-entry checkpoint, including those checks. Evidence:
local/reports/bgm1-probe.log. Review/whitespace checks pass. Game files and
generated bodies remain outside Git; nothing is published.

## 2026-11-14 — Background constructs its root, queue pool and mutex

Inspected entry 0x08932B1C/0x38 bytes, cold initializer 0x08931B10/0x94,
constructor 0x08931A14/0xFC and getter 0x08931C84/0x0C. Added a separate
174-routine --background-start corpus preserving the earlier exact entry stop.
Existing manager, node-pool and mutex construction helpers handle its calls;
no new HLE or host root/readiness/work result is added.

The actual initializer cold-constructs and publishes root global 0x08ACA1E8.
Six distinct allocations have aligned payloads 16/16/32/144/16/64 bytes: root,
queue, descriptor, data, bitmap and mutex. This adds 288 used bytes and six
manager blocks, giving 125 blocks/102560 used bytes. Pool stride is 16/count
eight/span 128, bitmap word one, with slot zero an occupied sentinel and no
queued job. Mutex UID 0x2007 has kind two/name 0x08A703B8/attributes 0x300,
with unlocked guest work-area fields and matching host registry checked.
All earlier used heap payloads remain byte-identical; manager mode is restored.

The initializer returns, the actual getter returns its published pointer and
Background calls untranslated processor 0x08931CD8. Stop: PC 0x08931CD8,
RA 0x08932B3C, SP 0x09FD5EB0, UID 0x101. Tests check the remaining entry frame,
callee-saved/GP/frame registers, FCR31 and all FPR/vector bits/controls. No full
byte comparison of Background's residual stack frames is claimed. All nine
blocked full stacks/contexts, exact deadlines/order and Disc wait mask remain
checked, along with twelve switches, empty ready queue and pending media at
zero virtual time. No processor instruction or Background sleep has run.

The first build failed because the new diagnostic used a nonexistent vector
bit-access method. Corrected it to compare bit-cast lane values using the
existing context representation. The corrected targeted native execution
passes: local/reports/background-start-check.log. Detailed scope and untested
reuse/failure/processing branches: background-start-review.md.

Next: inspect the complete processor and queue operations before translating
its actual path. No mounted/readable disc0:, activation completion, guest asset
read, audio, rendering, title screen, gameplay, saves, interpreter/JIT or
publishing.

Build-BackgroundStartProbe.ps1 passes the complete preceding regression chain
and the new exact processor-entry checkpoint, including host/guest mutex
registration. Evidence: local/reports/background-start-probe.log.
Review/whitespace checks pass; game files and generated bodies remain outside
Git. Nothing is published.

## 2026-11-14 — empty Background queue reaches last-runnable-thread sleep refusal

Inspected processor 0x08931CD8/0x70 bytes, cleanup 0x08A28848/0xC8,
value lookup 0x08A2D350/0x2C and node lookup 0x08A2D2FC/0x54. Added a separate
178-routine --background-idle corpus, retaining the prior exact entry stop.
Actual game code locks its existing mutex, traverses the empty sentinel list,
returns from cleanup, requests index zero, gets a real zero job result and
releases the mutex. It skips the indirect job call and enters the sleep wrapper.
No host queue result, new HLE success or synthetic event is supplied.

The wrapper obtains UID 0x101, finds row 0x08ACA4B0 and sets byte 0x08ACA4CC
from zero to one. SleepThreadCB stops with Unsupported wait scheduling
state/idle/interrupts: PC 0x08A2F820, RA 0x089327C8, SP 0x09FD5E90. Tests
require wait switching enabled, valid switch prerequisites/interrupt state,
and no best-ready thread. This isolates missing last-runnable-thread parking.
Background has NOT slept: no handoff is staged, it remains running, stored
initial context is unchanged and live v0 still contains GetThreadId's 0x101.
Its earlier guest flag store is visible; this is a halted incomplete boundary.

Live entry/processor/sleep frames, callee/vector state and UID/row arguments,
queue/pool/mutex invariants, all pre-Background heap payloads, nine blocked full
stacks/contexts, exact deadlines/order, Disc wait mask and twelve switches
remain checked. Heap stays 125 blocks/102560 used bytes. Virtual time is zero;
no timer, activation, queued notification or guest file operation completes.
Targeted native execution passes: local/reports/background-idle-check.log.
Detailed scope and untested populated/free/job branches: background-idle-review.md.

Next: implement and independently test last-thread parking and real pending
virtual-event advancement after native frames unwind, without advancing time
on unknown-code failures or faking media completion. Current timer-test support
is not an automatic idle engine. No mounted/readable disc0:, activation
completion, guest asset read, audio, rendering, title screen, gameplay, saves,
interpreter/JIT or publishing.

Build-BackgroundIdleProbe.ps1 passes the complete preceding regression chain
and the exact unsupported idle boundary, including the explicit valid-switch/
no-best-ready checks. Evidence: local/reports/background-idle-probe.log.
Review/whitespace checks pass; game files and generated bodies remain outside
Git. Nothing is published.

## 2026-11-14 — last-thread sleep expires first timer and resumes real SoundMain code

Added opt-in idle sleep staging and resume_idle_at_next_timer to the project's
PSP thread model. SleepThreadCB stores the real successful continuation but
leaves thread states/time unchanged until native frames unwind. The explicit
commit validates all state, parks the parent, expires the earliest timer group
and selects priority/FIFO order. Later high-priority timers do not expire early.
A supplied external-event horizon refuses crossings and ties. Unknown stops,
callbacks, invalid contexts/timers/PCs, missing timers and disabled interrupts
refuse before committing. Earlier modes keep the feature disabled.

Added independent tests for native unwinding, full CPU/NaN preservation,
earliest and simultaneous expiry, priority/FIFO, opt-in/external horizon and
refusal/duplicate-commit cases. The first test build rejected a capturing
lambda where the runtime requires a function pointer; corrected the synthetic
test function to use a noncapturing callback. The corrected tests pass.
An investigative native run then exposed the exact SoundMain state-two stop;
the final probe asserts it rather than treating inspection as success.

--idle-resume uses the same 178-routine corpus. After validating the old
Background refusal, it enables the service and retries only the refused sleep
import. Queue code and its flag store are not rerun. After unwinding, it commits
Background's sleep and expires SoundMain's existing 210-us timer, before the
4000-us UMD horizon. The thirteenth switch (eleventh blocking switch) restores
SoundMain's exact saved CPU at 0x0892D978. Actual recompiled code returns from
the delay/processor and dispatches state two, stopping before untranslated
0x0892C46C: RA 0x0892D910, SP 0x09FC3EA0, real sound object argument/state two.

Nine blocked full stacks/contexts remain, with Background replacing SoundMain.
Vblank deadlines 16684/order, Disc wait 0x20, sleepers, UMD activation and queued
notification remain checked. One delay/no vblank expires, virtual_us becomes
210 and timer serial stays four. Every used heap payload is unchanged across
the resumed Sound execution; manager accounting stays 125 blocks/102560 bytes.
Focused native execution passes: local/reports/idle-resume-check.log.
Details and limitations: idle-resume-review.md.

This is bounded PSP scheduling/time emulation, not a general idle event loop.
Last-thread delay/vblank, later media/event delivery and CPU-cycle timing remain
incomplete. Next: inspect state-two routine 0x0892C46C and its actual helpers.
No new game body, interpreter/JIT, mounted/readable disc0:, activation
completion, guest asset read, audio, rendering, title screen, gameplay, saves or
publishing.

Build-IdleResumeProbe.ps1 passes the complete preceding regression chain,
independent idle-scheduler tests and the exact resumed state-two-entry stop.
Evidence: local/reports/idle-resume-probe.log. Review/whitespace checks pass.
Game files and generated bodies remain outside Git; nothing is published.

## 2026-11-14 — SoundMain state two polls real pending requests; next timed wait refuses

Inspected state-two body 0x0892C46C/0x80 bytes and completion predicate
0x0891D690/0x7C. The device getter was already translated. Added a separate
180-routine --sound-state2 corpus retaining the earlier exact entry checkpoint.
No new HLE or service behavior is added.

Actual game code checks slots zero/one/two through the real table at 0x08A70084
and device synchronization path. Slot words remain 0xFFFFFFFF/state one, so
all three predicates return false. Three real semaphore acquire/release pairs
bring totals from four to seven each; count ends one with no waiters/blocks/
wakes. Device counter remains three. No request is serviced or marked complete.

The actual aggregate false result keeps SoundMain state two. Its state/helper
frames return and the processor calls DelayThreadCB(100), stopping at
Unsupported timed wait callback/short-delay/idle state: PC 0x08A2F7F8,
RA 0x0892D978, SP 0x09FC3EA0, UID 0x106. Tests isolate the empty ready queue:
interrupt/switch prerequisites are valid, callbacks absent, and last-thread
sleep enabled. That earlier support does not implement last-thread timed wait.
The new delay has NOT committed: original delay count one, no new deadline or
staged handoff, unchanged stored SoundMain context, time still 210.

Nine blocked full stacks/contexts, exact vblank deadlines/order, Disc wait mask,
pending UMD activation/notification, thirteenth switch and single delay expiry
remain checked. Every used heap payload is unchanged across polling; accounting
stays 125 blocks/102560 used bytes. The remaining processor return word is
checked; no full residual SoundMain stack comparison is claimed. Targeted
native execution passes: local/reports/sound-state2-check.log. Scope and
untested complete/invalid-index/state-three paths: sound-state2-review.md.

Next: independently test/add last-runnable timed-wait scheduling with real
pending deadlines and the external-event horizon. No invented completion,
second delay success, mounted/readable disc0:, activation completion, guest
asset read, audio, rendering, title screen, gameplay, saves, interpreter/JIT or
publishing.

Review strengthened the checkpoint with the unchanged original delay count,
callee/GP/frame registers and FCR31/FPR/vector bit/control preservation.
Build-SoundState2Probe.ps1 passes the complete preceding regression chain and
the exact refused timed-wait checkpoint, including those checks. Evidence:
local/reports/sound-state2-probe.log. Review/whitespace checks pass. Game files
and generated bodies remain outside Git; nothing is published.

## 2026-11-14 — timed idle self-resumes reach the earlier UMD-event horizon

Added separately opt-in last-runnable DelayThreadCB staging. It saves the real
continuation, deadline and prospective order but commits no timer/counter/time
inside the native frame. The idle commit now includes this staged timer when
choosing the earliest expiry, supporting same-thread resume or an earlier
other-thread wake. Priority/FIFO ties and external-event horizon refusals remain
strict. A self resume does not inflate guest-thread handoff counts.

Independent tests pass for deferred unwinding, full CPU/NaN preservation,
self/earlier-other resume, equal expiry priority/FIFO, opt-in/short waits,
overflow, horizons/ties, invalid stop/IRQ/callback/order/deadline/context and
duplicate commit. Existing sleep-idle, virtual delay and vblank tests also pass.
No game body is added: the new --idle-delay mode uses the same 180-routine corpus.

After validating the old state-two/refused delay, the probe enables timed idle
and retries only that import. It commits eighteen more sound delays at 420,
630, ... 3990 us. Each expiry resumes actual recompiled code, which polls the
three still-pending device requests and requests its next delay. SoundMain
remains state two. The full restored CPU and full SoundMain stack stay equal
across iterations, all nine blocked stacks/contexts/deadlines remain intact,
and every used heap payload is unchanged (125 blocks/102560 used bytes).

At 3990 the next staged sound deadline is 4200 but the UMD activation record is
4000. The API correctly refuses to skip that earlier external event. Time does
NOT advance to either boundary; SoundMain remains logically running with an
Idle delay pending stop, no installed next deadline, pending media and queued
notification. No request, drive state or activation completion is fabricated.

Totals: nineteen committed/expired sound delays, timer serial 22, nineteen
idle resumes including Background's first sleep, thirteen actual guest-thread
handoffs/eleven blocking. Nineteen real three-request polling iterations bring
semaphore totals to 61 acquires/signals including four startup pairs; count ends
one with no waiters/blocks/wakes. Focused native execution passes:
local/reports/idle-delay-check.log. Detailed scope: idle-delay-review.md.

Next: implement/test the pending UMD activation event at 4000 while a timed
wait is staged, preserving real callback/drive-wait semantics. This remains
bounded diagnostic timing without CPU-cycle accounting/general event engine.
No mounted/readable disc0:, activation completion, guest asset read, audio,
rendering, title screen, gameplay, saves, interpreter/JIT or publishing.

Review added explicit interrupt/callback/staged-state prerequisites at each
commit and timer-order overflow refusal coverage. Build-IdleDelayProbe.ps1
passes the complete preceding regression chain, independent timed-idle tests
and the exact 3990/4000/4200 event-order boundary. Evidence:
local/reports/idle-delay-probe.log. Review/whitespace checks pass. Game files
and generated bodies remain outside Git; nothing is published.

## 2026-11-14 — backed UMD activation event wakes real Disc continuation

Rechecked PPSSPP's mode-one activation/state-change/wait code and status bits.
The existing 4000-us profile wakes matching waits at completion; the earlier
request, not the event, queues the callback notification. No reference code
was copied or linked. Added an observed single non-CB readable-wait event commit
that parks SoundMain's staged 4200 timer, advances to 4000 and wakes Disc.
Other/equal thread events, invalid states and missing backing refuse.

Added bounded reads from the same held/full-hash-verified ISO and a restricted
read-only ISO9660 lookup/read backend. Native completion requires real lookup
and reads of PSP_GAME/PARAM.SFO and UMD_DATA.BIN, verifying parameter magic and
the reviewed USA identifier. Independent synthetic tests cover traversal, endian,
extent, record/layout/root and range refusal. This supplies actual filesystem-
backed readiness, not guest IO handles or a mounted guest disc0: namespace.

Service tests verify event order, full CPU preservation, non-CB notification
preservation, duplicate/refusal/backend-error paths and no timer expiry at the
activation event. Existing timed/sleep-idle tests pass too. The first native
inspection exposed a missing forwarding argument and only reached the old
3990 checkpoint. Corrected that wiring and added an independent top-level final
checkpoint assertion. A later investigative run located the real next import;
its final probe asserts that exact stop instead of accepting inspection output.

--umd-event uses the same 180-routine corpus. After real backing checks, the
fourteenth guest-thread handoff (twelfth blocking) selects Disc at 4000. Sound
waits until 4200/order 23; delays committed 20, expired 19, idle resumes 20.
Disc's exact saved CPU at 0x08902260 is restored. Its real next call stops at
missing sceUmdUser::0x87533940: PC 0x08A2F508, RA 0x08902268, SP 0x09FCB6A0.
The reference identifies this as sceUmdReplaceProhibit, not GetDriveStat. No
return value for that missing import is supplied.

Activation is true and its deadline cleared; callback 0x3003 remains queued
count one/argument 0x32, untranslated/unexecuted, and game UMD status globals
remain zero. Nine other blocked full stacks/contexts remain, with SoundMain
replacing Disc. Vblank deadlines/order and sleepers, every used heap payload
and previous mutex/semaphore registries remain checked. Accounting stays
125 blocks/102560 bytes. Focused native execution passes:
local/reports/umd-event-check.log. Sources and limits: umd-event-review.md.

Next: inspect replacement-prohibit and the subsequent actual Disc calls.
General UMD lifecycle, guest filesystem services, callback delivery and later
idle/vblank integration remain incomplete. No guest asset read, audio,
rendering, title screen, gameplay, saves, interpreter/JIT or publishing.

Review strengthened root-record, owner/earlier-deadline/wait-return refusal,
full resumed Disc CPU/stack and untouched game-status/callback checks. Backend
errors retain their original stop reason. Build-UmdEventProbe.ps1 passes the
complete preceding regression chain, independent ISO/event tests and the new
exact import checkpoint. Evidence: local/reports/umd-event-probe.log.
Review/whitespace checks pass; game files and generated bodies stay outside
Git. Nothing is published.

## 2026-11-14 — replacement prohibition and real Disc object allocation

Rechecked the reference replacement-prohibit behavior/NID: it clears the explicit
permission flag and returns zero idempotently. Added a project-owned initially
prohibited policy with call/transition tracking and independent tests for both
policy states, repeat calls, full CPU/NaN and memory preservation and refusal
at diagnostic capacity. No permit/eject/swap service or host UI is implemented;
no reference source was copied or linked.

Added inspected readiness getter 0x089021D4/0x2C bytes and object initializer
0x088FBEE0/0x98 in a separate 182-routine --umd-prohibit corpus. After the real
service call, the getter reads unchanged zero callback flags and returns false.
UMD initialization returns; the Disc entry's actual next call nevertheless
enters cold object initialization. Allocator code requests 0x108 bytes and
gets one aligned 272-byte payload, restoring manager mode and releasing its
lock, before calling untranslated constructor 0x088FBCDC.

Exact stop: PC 0x088FBCDC, RA 0x088FBF54, SP 0x09FCB690, UID 0x103; actual
allocation argument/s0 and initializer/outer-frame saved values are checked.
The constructor has not executed, publishing global 0x08AC96F0 stays zero and
no object fields are invented. Accounting increases to 126 blocks/102832 used
bytes. All older used payloads remain byte-identical; manager lists/mode remain
valid. Callee/GP/frame registers, FCR31 and all FPR/vector bits/controls are
checked; no full residual Disc-stack comparison is claimed here.

Nine other blocked full stacks/contexts and exact deadlines/order remain intact,
SoundMain still waits to 4200, time stays 4000, no new handoff/expiry occurs,
activation stays complete and callback 0x3003 remains queued/unexecuted. Game UMD
status flags stay zero. Focused native execution passes:
local/reports/umd-prohibit-check.log. Sources/limits: umd-prohibit-review.md.
The initial edit pass missed a forwarding argument; corrected it before the
focused build, with the top-level mode checkpoint also requiring the new stop.

Next: inspect constructor 0x088FBCDC and its actual helper/service requirements.
Readiness nonzero branch, initializer reuse/allocation failure and construction
remain untested. No interpreter/JIT, guest file IO/asset read, audio, rendering,
title screen, gameplay, saves or publishing.

Review added explicit blocked-state/deadline/order and stored Disc-context
preservation checks. Build-UmdProhibitProbe.ps1 passes the complete preceding
regression chain, independent policy tests and the exact untranslated-constructor
checkpoint. Evidence: local/reports/umd-prohibit-probe.log. Review/whitespace
checks pass; game files and generated bodies remain outside Git. Nothing is
published.

## 2026-11-14 — Disc constructor initializes mutex/record before aligned allocation

Inspected the complete 0x204-byte constructor at 0x088FBCDC through the delay
slot at 0x088FBEDC. Verified its manager/mutex and record base/link helpers were
already translated. Added only the constructor to a separate 183-routine
--disc-ctor corpus, preserving the earlier exact constructor-entry stop.
No new HLE or substitute allocator is added.

Actual game code initializes the root prefix/vtable 0x08AF1FDC, inspected flag
bytes/words and kind-two mutex at root+68. The mutex is a distinct 64-byte
payload, UID 0x2008/name 0x08A6A844/attributes 0x300, unlocked with matching
host registry and exact counts. It next allocates a separate 64-byte first
record, runs existing base initialization with null parent, increments the
serial counter once and sets vtable 0x08AF3360/record+44 zero. Older shared-root
links and every earlier used heap payload remain unchanged.

The real next call is untranslated aligned allocator 0x08930D4C with size
0x30000 (192 KiB), mode one and the actual record argument. Initial inspection
shows 64-byte alignment logic; its complete contract remains the next review.
Exact stop: PC 0x08930D4C, RA 0x088FBE68, SP 0x09FCB660, UID 0x103. Active
arguments, local temporaries, constructor/outer frame saves, callee/FPR/vector
state and actual allocation graph are checked. No first buffer is allocated,
no pointer/contents are invented, and root global 0x08AC96F0 remains zero.

Mutex and record add 128 used bytes/two blocks beyond the previous allocation
checkpoint: 128 blocks/102960 used bytes total. Complete manager lists/mode,
nine other blocked full stacks/contexts and exact deadlines/order, stored Disc
context, old payloads, activation and pending callback stay checked at time
4000. SoundMain remains delayed to 4200; no new switch or expiry. The constructor
has not returned or published a usable object. Focused native execution passes:
local/reports/disc-ctor-check.log. Scope and untested branches: disc-ctor-review.md.

Next: inspect/test the full aligned-buffer allocation helper. Later record
publishing, second record/buffers, flags/helper calls and constructor return
remain unexecuted; allocation-failure branches remain untested. No interpreter/
JIT, guest file IO/asset read, audio, rendering, title screen, gameplay, saves or
publishing.

Build-DiscCtorProbe.ps1 passes the complete preceding regression chain and the
exact missing aligned-buffer allocator checkpoint, including new mutex host/
guest registration and mode-specific final-stop checks. Evidence:
local/reports/disc-ctor-probe.log. Review/whitespace checks pass. Game files and
generated bodies remain outside Git; nothing is published.

### Actual aligned Disc buffers — 2026-11-15

Added one fully inspected 0xB4-byte allocator at 0x08930D4C to a separate
184-routine corpus. It uses the already translated manager helpers and returns
two actual 64-byte-aligned buffers for the constructor's 192 KiB requests.
The constructor initializes both detached records and stores their pointers
at root+56/+60. Marker recovery, distinct exact-size allocations, capacity,
serials, record fields, constructor locals/saved frames and complete manager
accounting pass: 131 blocks, 496368 used bytes. Every older used payload and
nine paused full contexts/stacks/deadlines remain intact at time 4000.

Focused native test passed: local/reports/disc-buffer-check.log. A first-build
C++ auto-deduction error was corrected before testing. Exact remaining stop:
0x088FBBE8, RA 0x088FBEAC, SP 0x09FCB660. The constructor has not returned;
08AC96F0 remains zero, no object readiness or file IO result is supplied.
No interpreter/JIT, audio, rendering, title screen, gameplay or saves.

Full inspection of the next helper confirms its zero second argument takes a
path storing root+248 zero, then returns; other error-value branches can call
unimplemented device control. Next: translate the complete helper, check the
actual constructor unwind/publication and identify the following real stop.
Allocation-failure/overflow, other sizes/modes and buffer release remain untested.
Review: docs/disc-buffer-review.md. Game/generated files stay outside Git.
The full Build-DiscBufferProbe.ps1 chain completed all preceding and new
execution assertions: local/reports/disc-buffer-probe.log. The ad hoc outer
launcher mistakenly required LASTEXITCODE zero, although the native probe's
expected incomplete-milestone status is 10. That guard reported a false failure
after the build script and all assertions had completed. The build script
already accepts 10 explicitly. A focused repeat with the corrected outer guard
confirms the expected native status: local/reports/disc-buffer-exit-check.log.
Review/whitespace checks pass; no game files or generated bodies are tracked.
### Disc constructor finishes and publishes its object — 2026-11-15

Added the complete inspected helper 0x088FBBE8 (size 0xF4) in a separate
185-routine --disc-finish corpus. Its actual zero-argument path writes root+248
zero without device control. The constructor then initializes its final flags,
returns, and the initializer publishes the actual root at 08AC96F0. Both frames
unwind; return value, restored callee registers/stack and Disc's saved return
word match the inspected instructions. Final fields, existing two records and
192 KiB buffers, alignment markers, mutex host/guest identity and complete
manager partition pass. Heap stays 131 blocks/496368 used bytes; all earlier
used payloads and nine paused full contexts/stacks/deadlines stay intact.

Focused native test passes: local/reports/disc-finish-check.log. Exact next
missing call: 0x088FC08C, RA 0x08932C14, SP 0x09FCB6B0, UID 0x103. Time remains
4000; SoundMain deadline 4200/order 23 and pending UMD callback remain intact.
No new PSP service, fake constructor return, readiness result or asset data.
Other helper inputs can reach missing device control and remain untested.

Initial inspection of 0x088FC08C shows a nonzero-global existence test, and
0x088FC0A8 returns that global. Next: translate those complete small routines,
inspect the actual vtable processing target and advance to the next real stop.
Constructed/published does not establish media readiness, file IO or usability.
There is still no interpreter/JIT, guest asset IO, audio, rendering, title
screen, gameplay or saves. Scope: docs/disc-finish-review.md. Nothing published.
The complete Build-DiscFinishProbe.ps1 regression chain passed, including the
old 183/184-routine stops and new constructor publication/return assertions.
Evidence: local/reports/disc-finish-probe.log. The outer launcher checks script
success rather than mistaking native milestone exit 10 for failure. No build
or execution failure occurred in this step. Full body/table inspection also
identified the future virtual target 088FD5AC, size 0x440, and both tables'
aligned in-body targets; it has not been seeded or executed. Review and
whitespace checks pass. Game files/generated bodies remain excluded from Git.
### Disc virtual processing reaches callback-enabled sleep — 2026-11-15

Added complete inspected existence/accessor routines and processor 088FD5AC
(size 0x440) in a separate 188-routine --disc-process corpus. Both jump tables
have aligned in-body targets; the tested empty-state path does not exercise
their nonempty/file-operation cases. Actual game code follows the root's
vtable descriptor, locks/unlocks its mutex and enters the worker sleep wrapper.
The wrapper marks Disc's row 08ACA2D0 sleeping-request byte, then calls
SleepThreadCB (82826F70), not an ordinary sleep.

First native execution stopped at the existing service's explicit missing
callback delivery guard, instead of the expected idle-sleep checkpoint. The
pending UMD callback was not discarded and no service behavior was changed.
Further diagnostics corrected s4's expected live value to one: instruction
088FD7B8 sets it in a branch delay slot. Failed diagnostic expectations are
recorded here; the final exact-state test passes after tracing the actual code.
Evidence: local/reports/disc-process-check.log.

Exact stop: SleepThreadCB callback delivery unimplemented, PC 08A2F820,
RA 089327C8, SP 09FCB680, UID 103. No wait enrollment or timer progression.
Wrapper/processing/entry saved frames and live registers, row flag, final
object graph/real buffers, unlocked mutex, complete heap partition and old
payload preservation pass. Heap is still 131 blocks/496368 used bytes.
Nine other blocked full contexts/stacks/deadlines, stored Disc context,
activation and callback count one/argument 32 stay intact at time 4000.
Scheduler resume from this unsupported stop is refused without advancing.

PSPSDK documents the CB sleep variant as servicing callbacks:
https://pspdev.github.io/pspsdk/group__ThreadMan.html . The imported NID and
existing service guard were inspected locally. Next: translate/check the real
UMD callback 08902140 and integrate tested SleepThreadCB delivery/return/wait
semantics. Its body has been inspected through return delay 089021D0, size 0x94,
but is not seeded or executed. No host-written game readiness flags or fake
callback success. Scope: docs/disc-process-review.md. No interpreter/JIT,
guest asset IO, audio, rendering, title screen, gameplay, saves or publishing.
The complete Build-DiscProcessProbe.ps1 regression chain passes, including
all earlier exact stops and the new unsupported SleepThreadCB checkpoint.
Evidence: local/reports/disc-process-probe.log. No host callback or wait service
was changed; native exit 10 is accepted only after all state assertions pass.
The prior diagnostic failures were incorrect expectations, corrected from the
import binding and branch-delay instructions, not hidden by fake functionality.
PSPSDK and PPSSPP thread reference inspection confirm callback-enabled sleep
and the need to preserve sleep/wake-credit semantics after callback return.
No reference code was copied/linked. Review, whitespace and tracked-game-file
audits pass. Nothing published; game files/generated bodies remain excluded.
### Real UMD callback delivery, continued sleep and next timer — 2026-11-15

Added complete leaf callback 08902140/0x94 in a separate 189-routine
--umd-callback-sleep corpus. Its recompiled instructions consume the queued
owner-103 notification (count one, argument 32, common zero), write game
97B4=32 and bytes 97B8/97B9=1, then return zero. The host does not set game
readiness flags. The existing callback dispatcher restores the full CPU;
callback registration/ownership survive and its delivered notification clears.

New CallbackSleepContinuation arms only at the unwound running-owner CB sleep
stop, without wake credits or a ready competitor. It checks full CPU/identity,
time and no pending callback before retrying the actual import wrapper.
The existing service stages sleep at time 4000 without returning game code.
The scheduler then parks Disc and expires SoundMain at 4200: handoff 15,
blocking switch 13, expired delay 20. Actual SoundMain polling reaches its next
4410/order-24 delay, still staged with timer serial 23 and 64 semaphore pairs.
No request completion or asset IO is supplied.

Focused native and continuation tests passed on their first runs. Native
record: local/reports/umd-callback-sleep-check.log. Full stacks for all ten
threads, prior heap payloads, complete manager partition (131 blocks/496368
used bytes), restored owner context, other paused contexts/deadlines, callback
ownership and wake credits remain checked. Native final PC 0892D978,
SP 09FC3EA0, UID 106, stop Idle delay pending at virtual time 4200.

Synthetic continuation tests execute a fixture callback through the actual
dispatcher and sleep handler. They cover wait staging/one-shot behavior and
ten read-only refusal cases, wrong import and wake-credit arming. An additional
unexpected-reentry failure case is included in the full regression script.
No game code is replaced by a fixture. PSPSDK/PPSSPP references were reviewed
for callback-enabled sleep and wake-credit semantics; no code copied/linked.

This is a bounded explicit continuation after native unwind, not a general
asynchronous CB-wait engine. Nested/elapsed callbacks, already-sleeping owners,
nonzero callback-return deletion and this continuation's wake-credit/ready-
competitor cases remain unsupported. Existing service failures stay explicit.
Next: real SoundMain timers toward the first vblank at 16684, then inspect the
selected DevModule continuation. No interpreter/JIT, guest asset IO, output
audio, rendering, title screen, gameplay, saves or publishing. Scope:
docs/umd-callback-sleep-review.md. Private game/generated files stay excluded.
Extended the same checked native path through 59 additional real SoundMain
polls (4410 through 16590), then the scheduler's first vblank expiry at 16684.
All three due vblank waits expire; DevModule UID 102 is selected at PC 08932CFC
with its exact saved CPU, and user_main 100/MyThread-Main 109 are ready in
order. SoundMain remains delayed to 16800/order 83; Disc remains asleep.
Final counters: 16 handoffs/14 blocking switches, 79 expired delays/three
vblank expiries, timer serial 83 and 241 matched semaphore pairs. All ten
stacks, stored contexts (with the checked new Disc continuation), old heap
payloads and callback effects remain intact. Focused extension passed on its
first run: local/reports/umd-callback-vblank-check.log.

Final stop is an explicit diagnostic boundary: First vblank selected;
DevModule continuation not executed. It is a timer/scheduling milestone,
not a rendered frame or title screen. Next: execute the selected DevModule
continuation after inspection. Its branch at 08932CFC loops to 08932CE4 and
calls 0891D510 then 0891D784 before another vblank wait; queued device-request
handling must be tested from the actual state, never marked complete by host.
The complete Build-UmdCallbackSleepProbe.ps1 regression chain passed, including
all previous stops, expanded continuation/refusal tests and the final first-
vblank checkpoint: local/reports/umd-callback-sleep-probe.log. The unexpected
wait-reentry failure test also passes while preserving its explicit failure.
No compilation or native execution failure occurred in this step. Final code
review/whitespace and tracked-game-file audits pass. The checkpoint is selected
DevModule code before execution, never a claim of rendered title-screen output.
No interpreter/JIT or publishing; game/generated artifacts remain ignored.
### DevModule first request reaches real audio-module requirement — 2026-11-15

Resumed DevModule at the checked first-vblank boundary while nested service
owners remain alive. The 189-routine baseline reaches missing mapper 0891D32C
with request index zero; focused exact-state test passes. Added the complete
inspected 0x2C mapper in a 190-routine corpus. Actual game code maps index zero
to AVCODEC module 300, then stops at missing sceUtility::2A2B3DE0,
sceUtilityLoadModule: PC 08A2F420, RA 0891D848, SP 09FD3580, UID 102.
Focused record: local/reports/dev-resume-check.log; baseline:
local/reports/dev-before-map-check.log. Both native checks passed first run.

The semaphore stays held: guest nesting word one, host count zero with 242
acquires/241 signals and no waiters or wakes. Three requests remain state one,
all handles FFFFFFFF and counter three. No fake module-loaded/already-loaded
return, forced completion or cleanup unlock. All earlier heap payloads remain
byte-identical except the exact expected four-byte nesting-word change; the
expected snapshot is adjusted, not game memory. Heap partition remains 131
blocks/496368 used bytes. Nine other full stacks, all stored contexts, active
processor saved frames/registers, FPR/vector controls, UMD callback effects and
all scheduling state stay checked at time 16684. No timer or handoff passes
the unimplemented service. Review: docs/dev-resume-review.md.

The loader is a substantive service/backend gap. Inspected the pinned core
and VCS host profile's actual audio implementation and embedded behavior tests.
The linked core/FFIV host has no loader or audio backend. VCS has 21 matching
SAS bindings out of FFIV's 27 imports, and five matching ATRAC bindings out of
ten. A reproducible static audit verifies the pin/unmodified profile and writes
local/reports/framework-audio-coverage.json. Binding coverage is not behavior
proof; embedded VCS audio tests were inspected, not executed in this audit.
Its ATRAC source lookup depends on host files, with an unavailable-source path
that can report zero samples as successful EOF. Unchanged reuse is unsuitable
for FFIV's current guest-data/ISO path. Actual decoder code uses libavformat/
libavcodec despite an older subprocess comment. No profile code copied/linked.
Assessment and next backend/module contract: docs/audio-backend-assessment.md.

Further static inspection of 0891D864..0891D880 shows that a zero load result
leaves state one pending and the already-loaded code 80111102 changes it to
three. Duplicate-load bookkeeping must be tested; an always-zero stub would
leave requests pending indefinitely. These post-import branches are not yet
executed. PSPSDK confirms IDs 300/301/302 are AVCODEC/SASCORE/ATRAC3PLUS.
Next: isolate and test actual audio capability/state support, integrate the
loader's stateful contract, and then retry the real requests. No interpreter/
JIT, guest asset IO, audio output, rendering, title screen, gameplay, saves or
publishing. Game dumps, generated bodies and private reports remain excluded.
Further local toolchain inventory compiled/linked the supplied FFmpeg import
libraries with the existing portable GCC and loaded the DLLs successfully.
Runtime reports FFmpeg 7.1, LGPL 2.1-or-later; ATRAC3+ decoder/context is
available, ATRAC3 decoder is absent. First probe stopped on the missing ATRAC3
requirement; the inventory was extended to report both capabilities with native
status two explicitly meaning partial coverage, not decoder success. No sample
was decoded and FFIV's actual stream format is still unidentified. Evidence:
local/reports/audio-codec-toolchain-check.log. No dependency install, DLL copy,
FFIV audio link or game-service binding was made. This removes an installation
uncertainty for the available subset and leaves the integration/API gaps clear.
The complete Build-DevResumeProbe.ps1 regression chain passes, including old
checkpoints, the pre-mapper 189-routine resume and new 190-routine utility-load
stop: local/reports/dev-resume-probe.log. Native code-generation/compilation/
execution had no failure in this step. The separate codec inventory explicitly
reports partial coverage (ATRAC3 absent), as recorded above; that is not turned
into game module availability. Source audit, whitespace and tracked-game-file
checks pass. No assets/binaries/profile code are staged or published.
### Module contract and real memory-only ATRAC3+ foundation — 2026-11-15

Added UtilityModuleServices with provider-gated loaded state, duplicate-load
80111102 semantics, ATRAC dependency checks, bounded attempts and explicit
unsupported/failed initialization stops. Shared handler state owns provider
lifetime. Synthetic provider tests cover positive state transitions, repeats,
dependency, failure/exception/retry, limits and lifetime; success changes only
v0 and refusal preserves full CPU/RAM. No fixture provider is installed in
the game. The new native profile binds the loader at the exact old stop and
refuses missing AVCODEC while preserving full CPU and main RAM. No module is
reported loaded, no request completed and no semaphore unlocked. PC remains
08A2F420/time16684 with the same three pending requests. Focused native test
passes: local/reports/module-contract-check.log. Corpus stays at 190 routines.

Implemented a separate bounded complete-RIFF MemoryAtracDecoder using custom
memory IO with the present libavformat/libavcodec. It accepts checked guest
ranges or owned memory, never a host media path, and produces real finite
interleaved float PCM. Bad container/codec/packet/decode/work limits stop
explicitly; EOF requires successfully drained decoded frames. Error paths
close old state and valid reopen works. PSP streaming/IDs/output buffer ABI,
trimming/loop/seek semantics and SAS mixing remain unimplemented; this is
backend foundation, not a PSP module provider or playback system.

Extracted only the user's private disc-menu SND0.AT3 into ignored local/
codec-fixtures. It is ATRAC3+; formats inside game archives remain unknown.
Real decode produced 872 frames, 3571712 stereo scalar samples, 3570941
nonzero by the test threshold, deterministic PCM hash 4e0fd3c6f092250a.
Tests check source preservation, owned-buffer lifetime, deterministic reopen,
explicit EOF and malformed/truncated/guest-range/corrupt-packet rejection.
The expected corrupt-packet decoder error is not a game failure. Focused
memory decode tests passed first run: local/reports/memory-atrac-check.log.
No sample or PCM is embedded or staged. Actual game audio remains absent.

Next: stateful SAS adaptation and the required PSP decoder/audio ABI, then
register genuine providers and retry module loads. Standalone decoding alone
does not make an AVCODEC module available. Scope: docs/module-contract-review.md.
The code retains native AOT game execution and modeled PSP services, with no
interpreter/JIT fallback. No title screen/rendering/gameplay/saves/publishing.
The complete Build-ModuleContractProbe.ps1 regression chain passes, including
old 190-routine stops, private memory decode/rejection tests, expanded provider
failure tests (standard and unknown exceptions), lifetime checks and native
full CPU/RAM-preserving capability refusal. Evidence:
local/reports/module-contract-probe.log. The corrupted-packet decoder rejection
is expected and tagged in the test. No build or unexpected native failure
occurred. Native code still stops at unavailable AVCODEC; no fake provider was
installed. Source review/whitespace and tracked game/audio asset audits pass.
The private SND0, generated code and executables remain ignored. Nothing is
published; the title-screen milestone is not reached.
### Stateful SAS PCM mixing stage — 2026-11-15

Added an original isolated SasPcmMixer backend for up to 32 signed mono PCM
voices at unity pitch, with explicit per-voice/per-frame Q30 envelope input,
signed dry/send gains, source loop/pause/end/restart state, stereo input mixing,
raw four-plane buses and 64-bit saturation. It registers no PSP SAS API or
module provider. The VCS fallback envelope ramps and unverified effects were
not copied or treated as PSP behavior; missing envelope/effect processing stays
explicit. Unsupported nonzero wet sends in stereo-dry mode are refused.

All ranges/layout/gains/envelopes are checked before staged voice rendering and
output commit. Tests cover exact signed two-voice values, source/end/canaries,
loop/pause/resume/restart, 32-voice clipping, zero/variable envelope gains,
raw dry/send bus order, input mixing, per-instance isolation and split-grain
invariance with two changing voice-major envelopes. Eleven failures preserve
all RAM and cursor/status state, including a late invalid envelope, late-voice
aliased overlap and late wet send. Bad controls and active replacement preserve
prior configuration; subsequent valid render confirms no partial gain update.
Both initial and strengthened runs passed; -Wall -Wextra has no warnings.
Evidence: local/reports/sas-pcm-check.log.

Reran the unchanged native module-contract executable:
local/reports/sas-pcm-native-baseline.log. AVCODEC is still unavailable, with
full CPU/RAM preserved and all three requests pending; no game PC advancement
or module availability is claimed. Core/game code and corpus (190 routines)
are unchanged, so old corpora were not rebuilt again for this isolated unlinked
backend addition. Future Build-ModuleContractProbe.ps1 reproductions now call
the new mixer tests. Scope: docs/sas-pcm-review.md.

Next: real envelope/VAG behavior and the required PSP SAS control/render ABI,
then genuine provider registration. Pitch resampling, ADSR/key-on/key-off,
noise, wet effects and playback remain unsupported. No interpreter/JIT,
in-game audio, rendered frame, title screen, gameplay, saves or publishing.
### Bounded VAG decoding and transactional mixer integration — 2026-11-15

Added an original bounded raw mono VAG source and connected it to the staged
PCM mixer. Inspected VCS, PPSSPP and PSP autotest references; copied no
implementation. Five conventional predictors, shifts 0–15, signed rounding,
saturation, flags 0/3/6/7, loop-start/default-loop/history and genuine EOF are
supported. Other headers fail explicitly. No PSP SAS service/provider is added.

Tests pass for selected published predictor values, shifts, negative rounding,
clipping, exact extent/marker EOF, loops versus physically unrolled input,
pause/restart, split grains, mixed PCM/VAG voices, active replacement and source
aliases. A corrupt third block in voice 31 rolls back all RAM and voice state;
repair/retry matches an untouched control, including hidden decoder history.
Review also closed a PCM memory-model gap: source/output now require main RAM,
explicitly refusing VRAM's unmodeled extra mirrors. Twelve PCM render refusals
and control-preservation tests pass. -Wall -Wextra has no warnings; no compile
or runtime test failure. Logs: local/reports/sas-vag-check.log and
local/reports/sas-vag-pcm-regression.log. Exact scope: docs/sas-vag-review.md.

Reran the unchanged native module-contract binary against the private dump:
local/reports/sas-vag-native-baseline.log. The AVCODEC refusal still preserves
full CPU/RAM, all three requests pending, the held semaphore and heap/contexts.
No game-code advancement is claimed. The 190-routine corpus and runtime binding
are unchanged; the full corpus rebuild was not repeated for this unlinked
backend step. Future full builds include Test-VagDecoder.ps1.

Next: tested envelope phase/key-on/key-off behavior, PSP SAS control/render ABI
and the remaining decoder/audio service work before registering providers.
Pitch, noise, wet effects and playback remain missing. No interpreter/JIT,
in-game audio, rendered frame, title screen, gameplay, saves or publishing.
Private assets and generated game code stay out of Git.
### Explicit envelope numerical/state backend — 2026-11-15

Added original SasEnvelope with six configured curve modes, key-on delay,
attack/decay/sustain/release/off state, strict sustain-threshold crossing,
signed raw height and clipped audible heights. No unconfigured fallback ramps
or PSP imports/provider are added. Parameter changes and batches preserve all
state on failure; decomposed exponential multiplication avoids intermediate
overflow, with an explicit backend raw-domain bound.

Tests match selected published PSP attack/bent/exponential and key-on/key-off
grain-height checkpoints. Independent checks cover all modes, release/source
end, zero rates, direct holds, negative overshoot, wide raw height, live update,
invalid controls, split grains, late-batch rollback and real PCM envelope gains.
The PCM case demonstrates caller staging, not production voice integration.
The first run exposed a bent-transition test advanced one grain too far; fixed
its count without changing the reference height or implementation. Also fixed
three formatting warnings. Initial failure retained in ignored
local/reports/sas-envelope-first-run.log; final strengthened run passes without
warnings: local/reports/sas-envelope-check.log.

Native baseline still refuses AVCODEC with full CPU/RAM preserved, requests
pending and held semaphore: local/reports/sas-envelope-native-baseline.log.
No game-PC progress. Corpus remains 190 routines; no full corpus rebuild for
this unlinked addition. Future full builds include Test-SasEnvelope.ps1.

Next: transactional envelope/source voice ownership, PSP controls/packed
SimpleADSR and timing/quantization parity. New review gap: current direct
Q30/Q12 mixer differs from reference rounded envelope/gain stages. Numerical
checks are not bit-exact PSP compatibility. Source prefetch/pitch, noise,
effects, playback and ATRAC PSP bindings remain. Native module gate stays
closed. Scope: docs/sas-envelope-review.md. No interpreter/JIT, in-game sound,
frame, title screen, gameplay, saves or publishing; assets/code stay ignored.
### Coordinated source/envelope voice rendering — 2026-11-15

Added owned-envelope rendering to the existing mixer. Each voice now stages
complete source/decoder/envelope parameters and pending start delay together.
Pause freezes all state; source EOF clears the envelope and release reaching
off stops even a looping source. Explicit-height and owned render modes refuse
ownership mismatches. Live parameter updates preserve phase/history, invalid
controls preserve the entire mixer and immediate stop resets envelope state.

Tests pass for actual PCM start/release values, finite PCM and VAG extent/marker
EOF, pause/resume/restart and key-off during delay/paused state. Thirty-two
mixed PCM/VAG voices and simultaneous releases are invariant across split
grains, including full hidden-state equality. A corrupt third block in voice
31 after a previously committed grain and a late envelope-domain failure after
2048 real grains both preserve complete RAM and all hidden source/envelope
state. Repair/retry equals untouched controls. Raw dry/send gains and preflight
failures also pass. No warnings or compile/runtime test failure. Evidence:
local/reports/sas-voices-check.log. Existing PCM, VAG and standalone envelope
regressions pass in local/reports/sas-voices-*-regression.log.

Native baseline remains the AVCODEC capability refusal with full CPU/RAM,
held semaphore and pending requests: local/reports/sas-voices-native-baseline.log.
No game-PC progress. Corpus remains 190 routines; no full corpus rebuild for
this unlinked backend step. Future full builds include Test-SasVoices.ps1.

The unity-pitch 32/33-frame PCM/VAG start model does not implement resampler
prefetch/history. PCM release source parity and rounded envelope/gain stages
remain unproven. Source configuration resets backend controls; the future PSP
adapter must preserve required control state explicitly. Next: resolve those
parity gaps and packed SimpleADSR, then PSP controls/core-memory/error ABI.
Noise, effects, playback and ATRAC PSP bindings remain. No provider, interpreter/
JIT fallback, in-game sound, frame, title screen, gameplay, saves or publishing.
Scope: docs/sas-voices-review.md. Private/generated game files remain ignored.
### Staged sample quantization and sound-control gap review — 2026-11-15

Replaced single-product mixing with separate Q30-to-Q15 height rounding,
rounded envelope/sample scaling and signed dry channel gain scaling. Raw send
fractions now accumulate before their final Q12 shift, preserving multi-voice
fractional sends. Both explicit-height and owned-envelope paths use the change.
No PSP service binding or generated game function changes.

New tests pass for sixteen hand-calculated boundary/tie/gain/clipping vectors,
a division/remainder oracle across 21 heights, nine signed gains and 14 signed
samples, dry versus deferred send quantization, 32-voice clipping, owned render
and full-state/RAM invalid-height refusal. -Wall -Wextra has no warnings.
Evidence: local/reports/sas-quantization-check.log. All PCM, VAG, envelope and
owned-voice regressions pass in sas-quantization-*-regression.log. First PCM
run failed an incorrectly revised tiny-sample expectation: overlooked its left
half gain. Corrected that expectation, without changing the implementation;
initial failure retained as sas-quantization-pcm-first-run.log.

Reviewed SDK/PPSSPP control interfaces and named the six previously identified
VCS binding gaps. All 27 SAS imports still lack bindings in the FFIV host;
backend arithmetic is not a PSP service provider. SDK/ref grain-validation
rules differ; retain the documented backend subset pending evidence. Guessed
mix/volume autotest URLs were unavailable, so no hardware sample-vector parity
is claimed. Scope and sources: docs/sas-quantization-review.md.

Native baseline is unchanged: AVCODEC refused with full CPU/RAM preserved,
held semaphore and all requests pending. Evidence:
local/reports/sas-quantization-native-baseline.log. Corpus remains 190 routines;
no game-PC advancement or full corpus rebuild for this unlinked backend step.
Future full builds include Test-SasQuantization.ps1. Next: packed/masked ADSR
and PSP core/control ABI; pitch/source timing, effects, playback and ATRAC APIs
remain. No fake provider, interpreter/JIT, in-game audio, frame, title screen,
gameplay, saves or publishing. Assets/generated game code remain ignored.
### Packed and masked envelope controls — 2026-11-15

Added original SimpleADSR packed decoding, masked rate/mode updates, bounded
sustain updates and mixer forwarding. Packed words ignore upper halves and
refuse reserved second-word bit 13. Special rate/release encodings are explicit.
Masks update only selected stages, ignoring invalid unselected arguments and
normalizing the selected mode sign bit. Complete validation precedes commit;
updates preserve live phase, height, source position and VAG history. Masked
operations require initial parameters; no guessed PSP defaults are invented.

Four hand-calculated packed vectors and edge cases pass, along with all sustain
levels/decay codes/modes, all 65536 low values of each word independently, all
16 masks, late-invalid updates and full-state preservation. This is not the
full packed-word pair cross-product or hardware-parity proof. Live masked
release changes actual PCM output/completion; live packed VAG changes equal
an explicit-parameter control in output and hidden state. Full RAM/mixer remain
unchanged on bad controls. No warnings or compile/runtime failures.
Evidence: local/reports/sas-envelope-controls-check.log. PCM, VAG, standalone
envelope, voices and quantization regressions pass in sas-controls-*-regression.log.

Native baseline remains unavailable AVCODEC with full CPU/RAM, held semaphore
and pending requests: local/reports/sas-controls-native-baseline.log. No game-PC
advancement. Corpus remains 190 routines; no full old corpus rebuild for this
unlinked addition. Future full builds include Test-SasEnvelopeControls.ps1.
Scope: docs/sas-envelope-controls-review.md.

Next: reviewed PSP core/control adapter, identity/layout, argument/error ABI,
pause/end masks and source-state preservation. The backend's paused key-off
and bounded sustain rules are not a claim of exact PSP service semantics.
Pitch/source timing, noise/effects, playback and ATRAC bindings remain. No
provider, interpreter/JIT, in-game audio, frame, title screen, gameplay, saves
or publishing. Private assets and generated game code stay out of Git.
### Gated SAS core/query adapter foundation — 2026-11-15

Added isolated Runtime import handlers for initialization validation and six
core queries. Research identified a new concrete layout gap: VCS clears 64
bytes, whereas SDK SceSasCore is 3616 bytes and the reverse-engineered structure
contains uncertain Media Engine pointers/mirrors. Valid init explicitly stops
at missing layout capability; no guest fields or hardware pointers are guessed.
No production layout implementation or module provider exists yet, and the
adapter is not bound into the game. Corpus remains 190 routines.

Synthetic layout fixtures, never installed in the game, test exact 3616-byte
commit, host-state replacement, alias identity, independent cores and lifetime.
Queries derive end/pause/height values from actual mixer/envelope state,
including voice 31 and negative overshoot. All-height output stages a checked
128-byte little-endian write, with canaries/full-RAM extent checks. Argument
errors, missing capability, throwing builders, overlap and capacity preserve
full caller CPU/RAM and existing cores. Render remains explicitly unbound.

First test compilation failed a mixed-type auto declaration; fixed it. Removed
a large thread-helper dependency that introduced unrelated aggregate warnings,
using direct bitwise CPU-field comparison instead. Initial evidence retained:
local/reports/sas-core-services-first-run.log. Strengthened tests pass without
warnings: local/reports/sas-core-services-check.log. No runtime test failure.

Native baseline still refuses AVCODEC with CPU/RAM, pending requests and held
semaphore preserved: local/reports/sas-core-services-native-baseline.log. No
game-PC advancement or full corpus rebuild for this unlinked adapter. Future
full builds include Test-SasCoreServices.ps1. Scope: docs/sas-core-services-review.md.

Next: establish production guest layout/defaults and inspect actual FFIV use
before enabling initialization, then PSP controls/source changes and rendering
scheduling. Strict backend bounds are not full PSP error parity. Pitch/source
timing, effects, playback and ATRAC bindings remain. No fake provider,
interpreter/JIT, in-game sound, frame, title screen, gameplay, saves or
publishing. Private assets and generated game code remain ignored.
### Actual FFIV SAS init caller inspection and isolated AOT probe — 2026-11-15

Added hash-checked inspection of relocated executable J/JAL targets. Found 24
direct SAS call sites, 18 distinct NIDs from 27 imports, all with MIPS26 sites.
Indirect calls and runtime reachability remain unproven. Only two of six VCS
binding gaps appear in this direct scan; do not assume all imported APIs must
be implemented before the title screen, or that unmatched imports are unused.

Traced 0892C518 -> 08A1E944 -> 08A27818 -> init import 08A2F340. Static caller
supplies block size 512; wrapper uses core 08B08980, 32 voices, stereo and
44100 Hz, including real delay-slot argument placement. Flag is 08AF93F0.
The SDK-sized object fits BSS, but its firmware-private representation remains
unverified. No guessed Media Engine driver pointers or fake init success.

A new isolated one-routine AOT probe executes actual wrapper code to the guarded
SAS import. Exact arguments/import frame, missing-layout stop, invalid-grain
return epilogue and wrapper already-initialized guard pass. Full RAM matches
exactly five real saved stack words; core/flag/unrelated bytes remain unchanged.
All builds/tests pass without warnings. Initial exploratory input was 256;
final reproduction uses the statically traced 512. Evidence:
local/reports/sas-game-init-probe.log and sas-*-callers.log, sas-calls-inspection.log.
Private disassembly/CSV/generated code stay in local/sas-inspection.

Normal boot remains 190 routines; this additional routine is an isolated
inspection probe, not canonical boot advancement. Native baseline still stops
at AVCODEC: local/reports/sas-game-init-native-baseline.log. No full old corpus
rebuild for this unlinked addition; future full builds include the new probe.
Scope: docs/sas-game-init-review.md. Next: core-memory references/defaults or
a justified opaque-core strategy before enabling layout, then observed SAS
controls and genuine codec/module services. No interpreter/JIT, in-game sound,
frame, title screen, gameplay, saves or publishing.
### SAS object-reference audit and probe-only AOT guard — 2026-11-15

Added hash-checked inspection of all 83940 relocation sites for the fixed SAS
object. Found zero relocated pointer words and 21 paired base constructions,
all addiu offset zero into argument register 4. Review identified reused LO16
references missing from a pair-only approach; the expanded audit retains 505
unresolved low-half candidates. They are not confirmed core accesses: some
are known initialized-flag accesses or reused core-base arguments. Computed
aliases/full data flow remain unresolved; no opaque-core safety claim.

Synthetic scanner tests cover signed lows, aliases/bounds, memory-form
references, mismatched registers, reused lows and missing pairs. The inspector
checks reviewed counts and saves private context disassembly. Evidence:
local/reports/sas-memory-inspection.log; outputs under local/sas-inspection.

Added a probe-only guarded scalar memory view. The isolated wrapper's private
generated copy redirects its six reviewed memory operations through it;
remaining unknown memory paths refuse build. Guard tests cover four aliases,
all scalar widths, partial overlaps, exact outside boundaries and full-RAM
preservation. A real AOT positive control uses an intentionally overlapping
synthetic stack and traps before writing. The three ordinary game-wrapper
cases continue to pass. No fabricated reads/writes or interpreter fallback.
Evidence: local/reports/sas-guarded-init-probe.log. First build refused direct
rt.memory().aot_* paths; inspected and redirected only the reviewed operations.
Initial refusal retained in sas-guarded-init-first-run.log. Final tests have no
warnings or game-wrapper runtime failures.

The guard is not installed in the framework or normal 190-routine boot build.
Native baseline remains AVCODEC refused with requests/semaphore/CPU/RAM
preserved: local/reports/sas-memory-native-baseline.log. No full old corpus
rebuild for isolated tooling; future full builds run the audit/guarded probe.
Next: broaden reviewed direct-access detection before assessing a host-managed
opaque core and real defaults/control state. Keep layout/module gates closed.
Scope: docs/sas-memory-audit-review.md. No in-game audio, frame, title screen,
gameplay, saves or publishing. Private/generated files remain ignored.
### Wider guarded SAS wrapper cluster — 2026-11-15

Recompiled the contiguous 08A2775C–08A27E5C wrapper range as one isolated guarded
unit. Forty-six scenarios across 18 entry points pass: actual forwarded
arguments, enabled/disabled guards, effect mode branches, null/misaligned output,
zero pitch and initialized-flag clear behavior. Reached 21/24 direct call sites.
Three post-success init-loop calls remain untested; no fake init success used.

The four effect wrappers use an explicitly synthetic output-mode query fixture,
eight calls total, to exercise modes zero/one. It changes only v0. All other
service callbacks halt at their boundary without successful results or DSP
output. Seeded flags/poisoned core bytes are test preconditions, not completed
PSP initialization. No test callbacks/providers are installed in normal boot.

Full RAM matches exact saved-stack slots/one clear-flag word. Core poison stays
untouched. HI/LO and FPU/VFPU bits/controls are preserved; captured service CPU
cannot mutate after halt. An overlapping-stack positive control traps in the
actual translated prologue before RAM/service effects. Pointer passing alone
correctly does not trigger a dereference guard. Covered call metadata remains
private in local/sas-wrapper-probe/covered-calls.csv.

Extracted shared guard instrumentation for both probes. Valid transformation
and seven unreviewed/duplicate forms are tested with preserved output on
refusal. Wide wrapper tests and the original guarded init regression pass
without warnings or unexpected build/runtime failure. Logs:
local/reports/sas-wrapper-probe.log and sas-wrapper-init-regression.log.

Normal 190-routine boot remains at unavailable AVCODEC with CPU/RAM, requests
and semaphore preserved: local/reports/sas-wrapper-native-baseline.log. No full
old corpus rebuild for isolated probes; future full builds include the wider
test. Scope: docs/sas-wrapper-guard-review.md. Next: broaden reviewed access
protection and establish host-core defaults/control ownership before changing
layout policy. Codec/module, timing, effects and playback gaps remain. No
interpreter/JIT, in-game audio, frame, title screen, gameplay, saves or publishing.
### Guarded host-owned core defaults and parameter services — 2026-11-15

Added an explicit FF4_SAS_GUARDED_PROBE-only host-core mode for the fixed guarded
address. It prepares reference-based 32-voice/control/effect defaults while
leaving the opaque guest bytes untouched. The real recompiled init wrapper
now returns success and sets its own flag in this isolated experiment. Import
histogram confirms only init is called on that normal path; no forced success
or setter calls are used to reach conditional loop sites. No query/layout
fixtures are used in the new host-core cases. The prerequisite 46-case wrapper
suite remains separate and keeps its documented mode-query fixtures.

Six real parameter handlers now stage/store volume, unity pitch, packed and
masked envelope controls and bounded sustain. Configured backend voices are
synchronized before commit. Defaults, queries, real wrapper ABI, errors,
unsupported domains, exact RAM writes and alias reinitialization pass. A
synthetic source/key-on fixture tests real live volume and release changes in
PCM while preserving full decoder/envelope state. PSP source/playback bindings
remain missing, as do effects/render; they still stop without success.

First run failed a test's stale native map reference after reinit; reacquire
by guest address fixed it without changing init behavior. Also fixed one test
formatting warning. Original log: local/reports/sas-host-core-first-run.log.
Strengthened final run passes without warnings: sas-host-core-probe.log.
Legacy default-gate adapter and guarded init regressions pass in
sas-host-core-adapter-regression.log and sas-host-core-gated-regression.log.

This mode requires compile-time and explicit setup opt-in; normal builds have
no enable method and the adapter is not installed in normal boot. AVCODEC still
refuses with CPU/RAM, requests and semaphore preserved:
local/reports/sas-host-core-native-baseline.log. Main corpus remains 190 routines;
no boot/title-screen advance. No full old corpus rebuild for isolated work;
future full reproductions include the host-core experiment. Scope:
docs/sas-host-core-review.md. Next: source/control lifecycle and actual playback
bindings under protection, then render timing/broader guarded coverage. Codec/
module, effects and output gaps remain. No interpreter/JIT, in-game audio,
frame, title screen, gameplay, saves or publishing; generated/private files
remain ignored.
Review follow-up: zero effective masks in rate/mode updates now return after
core/voice validation without attaching an envelope or changing backend ownership.
Regression cases use a playing, manually controlled voice and invalid unselected
arguments; complete host state remains equal. The guarded host-core probe and
default-policy adapter regression both pass after this fix.

### Guarded VAG playback services — 2026-11-15

Added bounded raw VAG registration, key-on, release key-off and pause-mask
handlers. Real FFIV source/key wrappers and generated pause imports now drive
these host services in an isolated guarded probe. Stored controls survive
source setup, pause freezes decoder/envelope time, actual VAG samples render,
release fades, and EOF/restart work. Test data is synthetic; rendering still
calls the backend directly, not a PSP render service or Windows output.

Active replacement, unfinished-release retrigger, unsupported source ranges,
core overlap and missing source ownership stop unchanged. Invalid arguments
return checked PSP errors. Bad encoded content fails transactionally during
decoding. PCM setup, noise/effects, resampling, render/timing/output remain gaps.

First run passed behavior with two test formatting warnings; fixed and
strengthened tests pass without warnings. Logs: local/reports/sas-playback-
first-run.log and sas-playback-probe.log. Default adapter/layout gate and
original guarded init regressions pass. Normal baseline still stops at
unavailable AVCODEC (expected exit 10), preserving CPU/RAM, requests and held
semaphore: sas-playback-native-baseline.log. Adapter remains unbound in normal
boot; no provider enabled, no title screen or in-game audio. Main corpus 190.
No interpreter/JIT, publishing or tracked game assets. Review and next steps:
docs/sas-playback-review.md. Full old corpus rebuild unnecessary for this
isolated unlinked addition; reproducible build chain includes the new probe.
### Guarded VAG release restart — 2026-11-15

Removed the bounded model's release-retrigger refusal for adapter-owned VAG
voices. A dedicated staged backend transition restarts decoder history/buffer/
loop position, envelope height/start delay and cursor while preserving source,
controls and other voices. Ordinary start's strict playing-state check remains.
Actual guarded FFIV key-on wrappers now succeed immediately after key-off and
midway through a slow release. Fresh-state equality and real PCM prove restart;
paused/duplicate starts still return the checked state error without mutation.

History-dependent backend tests cover multiple loop/release positions and
compare 128-frame output/full hidden state to fresh-start controls. Unsupported
backend states refuse unchanged. Voice, wrapper/host-core/playback, default
adapter and guarded missing-layout regressions pass without warnings. Logs:
local/reports/sas-release-restart-voices.log, sas-release-restart-probe.log,
sas-release-restart-adapter.log and sas-release-restart-gated.log.
Normal baseline still stops at AVCODEC with expected exit 10, preserving CPU/
RAM, requests and held semaphore: sas-release-restart-native.log. No provider
or normal-game adapter enabled; main corpus remains 190. Tests still render
synthetic data through the backend directly. No PSP render/timing/output,
in-game sound, frame/title screen or interpreter/JIT fallback. Assets/generated
code stay ignored; nothing published. Evidence, limits and next work:
docs/sas-release-restart-review.md. No full old corpus rebuild for this isolated
unlinked change; the existing reproducible build chain runs the changed probes.
### Identical VAG source setup — 2026-11-15

Identical source registrations now preserve state instead of refusing active
voices or resetting inactive ones. Raw pointer, length and loop flag must all
match an adapter-owned VAG source after validation. Changed active sources,
including mirrored pointers, still refuse unchanged. No adoption of manual
backend fixtures. Real guarded FFIV source-wrapper tests cover inactive,
startup, playing, paused, release and EOF; complete host state stays equal.
Predictor-dependent continuation matches uninterrupted output and hidden state.

Initial cases passed. A stronger test initially failed compilation because a
signed negative literal was used in an unsigned guest-register list; fixed its
32-bit representation. Failure log retained: local/reports/sas-source-identity-
compile-failure.log. Final strengthened probe, voice/default adapter/guarded
init tests pass without warnings: sas-source-identity-probe.log, -voices.log,
-adapter.log and -gated.log. Normal baseline still stops at AVCODEC with expected
exit 10, preserved CPU/RAM, requests and held semaphore: -native.log. No normal
boot provider/adapter enabled; main corpus 190. Synthetic backend rendering
only; PCM setup, changed active sources, render/timing/output remain gaps.
No title screen/in-game audio or interpreter/JIT; assets/generated code stay
ignored and nothing published. Review: docs/sas-source-identity-review.md.
No full old corpus rebuild for isolated unlinked work; build chain includes it.
### Correct held-key state — 2026-11-15

Review reproduced a real bug: automatic sustain-to-release was mistaken for
explicit key-off, allowing duplicate key-on and potentially rejecting valid
key-off. A guarded actual-wrapper regression deliberately lands at that grain
boundary and failed before the fix (local/reports/sas-key-state-before-fix.log).
The mixer now tracks key state separately: start/restart sets it, explicit off
and completion clear it, pause/automatic phase transitions preserve it. Service
and release-restart checks use the bit, within existing staged transactions.

The targeted wrapper test now passes duplicate rejection, valid off/restart,
and automatic completion/fresh start. Backend cases cover pause, stop, EOF and
full-state/RAM refusal. Existing source identity/release/malformed-content and
46-wrapper checks pass, as do PCM, quantization, default adapter and guarded
missing-layout regressions. Logs: sas-key-state-voices.log, -probe.log, -pcm.log,
-quantization.log, -adapter.log and -gated.log under local/reports/. Normal boot
still refuses AVCODEC (expected exit 10), preserving CPU/RAM, requests and held
semaphore: -native.log. No provider/normal sound adapter enabled; corpus 190.
No in-game audio/frame/title screen or interpreter/JIT fallback. Synthetic
backend rendering only; changed active sources, PCM setup, render/timing/output
remain gaps. Nothing published; assets/generated code stay ignored. Review:
docs/sas-key-state-review.md. No full old corpus rebuild for isolated unlinked
work; existing build chain includes these tests.
### Established VAG source replacement — 2026-11-15

Changed sources now restart decoding/cursor on established service-owned VAG
voices while preserving envelope height/phase, gains, held key, playing and
pause. Actual FFIV source-wrapper cases accept pointer/length/loop/alias
changes, show new predictor-dependent PCM immediately with old controls,
and preserve release fades/paused state. Identical setup still does not reset.
Startup handover remains an explicit backend refusal; unowned/manual sources
and unsupported type changes cannot acquire ownership through replacement.

Backend cases cover keyed/paused/mid-release changes, decoder-history reset,
invalid-domain/state full rollback and transactional decode failure for bad
replacement content. Initial and strengthened voice/wrapper tests passed
without warnings. Existing key-state/identity/release/46-wrapper, default
adapter and guarded missing-layout regressions pass. Logs under local/reports:
sas-active-source-first-voices.log, -first-probe.log, -voices.log, -probe.log,
-adapter.log and -gated.log. Normal boot still stops at AVCODEC (expected exit
10), preserving CPU/RAM, requests and held semaphore: -native.log. Corpus 190;
no normal adapter/provider enabled. Synthetic backend rendering only, no
in-game audio/frame/title screen or interpreter/JIT fallback. PCM setup,
startup handover, render/timing/output and codec/module support remain gaps.
Assets/generated code stay ignored; nothing published. Review and next work:
docs/sas-active-source-review.md. No full old corpus rebuild for isolated
unlinked work; existing reproducible build chain runs the changed probes.
### PCM relevance and render scheduling audit — 2026-11-15

Inspection-only checkpoint. Added an all-27-import SAS inventory retaining
zero-call entries; counts reconcile with 24 direct calls/18 NIDs across 25
executable sections. Explicit target scans now support a valid zero-hit result.
PCM E1CD9561 is imported at 08A2F3D8 with zero direct callers, not proof of
nonuse. Render/with-mix have direct wrapper callers 08A21328/08A2140C. Their
functions hold lightweight mutex 08AF7F24 across render, unlock, then query
heights on success. Static evidence only; no new caller execution claimed.

PCM lifecycle is not equivalent to wiring configure/start together. Render
needs a scheduler/job completion contract while preserving caller lock/CPU,
output/decoder/envelope/height visibility, dispatch and failure semantics.
Existing scheduler has no SAS wait/Media Engine queue. No immediate fake render
success or speculative PCM binding was added. Next work and source evidence:
docs/sas-render-contract-review.md. Full build chain now reproduces inventory
and pinned render callers; generated reports/disassembly stay ignored.

Default inventory reconciliation, positive render target and zero PCM target
pass without warnings: local/reports/sas-render-contract-inspection.log,
sas-render-positive-target.log and sas-pcm-zero-direct.log. Runtime tests and
full old corpus build not rerun for inspection-only changes. Normal boot
remains at previously verified AVCODEC gate; corpus 190 and no normal sound
adapter/provider enabled. No title screen/frame/in-game sound or interpreter/
JIT fallback. Assets/game code stay ignored; nothing published.
### Exclusive diagnostic render completion — 2026-11-15

Added prepare/complete/cancel model: render actual backend VAG into private RAM,
retain staged voice/output, then require an explicit reached deadline, same
caller/lease and unchanged CPU/main RAM/core map before committing output,
voice time and v0 together. Cancellation publishes nothing. Serial lease blocks
all adapter handler families; cross-runtime ownership is checked. No PSP busy
return, timing estimate or successful render import was fabricated.

Tests use real host handlers with synthetic encoded data and explicit caller/
lock/deadline fixtures. Real PCM/input mixing, exact RAM/CPU/voice commits,
context/memory/core changes, early/wrong/stale completion, duplicate jobs,
prepare errors, malformed decoding and cancellation/destruction pass without
warnings. Logs: local/reports/sas-render-job-first-run.log, -probe.log. Existing
wrapper/host-core/playback, default adapter and guarded init regressions pass
in -wrapper-regression.log, -adapter.log and -gated.log. Normal baseline still
refuses AVCODEC (expected exit 10), preserving CPU/RAM, requests and held
semaphore: -native.log. No normal adapter/provider enabled; corpus 190.

This is deliberately not a scheduler or PSP render binding: no actual caller
wait/resume/lock authentication, Media Engine timing, concurrent controls or
Windows output. Full main-RAM snapshots are expensive and do not detect ABA;
no guest/external mutation is allowed while pending. No new AOT caller execution
or title screen/in-game audio claimed. Native AOT plus host PSP models, no
interpreter/JIT fallback. Assets/generated code ignored, nothing published.
Review/next integration contract: docs/sas-render-job-review.md. Existing full
build chain includes the new test; no old corpus rebuild for isolated work.
### Actual render-wrapper completion/resume — 2026-11-15

New isolated guarded probe runs FFIV's real init/source/key setup, stops real
render and with-mix wrappers at their imports, completes staged real decoded/
mixed output, then explicitly dispatches the reviewed saved RA through AOT
epilogues. The actual height-query wrapper sees advanced envelope state.
Caller/deadline/resume remain test fixtures; no scheduler or outer mutex caller.
No mocked render output/result; no normal runtime binding or provider enabled.

Exact import CPU, expected stack/full-RAM writes, early completion refusal,
real PCM/input mix, voice time, once-only resume and restored SP/RA/ancillary
CPU bits pass. Frame/output overlap, unreviewed continuation and late decoding
failure refuse unchanged. First run's overlap fixture was unaligned and the
game correctly rejected it before the handler; changed to an aligned spanning
buffer. Failure retained: local/reports/sas-render-resume-first-run.log. Final
strengthened probe and existing wrapper/host-core/playback checks pass without
warnings: -probe.log. Standalone job tests pass: -job-regression.log. Default
adapter/layout policy unchanged. Full chain includes new probe; no old corpus
rebuild for isolated unlinked work. Review: docs/sas-render-resume-review.md.

Normal baseline still stops at AVCODEC (expected exit 10), preserving CPU/RAM,
requests and held semaphore: -native.log. Corpus 190, no in-game audio/frame/
title screen or interpreter/JIT fallback. Synthetic encoded audio, no Windows
output; timing/automatic thread resume/Media Engine queue still absent. Next:
actual outer lock/render/unlock/height-copy callers, then scheduler integration.
Assets/generated game code ignored; nothing published.
### Actual outer sound callers — 2026-11-15

New guarded three-unit probe executes real outer render/mix functions, control
helper inactive-row paths, registered lightweight lock held through staged
render, and AOT unlock/height-query/two-row copy/epilogues. Exact full-RAM
outer/helper/inner stack and lock writes match before/after completion; real
PCM, lock ownership, once-only unlock/render, heights and saved registers pass.
Invalid-manager guard avoids lock/render; actual outer prologue positive-control
traps before opaque-core writes. Main corpus stays 190; this is isolated code.

Bound ordinary LockLwMutex BEA46419 to existing bounded uncontended ownership
logic alongside callback variant 1FC64E09. Dedicated ordinary acquire/unlock,
timeout and contention refusals pass with existing mutex tests. No waiter/
timeout/callback machinery was invented. Manager valid state, two inactive
control rows, current thread and deadline/resume are explicit fixtures; active
control update paths remain untested and unimplemented callees stay missing.
No normal sound binding/provider enabled or PSP scheduler/Windows output.

Initial and strengthened runs passed without warnings: local/reports/
sas-outer-render-first-run.log and -probe.log. Standalone job regression passes:
-job-regression.log. Existing normal executable remains at AVCODEC with expected
exit 10, preserved CPU/RAM, requests and held semaphore: -native.log. Full corpus
not rebuilt for isolated work; new mutex binding is tested directly and through
actual callers. Full build chain includes new probe. Review/next scheduler
contract: docs/sas-outer-render-review.md. No title screen/in-game audio/frame,
interpreter/JIT fallback or publishing. Assets/generated game code stay ignored.
### Exclusive sound-event scheduler adapter — 2026-11-15

Added a bounded adapter to existing ThreadServices: one started owner verified
against runtime UID/generation, no competing thread/event. It stages real sound,
saves the import context, marks thread waiting with an ordered deadline, then
on checked completion advances virtual time, commits output/voice/result and
restores that same running thread/return PC. Sound/idle counters advance, not
DelayThread syscall counters. Intact cancellation/destruction publishes nothing;
stale owners/events/contexts refuse. No default latency policy exists.

Outer --idle probe creates/starts a worker through actual modeled PSP imports,
allocates its stack and uses the existing bootstrap activation. Recompiled
lock/render/unlock/query/copy paths pass with real waiting/running transitions.
Worker setup, manager/inactive rows and 400us latency are explicit test policy,
not normal FFIV startup or calibrated PSP timing. Unit tests cover 16 unsupported
request states, completion tampering, stale lease, cancellation/destruction and
real PCM/context/clock commits. Initial behavior passed with existing optional
initializer warnings; explicit empty optional defaults removed warnings without
semantic change. Final outer/unit/mutex run passes without warnings:
local/reports/sas-idle-render-probe.log; first evidence in -first-run.log.
Existing idle-delay/sleep regressions pass in -delay-regression.log and
-sleep-regression.log. Full chain includes both outer modes and unit checks.

Still exclusive snapshot model: no competing events/threads, Media Engine queue,
active control rows or Windows audio. Latency absent by default, unsupported
ownership mutations require recovery before driver destruction. Existing native
executable remains at AVCODEC with expected exit 10 and preserved CPU/RAM,
requests/semaphore: -native.log. No old corpus rebuild, corpus 190, no normal
adapter/provider enabled. No title screen/in-game sound/frame or interpreter/
JIT fallback. Assets/generated game code ignored; nothing published. Review/
next supported timing/event policy: docs/sas-idle-render-review.md.
### Opt-in VAG reference timing — 2026-11-15

Inspected actual PSP timing benchmark and pinned PPSSPP estimator code. The
benchmark is min/average measurement, not expected pass/fail output; no local
hardware measurements/results oracle obtained. Added an exact-rational unity
VAG/default-effects estimate for explicit PLL/CPU/bus 222/222/111 only. Missing/
other clocks and unsupported settings/sources return no estimate. No normal
clock profile or timing model installed, no new hardware-parity claim.

Outer --timing222 mode supplies the profile explicitly and runs actual caller
wait/expiry/resume using the reference model (174us for one voice, grain 64).
400us fixture/direct modes remain separate. Pending policy identity now guards
clock changes/removal; unknown or unsupported clock refuses without CPU/core/
RAM/time publication. Eight numerical anchors, all 0..32 voice counts and
pause/release/mute/end/domain cases pass. Real AOT flow, mutex and idle-event
regressions pass. First run's AOT modes passed but standalone timing test had
a missing initializer brace; fixed test, failure retained in local/reports/
sas-vag-timing-first-run.log. Strengthened run passes without warnings:
sas-vag-timing-probe.log. No fake result or suppressed check.

Existing native executable still stops at AVCODEC with expected exit 10 and
preserved CPU/RAM, requests/semaphore: sas-vag-timing-native.log. No old corpus
rebuild, corpus 190, no normal adapter/provider enabled. Unknown game clock,
shared events/Media Engine competition, active control rows and Windows sound
remain gaps. No title screen/frame/in-game audio or interpreter/JIT fallback.
Assets/generated game code ignored; nothing published. Pinned references,
limitations and next clock/event work: docs/sas-vag-timing-review.md. Full build
chain includes new model tests and all three outer modes.
### Actual clock-request path — 2026-11-15

Traced scePower setter 469989AD and CPU query FDB5BFE9 to wrapper 088F0FC4,
called at 0880F848 by argument caller 0880F838. The caller reads target through
089236E0's parameter context; no direct caller of its entry was found. This is
parameter-driven, not a proven constant boot clock. Equal CPU MHz skips the
setter and cannot establish PLL/bus. The reference setter includes validation,
stepping and possible transition wait; no immediate fake success was added.

Recompiled three guarded units and passed seven cases with explicit literal
parameter/CPU-query fixtures: 222/222/111, 333/333/166, odd/zero forwarding,
equal-CPU skips and unknown-clock stop. Setters always capture/stop, never
change clocks or return successful transition. Exact argument cursor/index,
stack/full-RAM changes, stopped CPU and return paths pass. Initial/final logs:
local/reports/power-clock-first-run.log, power-clock-probe.log. Full chain
includes pinned inspection maps/disassembly and probe. No normal clock/sound
runtime code changed; no sound/scheduler regressions or old corpus rebuild.

Existing native executable remains at AVCODEC, expected exit 10, preserved
CPU/RAM, requests and held semaphore: power-clock-native.log. Corpus 190, no
normal clock/sound provider enabled. Actual game parameter data/clock state
and stepped transition timing remain unknown; 222 timing stays probe-only.
No title screen/frame/in-game sound, Windows output or interpreter/JIT fallback.
Private assets/generated code ignored; nothing published. Evidence and next
clock/argument work: docs/power-clock-provenance-review.md.
### Indirect clock-command dispatch — 2026-11-15

Found the sole relocated stored pointer 08A30E5C -> clock entry 0880F838 and
encoded references to its table. A new native AOT dispatcher unit at 089228A4
selects the unmodified eight-byte record for command 0x80 and invokes the real
handler through jalr at 08922A28. Input 0x180 follows the actual byte-mask path.
No host dispatcher/table patch or CPU interpreter/JIT fallback. Real normal
command/argument data and clock profile remain unknown.

Added initialized-word/R32 and encoded HI/LO reference inspection, keeping
unresolved low-half candidates separate from proven dataflow. Expanded power
probe to four guarded units and 21 execution cases across direct/80/180 modes.
Exact dispatcher/nested stack, cursor/index/full-RAM writes, stopped CPU and
returns pass. CPU queries and literal arguments remain explicit fixtures;
setters always stop without successful transition or fabricated clock state.
Intermediate scanner formatting warning fixed. Initial automated compile
failed for missing algorithm include; fixed, failure retained in local/reports/
power-dispatch-first-run.log. Final checks pass without warnings:
power-dispatch-probe.log. Full chain includes expanded checks; no runtime
sound/scheduler changes or old corpus rebuild.

Existing native executable remains at AVCODEC, expected exit 10, preserved
CPU/RAM, requests/semaphore: power-dispatch-native.log. Corpus 190, no normal
clock/sound provider enabled. No title screen/frame/in-game audio or Windows
sound; private assets/generated code ignored and nothing published. Review and
next real command-context/stream trace: docs/power-dispatch-review.md.
### Clock command-stream loop — 2026-11-15

Expanded the isolated power probe to seven AOT routines: actual command loop,
unaligned word reader and real end handler now surround the previous dispatch
chain. An explicit synthetic header/record/command stream reaches the unchanged
relocated virtual dispatcher and clock handler, then executes the real end
command on equal-CPU returning branches. No real script data/normal clock
provenance is established. All 28 branch cases pass with exact RAM/stack and
CPU checks; setter/unknown-clock paths stop without fabricated success.

Initial instrumentation rejected the memoryless two-instruction end handler.
Added explicit opt-in after review, keeping default and unsafe-path refusals;
instrumentation tests pass. Failure and final results retained in local/reports/
power-stream-probe.log and power-stream-final.log. Repeated existing native
baseline: power-stream-native.log, expected exit 10 at unavailable AVCODEC,
CPU/RAM and held semaphore preserved. No full unchanged corpus rebuild; normal
corpus 190. No normal provider, title/frame/audio/gameplay/saves or CPU fallback.
Private/generated files ignored; nothing published. Evidence, limitations and
next real object/stream trace: docs/power-command-stream-review.md.
### Real built-in boot script clock request — 2026-11-15

Traced the command loop's object-list caller, context initialization and
built-in catalog. Located actual program/boot.lzs in the pinned ELF. Corrected
an exploratory first-entry offset interpretation by inspecting the loader.
Bounded analysis decodes 459 compressed bytes into 1270 script bytes; the
second command requests literal 333 MHz. All private bytes/listings stay local.

A new 12-routine native AOT probe cross-checks every byte with the game's own
incremental decoder at four input budgets (5/17/64/459, 92/27/8/1 steps). It then
executes the real zero-count wait and clock commands through unchanged tables,
capturing PLL/CPU/bus 333/333/166. Context/record allocation and current CPU=222
are explicit fixtures. No successful clock transition or normal reachability
claimed. Full non-stack RAM, bounded decoder effects, saved registers and exact
stopped CPU checks pass. Final: local/reports/boot-script-native-chunks.log.

This request prevents treating the optional 222 MHz sound estimate as the boot
profile; no 333 timing model added. Main corpus remains 190; no normal provider
or full unchanged corpus rebuild. Existing executable baseline remains AVCODEC
exit 10 with CPU/RAM/semaphore intact: boot-script-normal-baseline.log. No
title/frame/audio/gameplay/saves or CPU interpreter/JIT. Nothing published.
Detailed evidence/limits: docs/boot-script-clock-review.md.
### Actual archive ATRAC3+ samples and module requirements — 2026-11-15

Added reproducible read-only exact-ISO archive inspection. PAC0 has no plain
RIFF/WAVE signatures; PAC1 has 153 complete containers across block alignments
376/560/744. Fully decoded one representative per layout as ATRAC3+, with real
nonzero PCM. All three pass existing deterministic/owned-source/guest-preserve,
EOF and malformed/range/corrupt-packet/recovery regressions. No archive index or
filename mapping, comprehensive codec coverage or guest playback claimed.

Reproduced direct maps for all ten main ATRAC imports and inspected setup:
GetAtracID(ATRAC3+) -> SetData, with release/reallocate ATRAC3 on WRONG_CODECTYPE.
Required fully-buffered ID/sample/loop ABI is now concrete. Actual runtime
source pointers are uncaptured; ATRAC3 remains unavailable in supplied FFmpeg.
Reviewed pinned PPSSPP module loader: real integration also needs load-result
scheduling (its model uses 25000 us), beyond current immediate contract tests.
No provider enabled or fake successful module/decoder service introduced.

Initial scan passed with two indentation warnings, corrected and retained in
local/reports/archive-audio-first-run.log. Final integrated scan and three
sample regressions pass: archive-audio-integrated.log. Existing native host
still AVCODEC exit 10 with CPU/RAM/held semaphore intact:
archive-audio-native-baseline.log. Corpus 190; no unchanged full rebuild.
No title/frame/playback/gameplay/saves or CPU fallback. All private containers,
reports and binaries ignored; nothing published. Review and next bounded ATRAC
ABI work: docs/archive-audio-review.md.
### Bounded trimmed ATRAC playback groundwork — 2026-11-15

Added strict complete-buffer ATRAC3+ metadata parsing and a separate real PCM
playback layer. Observed fact offsets normalize delay/sample count and loops;
other layouts/offset conventions refuse explicitly. Caches bounded decoded
float PCM (128 MiB per track), trims leading/trailing frames, reports bounded
packet-aligned chunks and supports finite/infinite cached loop replay. Failed
replacement preserves live data/cursor; short output preserves destination and
state. No PSP imports, IDs, integer output, timing or module provider enabled.

Four private samples pass every-scalar comparisons against an independently
decoded raw timeline: full trimmed playback, one finite repeat where present,
infinite wrap, no-loop/EOF, source ownership and metadata/decode/budget failure
recovery. Synthetic metadata normalization plus 14 unsupported/malformed cases,
duplicate fact and unopened state pass. Initial pass emitted one indentation
warning; corrected and retained in local/reports/buffered-atrac-first-run.log.
Final stronger checks pass: buffered-atrac-final.log. Reference-based offsets
and cached replay do not establish PSP decoder warm-up/seam or timing parity.

Full build chain now prepares archive samples then runs the new tests. Existing
native host still AVCODEC exit 10 with CPU/RAM/semaphore intact:
buffered-atrac-native-baseline.log. Main corpus unchanged at 190; no full old
corpus rebuild. No title/frame/in-game audio/gameplay/saves or CPU fallback.
Private assets ignored; nothing published. Evidence, bounds, eager-decode
tradeoff and next ID/guest-output ABI work: docs/buffered-atrac-review.md.
### ATRAC IDs and checked signed guest-buffer transfers — 2026-11-15

Added a direct diagnostic interface with two real ATRAC3+ slots, lifecycle
errors, metadata/loop queries and checked little-endian signed-PCM transfers.
No HLE imports or module providers registered. Source load is real bounded
decode; failures preserve empty/live state. Guest output ranges/alignment,
source overlap, cached aliases and peer output overlap validate before writes.
Adapter refuses foreign GuestMemory. Missing ATRAC3 stops explicitly.

Reviewed actual DecodeData call: fifth argument is r8, not a presumed stack
slot. Conversion uses pinned reference's symmetric +/-32767 truncation policy,
with nonfinite refusal; hardware parity is unverified. Playback forks now
share immutable PCM with independent cursors, allowing staged render/conversion
before synchronous checked publication. Delay/ME scheduling remains missing;
this helper is not a successful PSP SetData/DecodeData implementation.

Four private samples pass 871/3785/189/1631 full signed-output transfers with
scalar/tail/count/finish/remain checks, exact query/EOF/full first-output write
sets, full RAM/CPU/state refusal preservation and independent slot/loop state.
Old complete playback/metadata/loop/ownership regressions pass after cache
change. Initial pass had no warnings: local/reports/
atrac-buffer-interface-first-run.log. Stronger final checks:
atrac-buffer-interface-final.log; old playback regression:
atrac-buffer-interface-playback-regression.log. Full build chain includes test.

Existing normal host remains AVCODEC exit 10 with full CPU/RAM/semaphore intact:
atrac-buffer-interface-native-baseline.log. Corpus 190; no unchanged full
rebuild. No title/frame/in-game audio/gameplay/saves or CPU interpreter/JIT.
Assets ignored; nothing published. Review, limits and next staged completion
work: docs/atrac-buffer-interface-review.md.
### Staged ATRAC decode completion — 2026-11-15

Added an exclusive diagnostic ATRAC job: private RAM/cursor preparation keeps
outputs, CPU result and live playback invisible. Complete requires the same
caller, reached explicit deadline, lease token and unchanged full CPU/main RAM;
then publishes real PCM/metadata, cursor and v0 only. EOF has its checked error
write set. No PSP latency, HLE binding, virtual clock or thread resume added.

Registry state is now privately shared so pending jobs survive facade lifetime.
All operational methods/peer slots block under its diagnostic lease; read-only
inspection remains. Cancel/destructor discard work without publication or
undoing external state. Snapshot guards do not detect restored ABA changes;
exclusivity is per registry, not the missing global SAS/ME coordinator.

All four real samples pass context/output/foreign-runtime, blocked-operation,
early/stale-caller, changed CPU/arguments/stack/FPU/VFPU and main-RAM refusals;
full success/EOF writes, cancellation/destructor/retry/token and facade lifetime
checks pass. First run clean: local/reports/atrac-decode-job-first-run.log.
Stronger final suite: atrac-decode-job-final.log. Previous complete direct
interface regression passes: atrac-decode-job-interface-regression.log.
Full build chain includes new tests; no failure or warning suppressed.

Existing normal binary remains at AVCODEC exit 10 with CPU/RAM/semaphore intact:
atrac-decode-job-native-baseline.log. Main corpus 190; no unchanged full rebuild.
No title/frame/in-game audio/gameplay/saves or CPU fallback. All private assets
ignored; nothing published. Review and next validated wait/resume plus real
latency/shared-ME work: docs/atrac-decode-job-review.md.
### Exclusive ATRAC thread wait/resume — 2026-11-15

Connected staged decode to an isolated one-thread wait/event/resume adapter.
Tests generate zero game-body units plus 217 actual import trampolines; modeled
Create/Start allocate the worker stack/ID. Only test DecodeData is bound, with
real preloaded PCM and mandatory explicit delay/identity (400us/17 fixtures).
Request freezes output/result/cursor/time; checked completion restores caller
PC/context, publishes real PCM and advances only its event/idle counters.
No normal binding/provider, actual PSP latency or shared ME scheduler enabled.

All four samples pass exact-output/CPU/continuation and cancellation/retry tests.
Short sample adds 21 request guards, changed policy/callback/context/event/RAM
refusals and EOF wait/resume. Unchanged destructor cancels; changed-identity
cleanup reports unresolved wait without pretending scheduler recovery. Host
duplicate preserves pending stop/event. Initial callback compile and missing
VFPU-test-capability failures retained; fixed setup without weakening runtime
checks. Final: local/reports/atrac-idle-decode-final.log. Prior staged-job and
interface regressions pass: atrac-idle-decode-job-regression.log and
atrac-idle-decode-interface-regression.log. Full chain includes new suite.

Existing normal binary remains AVCODEC exit 10 with CPU/RAM/semaphore intact:
atrac-idle-decode-native-baseline.log. Main corpus 190, no new game caller body
or unchanged full rebuild. No title/frame/in-game audio/gameplay/saves or CPU
fallback. Assets/generated files ignored; nothing published. Evidence, limits
and next actual caller/real latency policy work: docs/atrac-idle-decode-review.md.
### Actual native FFIV ATRAC grain caller — 2026-11-15

Recompiled complete caller 0892B55C plus its actual config/copy/fill helpers
into a separate four-unit probe. Native code now requests real PCM, waits,
resumes at its true import return, copies grains into its ring, retains samples
and restores its own epilogue. Both ring indices/wrap, cached next call,
two-call budget gate and genuine EOF -> original zero-fill/status return pass
on four private samples (28 completed function calls, 12 decode events).

Exact full-RAM prologue/stack, staged output, copy/accounting and return checks
pass; actual callee/GP/FPU/VFPU state and computed HI/LO are checked. Four
additional opaque-SAS config reads trap before decode with only real prologue
writes. Manager/config/track initialization and 400us timing remain fixtures;
normal source/outer caller reachability is not established. No fake helper
replacement, normal provider or CPU interpreter/JIT introduced.

First run passed with three test-loop indentation warnings, fixed and retained
in local/reports/atrac-caller-first-run.log. Expanded final clean run:
atrac-caller-final.log. Idle regression passes: atrac-caller-idle-regression.log.
Full build chain includes probe. Existing normal host remains AVCODEC exit 10
with CPU/RAM/semaphore intact: atrac-caller-native-baseline.log. Main corpus
190 unchanged; no full old rebuild. No title/frame/in-game audio/gameplay/saves.
All private assets/generated code ignored; nothing published. Review and next
outer-manager/config trace: docs/atrac-caller-review.md.
### Shared-manager defaults and native 512-frame refills — 2026-11-15

Traced the config pointer's initialization and outer source-processing path.
Actual constructor 0892BF90 stores 512 frames/2048-byte stride, correcting the
prior 64/256 fixture as evidence for default configuration. Constructor prefix
now executes natively and stops at a genuine missing-in-probe manager lock,
with exact prologue/default RAM writes. That helper exists in the normal boot
corpus; full allocator/initializer context is not claimed or faked here.

Added a fifth guarded AOT unit and separate default-grain tests, reading the
actual stored defaults into a caller fixture. Both ring indices on four real
samples pass 16 more full native calls: short-first-chunk repeated decode waits,
partial cached-prefix refill and leftover paths, with exact full RAM/CPU,
stream byte slices, accounting and event counts. First/second event counts are
menu 1/1, align376 2/0, align560 1/0, align744 1/0. Delay remains 400us fixture;
normal manager/source initialization and full outer processing remain untested.

Initial expanded run clean: local/reports/atrac-manager-defaults-first-run.log.
Final with constructor-output-fed values and pinned constructor call map passes:
atrac-manager-defaults-final.log. Existing 64-frame/budget/EOF/opaque guard tests
still run and pass. Main host remains AVCODEC exit 10 with CPU/RAM/semaphore
intact: atrac-manager-defaults-native-baseline.log. Main corpus 190, no unchanged
full rebuild; five-unit probe remains separate. No title/frame/in-game audio/
gameplay/saves or CPU fallback. Private assets ignored; nothing published.
Review and next actual initialization/outer-context work:
docs/atrac-manager-defaults-review.md.

### Reused actual initialized sound manager — 2026-11-15

Corrected a scope mistake: full sound-manager construction, allocation, locks
and 32 slots already pass in the canonical boot harness. The absent lock in
the five-unit audio probe was never a normal boot blocker. A dedicated export
build now captures checked boot RAM at the thread-argument checkpoint. The
native refill tests read the actual published/allocated manager without
replacing its pointer or configuration; all 16 calls on four sources pass.
Source/ring/worker setup and 400us latency remain fixtures. No running scheduler
is restored from RAM and no normal boot continuation runs after fixture writes.

Build-AtracManagerContextProbe.ps1 reproduces the capture and tests; the main
module-contract build now includes it. Existing isolated cases still pass.
Changed captured configuration is explicitly rejected, not overwritten.
First run: local/reports/atrac-manager-context-first.log; rejection:
atrac-manager-context-rejection.log. The exporter build has 79 existing
harness/generated-code warnings, detailed in docs/atrac-manager-context-review.md.

Normal baseline remains expected AVCODEC exit ten with CPU/RAM/semaphore
preserved: atrac-manager-context-native-baseline.log. Main corpus 190; no
unchanged full-chain rebuild, title/frame, gameplay, saves or normal audio.
No CPU interpreter/JIT fallback. Private RAM/assets ignored; nothing published.
Next: normal source creation/SetData and the outer source/control path.

### Staged complete-buffer ATRAC loading — 2026-11-15

Rechecked actual setup 0892A328, its SetData calls and ATRAC3 fallback, plus
the pinned reference's mixer synchronization and codec/clock/ME-dependent
delay. Added AtracSetDataJob: real bounded loading on private RAM, invisible
fresh/replacement track until exact caller/deadline/CPU/RAM completion,
v0-only publication and a lease shared with decode jobs. Cancellation and
loader failures preserve old data/cursor and external state. This is isolated
host staging, not an executed native setup call or normal SetData binding.

All four real sample tests pass, including corrupt replacement, first PCM
comparison, cross-operation exclusion, changed-state refusal and lifetime.
Final: local/reports/atrac-setdata-job-final.log (four expected decoder errors
from deliberately corrupt packets; no compiler warnings). Existing decode/idle
regressions pass. Main build includes the suite; unchanged full chain not run.
Normal host still expected AVCODEC exit ten with CPU/RAM/semaphore preserved:
atrac-setdata-native-baseline.log. Main corpus 190, no title/frame/gameplay/
saves/normal audio or CPU fallback. Private data ignored; nothing published.
Review/limits/next native setup-wait integration: docs/atrac-setdata-job-review.md.

### Native source setup through staged loading — 2026-11-15

Added an exclusive SetData wait driver and a seven-unit isolated AOT probe.
The actual setup routine now acquires a real modeled mutex, requests its own
decoder ID, loads real source bytes through the staged wait, resumes and
executes five complete state calls with real queries and lock releases.
Four private sources pass 20 native calls total; source record, caller, 700us
policy and coherent source-cache corridor remain explicit fixtures. Cache
maintenance is first left unbound to expose its real requirement. This does
not capture normal source loading or demonstrate in-game playback.

Tests check pending/resumed CPU/RAM, metadata/stack outputs, mutex ownership,
register/FPU preservation and whole RAM outside 128 bytes of native stack
scratch. 23 request guards, altered-state resume refusals, native cancellation/
retry and both valid/unresolved destructor paths pass. An expanded assertion
first expected the numeric cache NID instead of its registered function name;
fixed to check the exact observed name and PC. Final clean run:
local/reports/atrac-setup-final.log. Staged-load regression passes too.

Main module build includes the new suite; unchanged full chain not rerun.
Normal host still expected AVCODEC exit ten with CPU/RAM/semaphore intact:
atrac-setup-native-baseline.log. Main corpus 190 unchanged; seven-unit probe
is separate. No title/frame/gameplay/saves/normal audio or CPU fallback.
Private data ignored, nothing published. Review/limits/next source handoff:
docs/atrac-setup-review.md.

### Real player allocation and playback-worker handoff — 2026-11-15

Traced the indirect source-state callback table (setup at 08ACA090, handoff at
08ACA098), then exercised the player factory from the live checked boot state.
The game allocator creates a real registry, shared mutex, player and distinct
aligned/zeroed ring/work buffers: heap 101/57872 → 106/70656 blocks/used bytes.
Source flag updates and owning allocation/alignment tags pass validation.

An initial assumption that BGM workers covered playback was disproved by the
native table/entry data. Slots 6..8 create separate playback workers; this test
now follows the actual creation of UID109 and priority handoff from UID106.
The new worker reads its owned source-index argument, looks up the actual
allocated player and stops at missing-in-probe outer processor 0892BB30 with
exact CPU/RAM. The parent factory has not returned and the game UID table is
still uncommitted. No fake successful helper/worker or forced commit was used.

Build-PlayerConstructionProbe.ps1 uses a separate 196-unit corpus and is now
included in the main module-contract build; normal corpus stays 190. Script,
compile and mistaken worker-slot failures are documented in
docs/player-construction-review.md. Full revised build passes with 79 existing
warnings; final harness-only rebuild/tag checks pass with eight old warnings:
local/reports/player-construction-handoff-build.log and
player-construction-final.log. No unchanged full-chain rebuild.

Normal host still expected AVCODEC exit ten with CPU/RAM/semaphore intact:
player-construction-native-baseline.log. No title/frame/gameplay/saves/normal
audio or CPU fallback. Private files ignored; nothing published. Next: actual
outer processing in the newly created worker, without declaring playback ready.

### Actual outer worker reaches blocking audio output — 2026-11-15

Added six guarded routines to the separate player probe (202 total). The
newly created worker now executes actual outer/post-processing, source-control
and volume routines on its real allocator-owned inactive player. Native fill,
budget consume, ring advance, mode selection and real mutex releases pass.
Read-only observations retain exact worker-entry and frozen output CPU/RAM
checks; exact non-stack RAM changes are predicted outside 256-byte scratch.

It stops at unbound sceAudio 2D53F36E, with volume8000/ring pointer and correct
saved RA. No decoder call or audio result/queue success is supplied. Observed
SDK return80450001 is distinct from computed volume zero. Initial RA/register/
mode-marker predictions and return-hook coverage were corrected from actual
code and observations; all failures/limits are in docs/player-outer-review.md.

Fresh 202-unit build and pinned output/reserve call maps pass:
local/reports/player-outer-reproducible.log (79 existing warnings). Final
budget-boundary assertion passes an incremental harness rebuild/relink:
player-outer-final.log (eight old harness/service warnings). Normal host still
AVCODEC exit ten with CPU/RAM/semaphore intact: player-outer-native-baseline.log.
Main corpus190, unchanged full chain not rerun. No title/frame/gameplay/saves/
normal audio or CPU fallback. Private files ignored, nothing published.
Next: real Output2 reservation/setup and channel queue/wait requirements.

### Bounded Output2 queue and real reservation prefix — 2026-11-15

Inspected the pinned audio API, hardware mixer/event code and error definitions.
Rejected early PCM copying: queued descriptors must read guest samples later.
Added an unbound frame-driven 512-frame stereo channel model with two slots,
first immediate/second wait/third busy behavior, guarded receipts, late FIFO
consumption, channel gain and explicit unsupported cases. It does not schedule
threads, advance a clock, implement DMA timing or send sound to Windows.

Synthetic PCM tests pass partial boundaries, late writes, aliases, gain/rounding,
error ordering, null waits, release guards and stale receipts. A separate full
native initializer unit now reuses real checked manager RAM, exposes unbound
reserve, then performs one actual diagnostic 512-frame reservation. It stops
at untranslated SDK initialization 08A1E944 with exact CPU/RAM; no ready state,
initializer return or successful audio submission is claimed.

Final clean build/tests: local/reports/output2-reserve-final.log; error log
empty. Added suite to main module build, unchanged full chain not rerun. Normal
host remains expected AVCODEC exit ten with CPU/RAM/semaphore intact:
output2-native-baseline.log. Main corpus190 unchanged; worker202 and reserve1
probes separate. No title/frame/gameplay/saves/normal audio or CPU fallback.
Private files ignored; nothing published. Limits/reference/next SDK and event
integration: docs/output2-channel-review.md.

### Output2 reservation connected to SDK/SAS gate — 2026-11-16

Extended the reserve probe to three complete guarded units and a freshly
modeled worker with stack reservations disjoint from captured game/heap/stacks.
Actual SDK code now exposes CreateLwMutex, creates its SDK mutex through the
existing service model, then calls the previously tested SAS wrapper. The
known default SAS guest-layout refusal remains intact; no invented layout,
successful core or initialized game flag is supplied.

Exact full CPU/RAM checks cover native stack/counter writes, mutex workarea,
unchanged core/flag/handle, retained empty channel and no scheduling/time.
Fresh worker/mutex namespace seeds are explicit fixtures, not a restored boot.
Expanded build and queue tests pass without warnings:
local/reports/output2-sdk-final.log. Existing SAS initialization/opaque-access
guard regression passes: output2-sdk-sas-regression.log. Normal host remains
expected AVCODEC exit ten: output2-sdk-native-baseline.log; no full unchanged
module-chain rebuild. Main190, outer worker202 and reserve/SDK3 probes remain
separate. No title/frame/gameplay/saves/audio or CPU fallback. Private files
ignored, nothing published. Next event integration and scope limits:
docs/output2-sdk-chain-review.md.

### Output2 exclusive thread wait/completion — 2026-11-16

Added a controlled one-worker adapter between the tested descriptor model and
ThreadServices. Actual import trampolines now exercise first immediate return,
second queued wait, exact guarded PCM/event completion and native return to the
caller. A private event candidate prevents failed resume from consuming samples;
the channel lease blocks outside mutation while pending. No default audio clock,
normal output binding, periodic DMA or multi-thread provider was enabled.

Synthetic sample tests cover repeated/partial/null waits, late reads before the
wait, ordinary errors, exact CPU/RAM/time and 22 request guards. Destruction of
a pending driver explicitly leaves an unresolved thread/queue, never a fake
cancellation. One test's attempted zero write was a no-op; fixed to toggle the
byte and retain strict changed-RAM refusal. Final clean build/tests:
local/reports/output2-idle-final.log. Descriptor and reserve/SDK/SAS-refusal
regressions pass: output2-idle-reserve-regression.log. Main build includes suite;
unchanged full chain not rerun. Import-only probe has zero game-body units.

Normal baseline still expected AVCODEC exit ten with CPU/RAM/semaphore intact:
output2-idle-native-baseline.log. Main190 unchanged, no title/frame/gameplay/
saves/normal audio or CPU fallback. Private files ignored; nothing published.
Limits, fixture timing and next clock/multi-thread integration:
docs/output2-idle-review.md.

### Phase-preserving sample-clock Output2 timeline — 2026-11-16

Reviewed pinned 64-frame/44100-Hz audio events and idle/late scheduling. Added
an explicitly ideal rational sample clock and private-queue timeline: first
submission arms phase, ordinary/busy submissions retain it, individual due
ticks consume late-read PCM with original deadlines, and draining/restarting
creates a fresh epoch. Backward/early/stale events and missed-deadline
submissions are refused; candidate staging protects queue and phase on overflow.

4410-deadline tests and sample/FIFO/late-catch-up cases pass without warnings:
local/reports/output2-timeline-final.log. Existing wait, descriptor and native
reserve/SDK/SAS-refusal regressions pass. Main build includes suite; unchanged
full chain not rerun. This timeline is standalone, not connected to the earlier
fixture wait adapter, CPU cycles, real scheduler or normal output provider.

Normal host remains expected AVCODEC exit ten with CPU/RAM/semaphore intact:
output2-timeline-native-baseline.log. Main190 unchanged; no new game routine,
title/frame/gameplay/saves/normal audio or CPU fallback. Private files ignored,
nothing published. Scope and next instruction/event integration:
docs/output2-timeline-review.md.

### Timeline-connected Output2 thread waits — 2026-11-16

Added Output2TimedIdle, joining the sample-clock timeline to a validated single
worker. First output arms phase; running-boundary service consumes due blocks;
a second queued call parks until its original descriptor deadline. Intermediate
64-frame steps produce PCM without waking the caller. Late catch-up and a
second wait retain phase, with exact CPU/RAM/queue/thread guards and transactional
publication. The old 200us fixture adapter remains separate regression coverage.

Tests pass anchored completion11710, late service/repeated completion23320,
16 blocks/two wakes, null/restart, 18 request guards and partial unresolved
destruction. One new test indentation warning was corrected. Final clean run:
local/reports/output2-timed-idle-final.log. Existing timeline/fixture/descriptor/
SDK-SAS regression suites pass. Main build includes suite; unchanged full chain
not rerun. CPU-time advances remain explicit fixtures, not actual instruction
accounting; zero game-body units in this new import probe. No normal provider,
shared scheduler or Windows sink enabled.

Normal baseline still expected AVCODEC exit ten with CPU/RAM/semaphore intact:
output2-timed-idle-native-baseline.log. Main190 unchanged; no title/frame/
gameplay/saves/normal audio or CPU fallback. Private files ignored, nothing
published. Detailed scope and next instruction-boundary integration:
docs/output2-timed-idle-review.md.

### Normal module gate scope and timing refusal — 2026-11-16

Reviewed pinned PPSSPP utility and JPEG implementation. Utility load-time
state/resources and delayed results are separate from later audio operations;
requiring complete audio output before implementing any module load was too
broad. This corrects our work priority, without claiming module compatibility.
Main imports have no direct Audiocodec/Videocodec/JPEG entry; this says nothing
conclusive about bundled movie modules or indirect use.

Normal UtilityModuleServices now refuses missing completion timing before
provider initialization, including duplicate requests. Immediate test success
requires explicit synchronous-fixture mode. Added independently runnable
Test-UtilityModules.ps1 and used it in the full module build. Warning-enabled
tests pass; freshly rebuilt normal host preserves its existing expected exit10
at unavailable AVCODEC, full CPU/RAM, semaphore and pending requests. Logs:
local/reports/module-gate-audit-tests.log and module-gate-audit-native.log.

No title-screen advance, new game routine, normal provider or CPU fallback.
Full unchanged audio chain not rerun. README's stale startup status corrected.
Next: delayed loader integration with the actual multi-thread boot state,
preserving SoundMain's earlier timer; then justified module-specific load-time
providers and the next real missing service. See docs/module-load-gate-review.md.

### Shared-scheduler utility-module waits — 2026-11-16

Added a bounded timed-result helper to ThreadServices and bind_timed to the
utility loader. Explicit durations avoid DelayThread argument rewriting and
overhead. Handoffs remain staged until native frames unwind; existing timers
and priority scheduling control actual caller resumption. Default binding
remains unavailable and no normal module provider is registered.

Warning-enabled state/timing tests pass: exact reference-policy deadline41684,
earlier SoundMain-shaped timer16800, no early resume, repeated duplicate66684,
concurrent independent load/duplicate callers, 12 refusal guards and failed
initialization. Output: local/reports/module-timed-wait-final.log. Existing
delay/vblank/idle-delay/idle-sleep regressions were rebuilt and pass. Full
unchanged audio chain not rerun.

Fresh normal host passes read-only timed-result preflight at the actual
DevModule boundary, preserving CPU/RAM, earlier timer and existing startup/
semaphore checks: local/reports/module-timed-wait-native.log, expected exit10.
The preflight does not commit a wait/load. Main corpus190 unchanged; all module
providers in the timed tests are synthetic. No CPU fallback, publishing or new
dependency. Next: reviewed 0x300 load-time state/provider and actual timed
continuation. Details and remaining limits: docs/module-timed-wait-review.md.

### AVCODEC load state and actual main continuation — 2026-11-16

Implemented explicit built-in 0x300 HLE load-state opt-in, based on rechecked
pinned utility/JPEG reference paths: no guest allocation or decoder load action,
real loaded/dependency ownership and timed result. It registers no media API,
uses no synthetic success backend, and cannot bypass timing. Tests retain the
missing ATRAC/SAS boundaries and reject conflicting configurations.

New Build-AvcodecLoadProbe validates private input hashes, regenerates191 game
units/217 wrappers and builds/runs its own continuation profile. All older native
checks first pass. Actual import parks DevModule until41684 and schedules main
UID100 at16684, keeping SoundMain16800 and held semaphore/request state. Full
CPU/RAM and saved contexts checked. First observed missing getter088F6A84 was
inspected as a complete four-instruction leaf, then added to the AOT list.
Main executes it and reaches untranslated processing088F74CC, RA088F0EF0,
SP09FDFA00. Full predicted CPU and all RAM match; no timer advance or loader
caller return is fabricated.

Logs: local/reports/avcodec-load-final.log and avcodec-load-contract-final.log.
State/timing tests including built-in load/duplicate, earlier timer, concurrent
callers and refusals pass. First outer wrapper wrongly treated expected native
exit10 as failure; corrected the wrapper after inspecting its actual stop.
No new dependency or CPU fallback, full unchanged audio chain not rerun, private
data stays ignored and nothing published. Next: inspect/translate main processing
088F74CC and its actual requirements. Details: docs/avcodec-load-review.md.

### Native main-object processing — 2026-11-16

Inspected the complete0x1EC-byte processing body088F74CC..088F76B4 and all direct
call targets. Added it as the192nd AOT unit in optional Build-AvcodecLoadProbe
-MainProcess, with separate ignored outputs. Existing sync wrappers support
the real startup path; unprovided state helpers retain explicit missing stops.

Actual native code increments counter0->1, copies pending flags10E4 to the
object and performs one host/guest LW-mutex lock/unlock pair. It stops before
untranslated tail helper088F70F0, RA088F76A4, SP09FDF9F0. Read-only dispatch/
chain observers validate the earlier getter boundary without replacing code.
All final CPU bits, independently predicted RAM stores, saved thread contexts
and released host/guest lock state pass. Time16684, SoundMain16800 and parked
DevModule41684 remain intact. Log: local/reports/main-process-final.log.

An exploratory memory-difference printer used a base8MiB too high for labels;
removed it and used GuestMemory::kPhysicalBase in final independent validation.
The prior getter profile is rebuilt/run separately in
local/reports/main-process-getter-regression.log. Utility state/timing tests
pass; full unchanged audio chain not rerun. No new dependency, CPU fallback or
publishing. Next: inspect/translate088F70F0 and its actual flag/service path.
Detailed evidence/limits: docs/main-process-review.md.

### Native tail return, state predicate and device getter — 2026-11-16

Inspected and added complete original bodies: tail088F70F0/88 bytes, predicate
088F6B30/60 bytes and memory-stick device getter088FE4B4/10 bytes. Separate
-MainTail(193 units) and -MainReady(195 units) profiles extend the existing
Build-AvcodecLoadProbe command, retaining prior outputs/checkpoints.

Actual tail byte3A is clear. Native code reads it under its mutex and returns;
the real processing epilogue restores the caller's stack/saved registers.
Native predicate sees object word10 zero and returns one; main retrieves and
passes the actual memory-stick device to missing processor088FEB8C. Full entry/
final CPU/RAM predictions and saved contexts pass. Three lock/unlock pairs
leave guest and host ownership released. Exact stop UID100 PC088FEB8C,
RA088F0F18 SP09FDFA00. Time16684, SoundMain16800 and DevModule41684 unchanged.

Final195-unit build/tests: local/reports/main-ready-final.log. Separate193-unit
regression: local/reports/main-tail-regression.log; initial tail exploration
also passed. Corrected one stale log sentence about the predicate being missing
when its extended profile now translates it. Nonzero tail/status path remains
untested, including unbound LoadExec NIDBD2F1094. No fake service, new dependency,
CPU fallback or publication; full unchanged audio chain not rerun. Next: inspect
actual memory-stick device processing088FEB8C. See docs/main-tail-review.md.

### Native memory-stick processing and capacity-query boundary — 2026-11-16

Added complete processor088FEB8C/1DC bytes and startup helper088FE5AC/A0 bytes.
Separate -MemstickProcess(196) and -MemstickRequest(197) profiles retain earlier
checkpoints. Native startup request sets real device flags, unlocks, returns;
processor clears the startup global, locks again and reaches ms0: devctl02425818.
Existing callback-only handler refuses the device name. No capacity/result or
request completion supplied. Exact stop UID100 PC08A2F948 RA088FEC10 SP09FDF9E0.

All entry/final CPU/RAM predictions, saved contexts and host/guest mutex
accounting pass. Main mutex released after3 pairs; device2 locks/1 unlock stays
held at refusal. Clock/timers unchanged. Logs: local/reports/memstick-request-final.log
and memstick-process-regression.log. First197-unit assertion expected command
refusal; inspected real ms0: string/handler and corrected it to earlier name
refusal. Also fixed checked-offset calculation in the expected-image builder.

Pinned PPSSPP sceIo reference identifies the nested-pointer five-word capacity
ABI; its synthetic capacity is not a storage backend. Next: real local storage
directory/free-space policy, validated guest buffers and errors, then native
resume. No host storage, save support, new dependency, CPU fallback or publishing
added; full unchanged audio chain not rerun. See docs/memstick-process-review.md.

### Real host-volume capacity and native continuation — 2026-11-16

Added optional directory-backed StorageCapacity and validated ms0: devctl02425818
publication. local/memstick is ignored and used only as a query root; no files
or save implementation added. Real capacity/available snapshots map to documented
512-byte sectors/32KiB virtual clusters. Third-word total-cluster policy follows
the inspected reference; hardware meaning/parity remains unverified. Rejects
unrepresentable/inconsistent snapshots, invalid nested buffers and aliasing.

New -StorageCapacity profile keeps197 AOT routines and passes the prior frozen
refusal before enabling capacity. Read-only post-import observer verifies exact
real reply. Native code sets root byte4 and reaches missing helper088FE844,
RA088FEC60 SP09FDF9E0. Full CPU/RAM, held mutex and saved contexts pass; time16684
and earlier timers retained. Final log: local/reports/storage-capacity-native-final.log;
initial native run also passed. Real sampling,12 refusal guards, mirrored/end-RAM
outputs, arithmetic bounds and old callback tests pass through Test-StorageCapacity.

No runtime failure, new dependency, framework patch, CPU fallback or publishing.
Full unchanged audio chain not rerun. Next: inspect088FE844 and real path/IO
requirements. Policy and limitations: docs/storage-capacity-review.md.

### Native scan/path construction to installation Getstat — 2026-11-16

Added complete scan088FE844/348 bytes, path builder08902310/8C and original copy
089FFEA8/44. Original append already exists in the canonical corpus. New
-StorageScan profile contains200 unique AOT units/217 wrappers. First build
mistakenly duplicated append and failed; removed it and added pre-generation
name/numeric-address uniqueness checks. No body override or guest-path fixture.

Actual native code clears scan flags/signature and builds
ms0:/PSP/SAVEDATA/ULUS10560Install/PARAM.SFO from actual string/table/global
sources. It stops at missing sceIoGetstat, PC08A2F990 RA088FE8D4 SP09FDF810.
Full predicted CPU/RAM, bounded native path, stack frames, unchanged metadata
buffer and saved contexts pass. Capacity publication remains checked; held
device lock, time16684 and earlier deadlines unchanged.

Logs: local/reports/storage-scan-first.log (duplicate build failure),
storage-scan-second.log (first corrected native success), storage-scan-final.log
and storage-scan-capacity-regression.log. Utility/capacity/callback suites pass;
full unchanged audio chain not rerun. No dependency, framework patch, host file
lookup/read/write, CPU fallback or publication added. Next: real ms0: path
mapping and metadata/error results. Details: docs/storage-scan-review.md.

### Real Getstat metadata and scheduler handoff — 2026-11-16

Added contained ms0: metadata backend, real Windows attributes/size/local
timestamps, preserved24 private stat bytes, genuine missing-file80010002, strict
path/buffer/reparse guards and explicit unsupported host-error cases. Shared
timed-result scheduling uses the reference1000us policy, not fake instant return.

Actual PARAM.SFO absent: UID100 parks until17684. Worker109 resumes0893294C,
executes real readiness getters and reaches missing0892B02C, RA0893297C,
SP09FABEA0. Full CPU/RAM/context and unchanged earlier-timer checks pass.
Caller has not resumed into its missing-file branch.200 AOT units unchanged.
Final evidence: local/reports/storage-metadata-native-final.log. Actual file/
directory/missing/readonly, fixed timestamps/microseconds, timed success/error
and20 refusal cases pass; utility/capacity/callback suites also pass.

Junction fixture creation was initially access-denied; separately approved
creation stayed wholly inside ignored test folders, then reparse tests passed.
No framework patch, interpreter/JIT, publication or save support added. Full
unchanged audio chain not rerun. Next: inspect0892B02C; preserve SoundMain16800
before metadata17684 and DevModule41684. See docs/storage-metadata-review.md.

### Native worker flag and math-register setup — 2026-11-16

Added complete16-byte flag setter0892B02C as201st AOT unit in -WorkerInit.
Read-only observers preserve/check the earlier200-unit checkpoint. Original
code stores one to08ACA0B4, then its native worker initializes VFPU constants
and zero/identity groups. Independent physical-lane bit predictions, all128
lanes/control fields, whole CPU/RAM and saved contexts pass. Only the expected
global byte changes in RAM. Exact stop0891E60C RA089329A8 SP09FABEA0 UID109.
Time16684, SoundMain16800, metadata17684 and DevModule41684 retained.

First native run passed: local/reports/worker-init-first.log. Prior metadata
profile rebuilt/passed: worker-init-metadata-regression.log. Utility/capacity/
metadata/callback suites pass. No new dependency/framework patch/fallback or
publication; full unchanged audio chain not rerun. Inspected next initializer's
104-byte allocation and constructor chain0891E530 ->0891DAD8/0891E500; these
bodies remain untranslated. Next: translate/check real allocation/construction,
without fabricated object publication. See docs/worker-init-review.md.

### Native allocator and partial constructor chain — 2026-11-16

Added five complete bodies in -WorkerConstruct (206 units): initializer0891E60C,
constructor0891E530, base0891DAD8, reset0891E500 and configuration0891DBCC.
Original code requests104 bytes, gets112-byte payload and restores allocator
mode. Complete heap accounting passes:131->132 blocks, used496368->496480;
all old live payloads preserved. Allocation writes confined to owned heap/stack
regions; ABI/FPU/VFPU checked. Exact subsequent object/stack/CPU predictions pass.

Native chain stops at missing sceCtrlSetSamplingMode, argument1, PC08A2F6D0,
RA0891DBF0 SP09FABE60 UID109. Object global08AC9CD8 remains zero, constructor
unfinished. Earlier timers and saved contexts unchanged. First check wrongly
expected the mode getter to return a manager pointer; inspected089312C0 and
corrected its boolean-mode expectation, adding full restored-mode verification.

Evidence: local/reports/worker-construct-first.log, worker-construct-abi.log,
worker-construct-second.log; final worker-construct-final.log and prior201-unit
worker-construct-init-regression.log pass. Utility/capacity/metadata/callback
suites pass. Full unchanged audio chain not rerun. No new dependency, framework
patch, fallback or publishing. Next: truthful PSP controller configuration and
remaining constructor calls. Scope/limits: docs/worker-constructor-review.md.

### Controller configuration and preference-query continuation — 2026-11-16

Inspected pinned controller initialization/setters, SDK and error constants.
Added handler-owned mode/cycle-zero/idle-threshold state with previous-value
returns and real range errors. Nonzero periodic sampling and Read/Peek remain
unavailable; no samples or power events fabricated. Service tests pass.

208-unit -ControllerConfig adds original halfword setters and executes actual
mode1/cycle0/threshold100,-1 plus native reset.210-unit -ControllerUpdate adds
complete update1B8 and preference helper88 bytes; it reaches missing
sceImposeGetLanguageMode (24FD7BCF), PC08A2F640 RA0891E2E4 SP09FABE40 UID109.
Exact setter-publication and final CPU/RAM, FPR12/VFPU, stack, saved-context and
timer checks pass. Object global08AC9CD8 remains zero.

First208 build passed; extended build hit a syntax error in a new check,
corrected before successful210 execution. Logs: local/reports/controller-config-first.log,
controller-config-native-first.log, controller-update-first.log,
controller-update-final.log, controller-config-constructor-regression.log.
Previous206 profile and utility/capacity/metadata/callback suites pass. Full
unchanged audio chain not rerun. No framework patch, dependency, CPU fallback
or publishing. Next: explicit PSP language/button preferences and native update.
Details/limits: docs/controller-config-review.md.

### Virtual PSP preferences and original update — 2026-11-16

Added explicit handler-owned language/button preferences, default English1 and
Cross1. This is virtual-console project policy, independent of Windows settings.
Inspected SDK declarations/constants and pinned PPSSPP service/NID/state behavior;
no reference code copied. Get writes two real retained values; Set retains new
values. Unsupported buffers/values stop atomically without guessed PSP errors.
All supported profiles, changed-value round trips, aliases, refusal cases,
full CPU/RAM and captured-state lifetime tests pass.

210-unit -SystemPreferences first checks the old missing-query checkpoint, then
executes the original query/store/echo setter and update branch. Post-import and
final exact CPU/RAM checks pass. Stops at untranslated0891DCFC, RA0891E39C,
SP09FABE60 UID109; object58/5C/60=1 and byte64=1. Global08AC9CD8 remains zero.
Saved contexts and time16684/deadlines16800,17684,41684 remain unchanged.

First service/native runs pass. Review moved the expected saved-register read
before execution; final source rebuilt and checked again. Evidence:
local/reports/system-preferences-first.log, system-preferences-native-first.log,
system-preferences-native-final.log. Existing utility/capacity/metadata/callback/
controller suites pass. Full unchanged audio chain not rerun. No framework
patch, dependency, interpreter/JIT fallback or publication. Inspected the next
helper's first branches: nonzero caller argument selects import08A2F6D8 with an
eight-record stack buffer; zero selects08A2F6E0. Both sampling APIs remain unbound.
Next: inspect the full input-update body and sample timing/backend requirements.
Details and limits: docs/system-preferences-review.md.

### Native controller-input read boundary — 2026-11-16

Inspected complete0891DCFC..0891E2BC body and SDK/pinned PPSSPP controller
sampling, read/peek, ring initialization and wait behavior. Added the complete
5C4-byte AOT unit, giving211 routines/217 wrappers under -ControllerInput.
Read-only observers preserve the old preference checkpoint at function entry.
Native code creates its176-byte frame and reaches sceCtrlReadBufferPositive
(1F803938): PC08A2F6D8 RA0891DE10 SP09FABDB0 UID109, eight-record stack buffer.
Predicted full CPU/RAM and untouched sample-buffer checks pass. No read HLE,
empty samples, substituted return or branch bypass was added. Object remains
unpublished; saved contexts, time16684 and deadlines16800/17684/41684 preserved.

First native attempt failed an expected stop-name assertion: framework resolves
this import to its symbol, while the check expected numeric NID text. Corrected
the assertion and separated stop/CPU/RAM failures; corrected run passes. Logs:
local/reports/controller-input-native-first.log, controller-input-native-final.log.
Earlier210 preference-only profile rebuilt with shared-check changes in
controller-input-preferences-regression.log. Utility/capacity/metadata/callback/
controller-config/preference service prerequisites pass; unchanged full audio
suite not rerun. No dependency, framework patch, interpreter/JIT or publication.
Next: sample queue, explicit input/timestamp source, shared sampling state and
controller wait/wakeup integration without skipping earlier timers. Later
analog/remap/repeat paths are compiled but not exercised. Scope and backend
requirements: docs/controller-input-review.md.

### Isolated controller sample buffer — 2026-11-16

Added ControllerSamples with64 historical records, explicit constructor seed,
at most63 unread after overflow, newest partial reads and non-consuming peeks.
Shared controller-config state controls future digital/analog samples. Supplied
64-bit sample times must advance; serialized PSP timestamps wrap at32 bits.
Prepared transfers are read-only and consumption rejects stale, cross-queue,
empty-wait and repeat plans. No HLE, guest writes, device source, timer or wait
delivery is attached; only fixture tests supply records. The initialization seed
is explicit reference policy, not a claim of observed PC input.

Focused warning-enabled tests pass for history/read behavior, overflow after200
appends, empty wait indication, atomic refusals, little-endian16-byte layout,
live sampling-mode HLE changes, configuration lifetime and timestamp boundaries.
First compilation failed because the new script lacked bundled-tool PATH for
the assembler; added scoped PATH setup/restoration. Logs:
local/reports/controller-samples-first.log, controller-samples-final.log,
controller-samples-native-regression.log. Final suite adds maximum64-bit time
and shared-state lifetime cases. Native211 rebuild passes all existing exact
CPU/RAM/context/timer checks and still stops at missing ReadBufferPositive.
Utility/capacity/metadata/callback/controller/preferences prerequisites pass;
unchanged full audio suite not rerun. No dependencies/framework patches/fallback
or publication. Next: timed sample source and controller wait/wakeup delivery,
then validated HLE publication (including PSP button masking/negative reads).
Review: docs/controller-samples-review.md.

### Bounded controller sampling-clock checkpoint — 2026-11-16

Added isolated ControllerSamplingClock using the existing diagnostic vblank
phase. Only an exact deadline plus explicit supplied input appends a sample;
early/late/duplicate/configuration/exhaustion refusals preserve clock and queue.
It advances no thread time, supplies no PC input and binds no game import.
Extended sample tests pass first-six-deadline, boundary, publication, mode,
retry/refusal and64-bit exhaustion checks. First run had an empty-read fixture
mistake; corrected seed consumption/non-consuming refusal probes and added
exception diagnostics. Final evidence: local/reports/controller-sampling-clock-final.log.
No native/audio rerun: neither includes the new isolated component. No new
dependency, fallback or publication. Stopped at this tested checkpoint to keep
the requested increment small. Next: event ownership and controller wait/wakeup
delivery. Details: docs/controller-samples-review.md.

### Controller deadline guard for idle scheduling — 2026-11-16

Added clock-owned resume_idle_before_sample using the existing ThreadServices
external deadline guard. Earlier thread timers may resume; equal/later timers
stop at the sample horizon. Other events take the earlier deadline; already-due
or exhausted clocks refuse. No sample or reader wakeup is fabricated. Native
host remains unchanged.

Real delay-service/idle-transition fixtures verify earlier timer resumption and
atomic equal/later/external/unknown-stop refusals with CPU/RAM, saved contexts,
pending wait, counters and sampling state checks. Initial fixture expected18110
instead of the existing delay policy's18010; corrected after inspecting bind_delay.
Sample and scheduling suites pass: local/reports/controller-scheduling-final.log.
Unchanged native/audio builds not rerun. No dependency, fallback or publication.
Saved a bounded checkpoint for the user's remaining usage. Next: safe sample
delivery and controller wait/wakeup ownership. Details: docs/controller-samples-review.md.

### Idle sample delivery and available-buffer HLE — 2026-11-17

Added bounded sample_idle_at_boundary for an unwound last-thread DelayThread
stop. Preflight validates owner CPU, pending wait, callback/interrupt permission,
ready/thread/timer states and external deadlines. Supplied exact-deadline input
appends one record and advances only idle time, retaining the original wait,
contexts, counters and deadlines. Earlier/equal timers or other events refuse;
no historical input is fabricated. Three samples within one wait then normal
owner-timer resumption pass. Twelve invalid-event cases preserve state.

Added separately bound ControllerReadServices for positive Read/Peek. Handlers
require shared buffer and explicit read-context permission, preflight requested
RAM span/count, serialize actual records with reference user-button mask, return
actual partial counts and commit consumption only on supported publication.
Peek preserves the read head. Empty reads stop explicitly with wait backend
unavailable; buffers, CPU and unread head stay untouched. Negative/latch APIs,
cycle costs, PC devices and controller wait/wakeup remain unimplemented. Native
game does not bind these new handlers or consume fixture seeds/samples.

Re-inspected pinned PPSSPP read/peek/wait/mask code; no reference code copied.
Warning-enabled suites pass exact CPU/RAM/byte layout, analog/masking, aliases,
partial/multiple records, end-of-RAM64-record peek, empty/context/size refusals,
mandatory dependencies and captured-state lifetime. Logs local/reports:
controller-delivery-first.log, controller-read-first.log,
controller-delivery-services-final.log, controller-delivery-native-final.log.
Native211/217 rebuild and all earlier CPU/RAM/context/timer checkpoints pass,
still missing ReadBufferPositive. Utility/capacity/metadata/callback/controller/
preference prerequisites pass; unchanged full audio suite not rerun. No new
framework patch, dependency, interpreter/JIT or publication. Next: distinct
controller wait kind and validated wait/wakeup ownership, simultaneous timer/
sample ordering and real input source. Review: docs/controller-delivery-review.md.

### Distinct controller read wait and timed reader wake — 2026-11-17

Added controller WaitKind and waiting_controller field; audited ThreadServices
current/ready selection, starts, timer state counts, handoffs and unrelated wake
guards. ControllerReadServices optionally owns the scheduler and retains one
empty-read request and full saved CPU. With a ready peer it stages the distinct
wait; actual switching occurs only after native unwind. No ready peer, invalid
context or another pending read refuses without a fake return or output.

After the peer stages an idle delay, one supplied sample at current virtual
time can publish one record and wake the reader with return1, preserving the
peer deadline/timer order. Validated wake checks retained owner/context/buffer,
IRQ/callback state and all thread/timer states before publication. No queued
record can be stolen by a second consuming read while wake is pending.

Native fixture executes read -> unwind -> peer -> idle delay -> sample16684 ->
reader wake/continuation. Exact CPU/RAM and masked bytes pass; peer stays delayed
until66010. Twelve wake refusals, five unsafe-stage cases, duplicate wake, stolen
sample prevention, WakeupThread credit isolation and semaphore wake isolation
pass. Initial wait-test compilation used a capturing lambda where the framework
requires a function pointer; fixed the fixture with an explicit active-fixture
pointer. No framework workaround. Evidence local/reports/controller-wait-first.log,
controller-wait-second.log, controller-wait-services-final.log and
controller-wait-native-final.log. Nine old scheduler suites pass in
controller-wait-scheduler-regression.log (some existing warnings in unchanged
files). Native211/217 rebuild and utility/capacity/metadata/callback/controller/
preference prerequisites pass; full unchanged audio suites not rerun.

Game backend remains disabled. Last-thread reads, running-thread wakes, multiple
readers/accumulated records, simultaneous events, negative/latch/cycle-cost APIs,
cancellation and PC input remain unsupported. No dependency, interpreter/JIT,
framework patch or publication. Next: simultaneous sample/timer ordering and
remaining event ownership before real input/native integration.
Review: docs/controller-wait-review.md.

### End-of-vblank phase correction and ordinary timer ties — 2026-11-17

Inspected pinned display event source, not just the Ctrl callback name. Found
DisplayFireVblankEnd calls __CtrlVblank; the start callback does not. The earlier
isolated clock had incorrectly reused display-start phase. Corrected it to the
reference818us blank interval after the existing diagnostic begin cadence:
first sample17502, then34185/50868/67552. Display16684 remains unchanged; the16800
timer precedes sampling. Project boot origin/rounding remain explicit policy,
not calibrated hardware timing. Updated fixture expectations and byte goldens.

Added a post-preflight callback to idle timer resumption, used by the clock to
commit a supplied sample immediately before equal-time ordinary timer expiry.
No guest code runs between them; existing timer FIFO/priority rules remain.
Pending controller readers still refuse this joint path because their priority
must participate in a separate transition. Earlier/later timers, earlier/equal
external events and invalid contexts/configuration refuse atomically.

Fifth focused suite passes sample-before-native-reader-continuation, multiple
timer FIFO/priority, duplicate refusal, twelve unsafe tie cases and preflight
callback ordering. It also checks display16684 and software timer16800 resume
without inserting input early. Earlier ring/read/wait suites pass corrected end
phase. The first draft passed old-phase tests; source inspection exposed that
conceptual error before commit and the timing was fixed. Logs local/reports:
controller-timer-ties-first.log, controller-timer-phase-first.log,
controller-timer-native-final.log, controller-timer-scheduler-regression.log.
Native211/217 and nine scheduler suites pass; unchanged old suites emit some
pre-existing warnings. Utility/capacity/metadata/callback/controller/preferences
prerequisites pass. Full unchanged audio suites not rerun. Game controller
backend stays disabled; no fixture input, new dependency, framework patch,
interpreter/JIT or publication. Next: joint controller-reader/timer wake priority,
remaining wait cases and real PC input. Review: docs/controller-timer-review.md.

### Joint reader/sample/timer priority transition — 2026-11-17

Added sample_and_resume_idle and a ThreadServices joint event transition. One
blocked reader plus all timers at the sample boundary share a ready-queue/priority
decision. The supplied record is published first and the reader's saved return
becomes1; a higher-priority timer may run first while the reader remains ready.
The peer's own delay may expire too. Equal-priority policy is explicitly reader
first, then existing timer FIFO; hardware parity for that policy is unproved.

Added allocation-free append/consume for an empty-buffer waiter, retaining the
record in historical storage and invalidating old plans. Pre-existing unread
records refuse. The clock/read service must share the same buffer. New preflight
checks owner/request context, all thread/timer/callback/IRQ states and earlier
external events before any publication. No guest body runs between sample and
scheduler commit. Multiple readers and unsupported event states still refuse.

Sixth fixture suite passes reader/timer/owner priority winners, equal-priority
policy, multiple timer FIFO and later higher-priority selection, no-expired-timer
events, native continuations, whole CPU/RAM and exact masked record bytes.
Twenty-three atomic-refusal cases and cross-buffer rejection pass. Review found
valid-but-altered retained address/count were not tied back to original argument
registers; tightened both old idle completion and joint publication, adding two
refusal cases to each. All six focused suites pass after this review.

Evidence local/reports/controller-joint-initial-regression.log,
controller-joint-first.log, controller-joint-services-final.log,
controller-joint-native-final.log and controller-joint-scheduler-regression.log.
Native211/217 and nine old scheduler suites pass (some unchanged-file warnings
in old suites). Existing utility/capacity/metadata/callback/controller/preferences
prerequisites pass; full unchanged audio suites not rerun. Game controller
backend remains disabled; no fixture game input, framework patch, dependency,
interpreter/JIT or publication. Next: last-thread empty reads, remaining event
ownership/wait cases and actual PC input. Review: docs/controller-joint-review.md.

### Opt-in last-thread controller read — 2026-11-22

Added allow_idle_controller/pending_idle_controller for a read with no ready
peer. Validated HLE staging retains original CPU/request, stops until native
unwind and creates no timeout/output. Other wait/handoff/clock/start paths guard
against overlapping pending modes. Default opt-in remains false in the game.

Idle timer resumption can now park the reader as a distinct controller waiter
and run earlier timers. The joint sample handler also accepts the staged reader
directly, publishing supplied data and arbitrating due timers using the existing
priority policy. Controller-only completion creates neither a timer order nor
a fake thread switch. Unknown/conflicting states and non-controller sample
callbacks refuse without partially consuming the request.

Seventh fixture suite passes no-peer wake/native continuation, equal-time
priorities/FIFO and an earlier16684/16800 event chain followed by sample17502.
Both peer delay requests survive at66694/66810. Whole CPU/RAM, supplied bytes,
saved contexts, counters and no-timer semantics pass. Twelve unsafe stages,
twenty event refusals, conflicting/unknown transitions and maximum timer serial
checks pass. First focused run passed. Logs local/reports:
controller-idle-initial-regression.log, controller-idle-read-first.log,
controller-idle-native-final.log, controller-idle-scheduler-regression.log.
All seven focused suites, nine old scheduler suites and native211/217 pass.
Existing prerequisites pass; old suites have some unchanged-file warnings.
Full unchanged audio suites not rerun. No input/backend enabled in game, new
dependency, framework patch, interpreter/JIT or publication. Next: real input
source and native startup binding; add other wait cases when actually needed.
Review: docs/controller-idle-read-review.md.

### Windows keyboard source and native input continuation — 2026-11-22

Added focused-window Win32 key-message source with explicit unavailable state
when inactive/closed, held-key reset on focus transitions and fixed PSP button/
analog mappings. Pure mapping/focus/release tests pass. UI automation verified
the standalone window's real message path: Cross4000, Right+Cross4020, J+K axes
0/255, then unavailable/closed. Trace local/keyboard-input-probe/keyboard-live.log.
Those automated keystrokes never entered the game. First window compilation
failed on ANSI cursor resource passed to wide API; corrected resource typing
and a warning. Initial hidden launch had no usable window; normal GUI launch
passed. Existing Win32 libraries suffice; no dependency download.

New ControllerRead211 profile consumes one explicit reference-style virtual
initialization record at16684 before sample17502. Original input calculations
complete, with whole CPU/RAM, stack, X negative-zero, Y zero, valid byte, FPR/
VFPU and timer/context checks. No live sample or keyboard record is manufactured.
New ControllerOptional213 and ControllerRoute215 add complete predicates/accessor
at0880CC74/1C,08926828/1C,08926844/C,08928AA0/1C. Three predicates execute;
the accessor's branch is still unexercised. All217 import wrappers remain.

An attempted constructor-finish draft wrongly expected absent optional objects.
Its precondition failed; inspection found system0, secondary08B14490, root0 and
additional08B16C30. Followed the actual nonzero-manager branch with original
code, keeping guest fields intact.215 now stops at08928ABC RA0891E410 SP09FABE60
UID109. Object publication is still pending; time16684 and deadlines16800/17684/
41684 remain unchanged. No constructor-completion claim is made.

Failed draft logs local/reports/controller-finish-first.log,
controller-finish-isolate.log, controller-finish-predicates.log. Successful:
controller-startup-first.log, controller-optional-first.log,
controller-route-final.log, controller-startup-regression.log. Keyboard final
build: keyboard-input-final.log. Seven controller suites and existing utility/
storage/metadata/callback prerequisites pass. Unchanged full audio/scheduler
suites not rerun; scheduler implementation unchanged this turn. Live Windows
polling is not yet wired into the game. No framework patch, interpreter/JIT,
assets in Git or publication. Next: actual manager getter/updater and sustained
source ownership/configuration integration. Review: docs/windows-input-startup-review.md.

### Sound manager getter and empty-list update — 2026-11-22

Inspected complete original routines08928ABC/10 and08928ACC/C0, including
return delay slots and the separate following loop boundary. Added reproducible
ControllerManager216 and ControllerManagerUpdate217 switches. The real root
08B16C30 returns manager08B17CC0; its actual active-record list is empty.
The original updater runs that empty path and returns without fabricated calls
or mutated guest fields. The earlier secondary getter08926844 now executes and
returns08B14490. Next stop08926FAC RA0891E428 SP09FABE60 UID109.

Independent whole CPU/RAM checks include all four updater stack saves, restored
registers, FPR/VFPU state, the getter entry and subsequent caller arguments.
Time16684, pending deadlines16800/17684/41684 and all saved contexts remain
unchanged. Existing startup/input/object checks also pass. Evidence:
local/reports/controller-manager-first.log and controller-manager-update-first.log.
Both builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. No shared runtime service
changed and no new compile/runtime failure occurred. Nonempty records/playback
remain untested. No interpreter/JIT, live key integration, framework patch,
game assets tracked or publication.

Inspected the next sound-state update's0x6D4-byte body and its first dependencies
0892F52C/08926D00; it is not yet in the corpus. Next: inspect those complete
helpers and predict the actual initial path. Review: docs/sound-manager-update-review.md.

### Sound-state update and empty-root selection — 2026-11-22

Added SoundStateUpdate218 with the complete original08926FAC/6D4 body and
SoundSelection219 with0892F52C/164. Checked return delay slots and excluded
the adjacent functions. The first run reached selection with actual input
08B14498 and root08ACA1B0=0. The stronger run executes the original empty-root
return, then calls the next helper08926D00 with secondary08B14490. No root,
record or return value was overwritten. Stop08926D00 RA08926FFC SP09FABE00
UID109; time16684 and deadlines16800/17684/41684 remain intact.

Independent whole CPU/RAM predictions cover the update's96-byte frame and
the selection helper's48-byte frame effects, preserved FPR/VFPU, all saved
registers, call arguments and earlier input/manager checkpoints. Read-only
entry hooks retain exact comparisons at each intermediate boundary. Both
native runs passed with utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. No new compile/runtime
failure occurred; no shared service/scheduler implementation changed. Logs:
local/reports/sound-state-update-first.log and sound-selection-first.log.

Inspected the next reconciliation helper08926D00/2AC and temporary-list
constructor08A28DCC/148. Even the zero-count constructor path allocates a
sentinel; next work needs real heap/allocation and cleanup predictions.
Neither is added yet. Active-record paths and audio playback remain untested;
live keyboard sampling remains separate. No interpreter/JIT, framework patch,
tracked game files or publication. Review: docs/sound-state-startup-review.md.

### Native reconciliation and temporary-list allocation — 2026-11-22

Added SoundReconcile220 (08926D00/2AC), retaining complete CPU/RAM predictions
for its80-byte frame, zero F20/F22, saved registers and actual zero-count list
request. It passed at08A28DCC RA08926D4C SP09FABDB0 UID109. Added
SoundTemporaryList221 (08A28DCC/148), which runs the real constructor, manager
lock/allocation-mode/16-byte allocation/restore/unlock chain. It creates sentinel
08B83BF0, initializes the stack list and reaches container routine08A2B480
RA08926D74 with the same SP/UID. Cleanup has not executed yet.

The first221 run failed because the read-only post-import checker assumed
only a controller read and rejected the real allocator mutex lock. Added
explicit pre/post checks of the two manager mutex imports: exact arguments,
return values, complete CPU/RAM and level/owner publication. Unexpected imports
still fail. Existing service handlers were not changed or replaced. Failure:
local/reports/sound-temporary-list-first.log; corrected native run:
sound-temporary-list-mutex.log. Reconciliation log: sound-reconcile-first.log.

Allocator verification independently predicts the front-split node, validates
the full heap partition, +16 used/-32 free bytes/+1 block, all old payloads,
restored allocation mode, new list fields and global write bounds. It checks
preserved registers/FPU/VFPU and defined next-call arguments. Caller-clobbered
integers/HI/LO and every allocator stack byte are not independently predicted;
the post-allocation result is explicitly bounded heap/ABI verification. Earlier
boundaries retain exact whole CPU/RAM checks. Added an exact upper-stack guard
to protect reconciliation's saved fields and older frames in the final run.

Both builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites before native execution.
Shared services/scheduler unchanged, so subsequent checker fixes rebuilt the
native executable only. Standalone checker compilation with all usual warnings
passed. Next: inspect the complete08A2B480 routine and its actual sentinel path,
then track the pending list's cleanup. No interpreter/JIT, live keyboard binding,
tracked game files or publication. Review: docs/sound-temporary-list-review.md.

Final native rebuild with the stricter caller-stack guard passed at the same
08A2B480 boundary. Exact constructor entry, both mutex publications, full heap
partition, old payloads, upper stack, write bounds, caller ABI/FPU/VFPU, all
saved contexts and time16684/deadlines16800/17684/41684 passed. Evidence:
local/reports/sound-temporary-list-final.log. Sentinel remains live pending
the original reconciliation/cleanup continuation.

### Native empty sound-container traversal — 2026-11-27

Added SoundContainer222 with complete08A2B480/22C, excluding its adjacent
accessor. The bounded real-allocation checkpoint now runs at container entry;
the continuation then uses a separate instruction-derived complete CPU/RAM
prediction. First run passed at08A2B368 RA08A2B4AC SP09FABD90 UID109, including
all six stack saves. Trace local/reports/sound-container-first.log.

Added SoundContainerLinks226 with complete getter08A2B368/8, presence query
08A2B370/70, setter08A2B3FC/8 and cursor reset08A2B45C/24. Actual distinct
sentinels08B14530/08B14540 have zero record links and the cursor starts zero.
Original code executes nine getters, two resets, one setter and one query,
then requests list cleanup08A28FBC RA08926F74 SP09FABDB0 UID109. Complete final
CPU/RAM and retained first-getter boundary passed, including nested frame
writes and restored registers. No container fields or branches were forced.
Trace local/reports/sound-container-links-first.log.

Existing allocator/mutex/old-payload/write-bound checks still pass before the
new continuation. Snapshotting there establishes a baseline after bounded ABI
verification; it does not independently predict allocator volatile registers.
The new exact RAM comparison permits no heap/global changes. All saved thread
contexts and time16684/deadlines16800/17684/41684 remain intact. Temporary
sentinel08B83BF0 is still allocated; cleanup has not executed.

Both builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Standalone checker headers
passed all usual warnings. No new compile/runtime failure occurred; shared
services and scheduler unchanged. Inspected cleanup08A28FBC/D0 and clear
08A28F14/A0, including the excluded loop08A28FB4. Cleanup depends on native
free08931530, not yet in the corpus. Next: inspect/add complete cleanup/free
dependencies and verify real sentinel release and heap restoration. Nonempty
records/playback remain unverified. No interpreter/JIT, live keyboard binding,
tracked game files or publication. Review: docs/sound-container-review.md.

### Native temporary-list cleanup and heap restoration — 2026-11-27

Added SoundListCleanup229 with complete clear08A28F14/A0, cleanup08A28FBC/D0
and free08931530/180. Verified boundaries/return delay slots and excluded
adjacent loop/function bodies. Original flag2 cleanup clears the empty list,
locks the manager, frees sentinel08B83BF0, unlocks, clears list+8 and leaves
the stack-list object in place. One actual allocation and one actual free;
neither service return nor guest data was fabricated.

Retained exact previous container checkpoint, then independently predicted
whole CPU/RAM at the free entry including cleanup/clear/lock frames, count/
owner/nesting counter and the actual free request. Existing exact mutex HLE
checks now cover both allocation and cleanup lock/unlock pairs. After the
real free/coalesce path, the full heap partition equals its original state:
all block addresses, sizes, used/free identities, byte totals and block count.
All old live payloads, upper caller stack and unrelated memory survived.
Write bounds permit only metadata, released sentinel/dead split header and
the worker's stack. Caller-clobbered integer/HI/LO state retains explicit ABI
scope; saved state and complete FPU/VFPU remain checked.

Reconciliation returns through its real epilogue. The outer sound-state update
runs its second container pass: six getters, one reset, one setter, no presence
query. Its separate complete CPU/RAM prediction passes through the original
float-constant setup to08A2B6B4 RA0892703C SP09FABE00 UID109. Time16684 and
deadlines16800/17684/41684 and all saved contexts remain intact. Evidence:
local/reports/sound-list-cleanup-first.log. No new native compile/runtime
failure. Two initial checker indentation warnings were fixed; standalone
headers now pass all usual warnings. Full build prerequisites passed utility/
storage/configuration/preferences, all seven controller suites and keyboard
state tests. No shared service/scheduler implementation changed.

Final review added exact restoration of the manager64-byte header and every
original block16-byte header; native rebuild checks those without repeating
unchanged shared suites. Next: complete08A2B6B4/64 on its actual zero cursor,
then follow the outer update. Nonempty deletion, invalid frees, repeated
gameplay cycles and playback remain unverified. No interpreter/JIT, live key
binding, tracked game files or publication. Review: docs/sound-list-cleanup-review.md.

Final native rebuild passed with exact manager/header byte restoration as well
as all earlier checks. Evidence: local/reports/sound-list-cleanup-final.log.

### Zero-cursor iteration and existing collection route — 2026-11-27

Added SoundRecordIteration230 with complete08A2B6B4/64, including return delay
slot and excluding the next function. Original zero-cursor branch returns0,
then the caller selects its third empty-container pass. Kept exact iterator
entry CPU/RAM and independently predicted its16-byte stack effect and caller
branch. Each of the three container passes now has its own snapshot/counts;
the second and third use six getters, one reset and one setter, with no query.
First run passed at08927A00 RA08927628 SP09FABE00 UID109.
Trace: local/reports/sound-record-iteration-first.log.

Added SoundCollectionRoute232 with complete predicate08927A00/28 and getter
08927A28/10. Actual root08B17D00 and object08B17D20 are initialized; original
code follows them without zeroing data or forcing absence. Exact predicate
entry, getter entry and final whole CPU/RAM predictions pass. Next stop
08927E20 RA08927640 SP09FABE00 UID109. Trace:
local/reports/sound-collection-route-first.log. No memory writes were allowed
from either accessor. Existing real cleanup/free, exact heap headers, old live
payloads, all saved contexts and time16684/deadlines16800/17684/41684 remain
checked and pass.

Both full builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Standalone checker headers
pass all usual warnings. No new compile/runtime failure occurred; shared
services/scheduler/framework unchanged. Inspected next collection update
08927E20/2F4 through08928110, excluding loop08928114. Its first call uses the
already compiled object-sync lock08931F54; the collection's real service effects
and further container helpers need explicit checks next. Nonzero-cursor records
and playback remain unverified. No interpreter/JIT, live keyboard binding,
tracked game files or publication. Review: docs/sound-record-iteration-review.md.

### Collection update, lightweight mutex and empty clear — 2026-11-27

Added SoundCollectionUpdate233 with complete08927E20/2F4, including return
delay slot and excluding loop08928114. Retained exact previous collection
entry. Original wrapper08931F54 dispatches type2 to existing method089323DC,
then the existing Kernel_Library host service locks collection UID2005.
Actual sync08B18500, workarea08B18518, ownerUID109. Independently predicted
all update/wrapper/method stack effects and complete CPU/RAM before/after
the import and at08A2BED0 RA08927E54 SP09FABDE0 UID109. Nesting count becomes1;
workarea count/owner becomes1/109. No object/descriptor/handler was replaced.
Trace local/reports/sound-collection-update-first.log.

Added SoundCollectionClear234 with complete08A2BED0/A0, excluding adjacent
loop08A2BF70. Actual third container08B18270 has sentinel08B182C0, zero record
link and zero count. Original empty clear runs and retains its persistent
sentinel. Exact clear-entry and final whole CPU/RAM checks include all four
stack saves, defined stores, restored registers and next container argument.
Next stop08A2C230 RA08927E5C SP09FABDE0 UID109. The collection mutex/nesting
remain held at1/109/1; its release is not yet verified. Trace:
local/reports/sound-collection-clear-first.log.

The collection import has a separate expected workarea/caller and complete
publication check; existing manager allocation/free mutex checks still require
their two balanced pairs. Unexpected imports still fail. Host PSP service
model and scheduler/framework unchanged, with no Windows mutex or parallel
guest execution introduced. Real temporary free, exact heap headers, old live
payloads, all saved contexts and time16684/deadlines16800/17684/41684 still pass.
Both full builds passed utility/storage/configuration/preferences, all seven
controller suites and keyboard-state prerequisites. Standalone checker headers
pass all usual warnings. No new native compile/runtime failure occurred.

Next: inspect/add complete container update08A2C230/C8 through08A2C2F4, excluding
loop08A2C2F8, then follow remaining collection work and verify lock release.
Nonempty removals, contention and playback remain unverified. No interpreter/
JIT, live keyboard binding, tracked game files or publication. Review:
docs/sound-collection-update-review.md.

### Empty collection pruning, unlock and controller publication — 2026-11-27

Added SoundCollectionPrune235 with complete08A2C230/C8. Actual first container
has a sentinel with zero record link/count. Original empty prune returns
without a free. Exact retained entry and final whole CPU/RAM cover its four
stack saves, restored registers and next getter argument. Passed at08A2BEA0
RA08927E64 SP09FABDE0 UID109; log sound-collection-prune-first.log under
local/reports/.

Added SoundCollectionSweep238 with complete first getter08A2BEA0/18, third
prune08A2C5B0/C8 and second prune08A2C680/C8. Confirmed delay slots and excluded
adjacent loops. Actual remaining pairs08B18270/08B182C0 and08B17FE0/08B18030
are sentinel-only with zero counts. Original getter returns0 and caller takes
its empty branches in the observed order. Exact getter entry and final CPU/RAM
passed at08A2BEB8 RA08927F78 SP09FABDE0 UID109. No active record was freed.
Trace local/reports/sound-collection-sweep-first.log.

Added SoundCollectionFinish239 with complete second getter08A2BEB8/18. It
returns the actual zero link, allowing the original collection update to call
its existing unlock wrapper/method and Kernel_Library service. Independent
complete CPU/RAM checks cover unlock entry/publication, lock-stack effects,
object nesting decrement and the inspected collection/sound-state/controller
epilogues. Expected register restoration reads the predicted stack image, not
an observed final result. Guarded actual neutral input selects the original
controller tail; no shortcut, return or global write is performed by the host.

The collection workarea count/owner and object nesting return to0. Native
controller initialization completes and original store0891E678 publishes
08B83B70 to08AC9CD8. Worker reaches0891EAD0 RA089329B0 SP09FABEA0 UID109.
Complete final CPU/RAM, balanced collection lock/unlock, prior real temporary
free, exact heap headers, old payloads, all saved contexts and time16684/
deadlines16800/17684/41684 passed. Trace:
local/reports/sound-collection-finish-first.log. Earlier held-lock profiles
retain their zero-global expectations; only Finish expects publication.

All three full builds passed utility/storage/configuration/preferences, all
seven controller suites and keyboard-state prerequisites. Standalone headers
pass all usual warnings. No new native compile/runtime failure occurred;
shared services/scheduler/framework unchanged. Nonempty deletion, contention,
repeated gameplay and live-input behavior remain unverified. No interpreter/
JIT, live keyboard binding, tracked game files or publication. Next: inspect
complete0891EAD0 and its own lifetime/allocation contracts; only its opening
instructions were read here. Review: docs/sound-collection-prune-review.md.

### Next object allocation, constructor and configuration entry — 2026-11-27

Added NextObjectConstruct241 with complete initializer0891EAD0/B0 and
constructor0891E724/44. Retained exact collection/controller publication
checkpoint at initializer entry, then isolated the new phase's service/call
counts. Actual old global08AC9CE4=0 selects first-start path; no field was
zeroed to skip destruction. Original manager lock/mode/request160/restore/
unlock chain allocates08B83BF0. Before constructor execution, independently
predicted front allocation, full heap partition, +160 used/-176 free/+1 block,
old block identities/payloads, upper caller stack and allocation ABI passed.
Allocator volatile integers/HI/LO retain explicit bounded ABI scope.

Constructor independently predicts zero word+48, exact fill+4C..+8F, flags
+90=0/+91=1, return registers and stack. Other new payload bytes retain their
actual allocator values. Original caller publishes08B83BF0 to08AC9CE4.
Exact complete CPU/main-RAM passed at0891EA0C RA0891EB60 SP09FABE80 UID109.
Evidence local/reports/next-object-construct-first.log.

Added NextObjectConfigure242 with complete0891EA0C/C4. Exact configuration
entry retained; original three stack saves and first call passed at08A0E960
RA0891EA24 SP09FABE70 UID109. Evidence:
local/reports/next-object-configure-first.log. Controller publication, previous
heap/mutex proofs, all saved contexts and time16684/deadlines16800/17684/41684
remain intact. Both full builds passed utility/storage/configuration/preferences,
all seven controller suites and keyboard-state prerequisites. Standalone headers
pass all usual warnings. No new native compile/runtime failure; shared
services/scheduler/framework files unchanged. Existing external src/elf32.cpp
modification was observed and left intact at framework commitf6e7d41.

Inspected opening08A0E960: first-init branch calls08A2F698, GE NIDE47E40E4.
Pinned NID registry and primary PPSSPP source identify sceGeEdramGetAddr.
Import has not executed yet. No handler found in case-insensitive searches
of framework src/include and scripts; VRAM/EDRAM storage/alias code does exist
in GuestMemory and needs an actual compatibility audit. These checks cover
main RAM, not VRAM. 480x272 buffer arguments in later configuration suggest
a graphics path; construction does not establish rendering support.

Next: complete08A0E960/actual global flag inspection and GE/EDRAM/backend audit
before adding graphics services. Replacement/deletion, allocation failure,
graphics setup, contention and live-input behavior remain unverified. No
interpreter/JIT, live keyboard binding, tracked game files or publication.
Review: docs/next-object-review.md.

### GE startup, backed EDRAM query and renderer-source assessment — 2026-11-27

Added GeInit243 with complete08A0E960/13C including error tails throughEA98
and excluding next functionEA9C. Actual flag08AF6180=0 selects first-init
path. Exact five saved registers, complete CPU/main-RAM/VRAM and retained
configuration entry pass at missing sceGeEdramGetAddr: PC08A2F698 RA08A0E998
SP09FABE40 UID109. Expected-unbound receipt local/reports/ge-init-first.log.
No initialized flag, callback or completion was supplied.

Added GeEdramQuery profile using the same243 routines and217 wrappers, binding
only E47E40E4 to the existing backed GuestMemory EDRAM address04000000 after
validating its full2MiB backing. Native query entry/publication changes onlyv0;
original guest delay slot stores the returned address at08AF6194. Exact whole
CPU/main-RAM/VRAM passes at next untranslated08A0FF1C RA08A0E9A0, same SP/UID.
Graphics flag stays0. Receipt local/reports/ge-edram-query-first.log.

New standalone EDRAM tests pass actual AOT mirrored-boundary stores, physical/
cached/uncached alias reads, repeated queries, binding lifetime, exact CPU/RAM/
VRAM retention and explicitly unbound GE enqueue. Query owns no renderer,
callback/list state or fake success/completion. Timing remains diagnostic;
no PSP cycle-charge claim. Evidence local/reports/ge-edram-tests-first.log.
Both native builds passed earlier utility/storage/controller prerequisites;
query build also reruns the new suite. Standalone full checker headers compile
with and without query macro under all usual warnings. No new native compile/
runtime failure; the first missing-import stop is an expected tested boundary.

Inspected actual GU service sequence and cross-checked PSPSDK sceGuInit and
pinned PPSSPP GE reference. After address/reset, this binary needs event flags,
GE callback registration, enqueue, list/draw sync and error cleanup. These
remain unbound in FFIV; no GE command has executed. CPU stays AOT with no
interpreter/JIT fallback. Next helper's opening resets GU globals/dimensions;
complete body remains to be inspected and recompiled.

Core audit found memory/EDRAM and NID labels but no general GE renderer. Wider
repository audit found substantial candidate support in profiles/vcs: GE HLE
and async list/callback state in vcs_profile.cpp, software primitive rendering,
DX12 backend, actual sprite/scissor/blend assertions and a DX12 draw probe.
Root/profile docs place this in the VCS ULUS10160 profile with VS2022/DX12
build requirements. This is source/documentation evidence, not a new VCS run or
FFIV rendering validation. Game config/Project2DFX/overlay/camera dependencies,
scheduler ownership and state-command coverage require isolation and tests.
No VCS implementation/assets or reference implementation source was imported.

Next: complete native GU reset, then actual event-flag/callback contracts;
separately test the reusable GE/primitive interfaces before backend selection.
Current main-RAM/VRAM checks, earlier heap/free/mutex/object proofs, saved
contexts and time16684/deadlines16800/17684/41684 all pass. No framework patch,
new tools installed, live input binding, tracked game files or publication.
Review and primary sources: docs/ge-startup-review.md.

## 2026-11-27 — native GU reset and retained event-flag creation

Added complete original GU reset 08A0FF1C/10C, including its return delay slot,
for 244 manual AOT units/217 import wrappers. -GuStateReset passed exact entry
and final CPU/main-RAM/VRAM checks at unbound CreateEventFlag, PC08A2F7D8,
RA08A0E9B8, SP09FABE40, UID109. Actual signed loop writes five context records;
reserved holes and backed EDRAM pointer stay intact. Evidence:
local/reports/gu-state-reset-first.log.

New EventFlagCreationServices retains name/attributes/initial/current bits and
zero waiters, with distinct IDs in this host's unused diagnostic 6000..6FFF
range. Only attrs0/200 and null options supported. Unsupported input stops
atomically; no fake kernel result or signaling. Name truncation/mapped alias,
patterns, full CPU/main-RAM/VRAM, object/UID preservation on refusal, lifetime
and explicitly unbound wait pass. First standalone compile failed on an absent
write_c_string helper and mixed-type auto declaration in tests; corrected tests
pass (event-flag-create-tests-first/fixed.log). Creation behavior independently
checked against pinned PPSSPP primary source; no code copied/linked.

-GuEventFlagCreate passed full native run and prior prerequisite suites. Game
requests SceGuSignal attr200 bits1 options0; retained object UID6000 is returned.
Original AOT caller stores UID08AF617C and builds its four-word stack callback
descriptor. Stops at unbound GE SetCallback A4FC06A4, PC08A2F670 RA08A0E9F4,
same SP/UID. Full CPU/main-RAM/VRAM and service counts match. Evidence:
local/reports/gu-event-flag-create-first.log. Initialization flag stays zero;
no GE command/completion/rendering supplied. Time16684 and deadlines
16800/17684/41684, earlier allocator/mutex/controller proofs preserved.

Direct header checks initially exposed reliance on parent's iostream include;
added explicit include and checks pass with/without service macros. No native
compile/runtime failure. Git diff whitespace check and tracked-asset audit pass.
No framework files changed, no new tools or publishing. Interpreter/JIT remains
absent; GPU/services remain PSP compatibility work. Wait/set/clear/poll/delete
flags and GE callback registration/signaling are not implemented. Next: inspect
signal/finish guest callback bodies and retain/test GE callback state against
actual execution/scheduling requirements, then assess command/backend reuse.
Full review: docs/gu-state-reset-review.md.

## 2026-11-27 — idle GE callback registry and first list submission

Inspected the actual signal/finish bodies at08A0FE68/80 and08A0FEE8/34.
Signal records a token in its ring, increments counter, optionally invokes the
user handler and calls SetEventFlag(bits1). Finish optionally invokes its user
handler. Both still need translation and scheduled interrupt-context tests;
no callback delivery is enabled. Inspected pinned PPSSPP sceGeSetCallback and
local VCS callback records/dispatch plus framework provenance. No source copied.

New GeCallbackServices binds only idle SetCallback: checked/aligned descriptor,
retained four-word copy, lowest unused of16 slots. Slot0 is the first valid ID.
Unsupported descriptor/entry/capacity stops atomically rather than inventing
complete PSP errors. Enqueue/sync/unset/delivery remain unbound. Test-GeCallbacks
passes snapshots after guest edits, aliases/null handlers,16 IDs, atomic refusal,
full CPU/main-RAM/VRAM, lifetime and unbound enqueue. Evidence:
local/reports/ge-callback-tests-first.log. Headers pass all usual warning flags
with/without macros; no compile/runtime failure in this increment.

-GuCallbacks full build/run passed with244 AOT routines/217 wrappers, same
pinned framework and private-input hash checks. Original game stores callback
ID0 at08AF61A0 and calls enqueue with list08AB50A0, stall0, callbackFFFFFFFF,
options0. Exact CPU/main-RAM/VRAM and callback service entry/return match at
unbound enqueue AB49E76A PC08A2F678 RA08A0EA18 SP09FABE40 UID109. Initialization
flag remains0. All earlier heap/object/worker checks and prerequisite suites
pass. Time16684/deadlines16800/17684/41684 unchanged. Evidence:
local/reports/gu-callback-first.log. No graphics completion supplied.

Static private-ELF list inspection finds212 words through END at08AB53EC,
with FINISH08AB53E8 and many preceding state settings; data is not CPU code.
This list uses callback ID-1, so its own processing does not request callbacks.
Next: implement/test GE state effects, list lifecycle and synchronization for
this initialization list while keeping unsupported commands explicit; assess
VCS command/backend reuse. No list executed or rendered. CPU remains AOT with
no interpreter/JIT fallback; PSP GPU/services still require compatibility work.
No framework changes, tools installed, tracked game files or publishing.
Review and sources: docs/ge-callback-review.md.

## 2026-11-27 — process initial GE state list, reach ListSync

Implemented independent bounded GeStateListServices after inspecting actual
VCS execute_ge_list/update_ge_transform_state and pinned PPSSPP command enum,
software matrix/palette/texture operations and GPUCommon END/address handling.
No source copied/linked. VCS default register retention alone does not prove
streaming state semantics, so the new frontend explicitly processes matrix
writes and masks/increments cursors. Unwritten fields remain unknown. Explicit
cold diagnostic BASE/OFFSET0 policy; no claim of measured power-on defaults.

Supports ordinary config, address and matrix writes, zero-block palette load,
empty texture-cache flush/sync, and adjacent zero-token FINISH/END. Real work
commits register state and a retained completed list before returning an ID.
No fake unprocessed completion. Synchronous diagnostic policy, no GPU cycle
charge or queue scheduling modeled. Transactional refusal is intentionally
stricter than hardware prefix execution. Drawing, transfers, SIGNAL/control
flow, nonempty palette loads, reserved matrix indices, stalls, callbacks and
options remain unsupported; ListSync/DrawSync remain unbound.

Test-GeStateList passes nonzero config/address effects, matrix bit patterns,
identical streaming writes, preserved nonzero tails, number masks/last valid
slots/nonwrapping cursors, terminal pair and lifecycle, empty palette/cache
operations, aliases/distinct IDs, full CPU(main/FPU/VFPU)/RAM/VRAM, atomic bad
command/argument/range/budget/capacity refusals, lifetime and unbound sync.
Evidence: ge-state-list-tests-first.log and ge-state-list-tests-boundaries.log.
A full build first failed before game-probe generation because overlapping
test builds targeted the same executable and the Windows linker could not
replace an in-use output (gu-state-list-first.log). Reran sequentially; all
prerequisites, generation, compilation and native execution then passed.

-GuStateList still244 AOT routines/217 wrappers. Real initialization list
08AB50A0 consumed212 words, FINISH08AB53E8/END08AB53EC, nextPC08AB53F0. Checked
212 distinct command images, five advanced matrix cursors/first writes with
unknown tails preserved, zero derived addresses and empty cache/palette ops.
Service entry/return and final full CPU/main-RAM/VRAM passed. Original AOT
caller stores ID35000000 at08AF6198 then reaches unbound ListSync03444EB4,
PC08A2F650 RA08A0EA30 SP09FABE40 UID109, mode0. Init flag remains0. Earlier
heap/object/worker proofs and time16684/deadlines16800/17684/41684 unchanged.
Evidence: local/reports/gu-state-list-retry.log. No native runtime failure.
Headers compile with/without macros; whitespace and tracked-asset audits pass.

Next: state-derived ListSync/DrawSync contracts with explicit timing/scheduling
policy; then later command/renderer coverage and callback delivery. PPSSPP's
service-cycle charges are approximate reference policy, not hardware timing
measurements. CPU stays AOT with no interpreter/JIT fallback. GE words are
interpreted hardware commands by a narrow compatibility frontend, with no
renderer. No framework changes, tools installed, tracked game files or publish.
Full review and sources: docs/ge-state-list-review.md.

## 2026-11-27 — small completed-list synchronization contract checkpoint

Added read-only completed_sync_result beside GeStateListServices. Requires an
explicit DiagnosticSynchronousNoCharge policy and an actually retained processed
FINISH/END list. Wait mode0 requires dispatch-enabled/non-interrupt context;
poll mode1 does not wait. Unknown timing, mode/ID, unsafe wait context and
incomplete records refuse atomically with result output unchanged. No active
list waiting or PSP error-code behavior claimed. Independently checked actual
pinned GPUCommon::ListSync mode/context branches; no source copied.

Full Test-GeStateList passes, including real synthetic list processing before
contract calls, completed wait/poll, eight refusals, non-waitable-context polling
and exact CPU/main-RAM/VRAM/retained state preservation. Receipt:
local/reports/ge-completed-sync-contract.log. No compile/runtime failure.
This helper remains unbound to game HLE. Native corpus/stop and timing unchanged;
no full native rebuild for this helper-only change. Next: check actual worker
wait context and selected diagnostic timing policy, then bind and verify native
continuation to DrawSync. Current last native receipt gu-state-list-retry.log.
No publishing, framework changes, new tools, tracked game files or CPU fallback.

## 2026-11-27 — narrow native ListSync continuation to DrawSync

-GuListSync enables the completed-list helper at the actual worker call site.
Passed through actual ThreadServices pointer from next-object checks. Requires
started/current109, PC08A2F650 RA08A0EA30 SP09FABE40, no pending handoff/idle,
and existing interrupt-enabled safe-call guard. Profile has no general dispatch
suspension or interrupt delivery. Explicit DiagnosticSynchronousNoCharge timing;
no measured cycles, timer movement or active-list waiting claimed. Table/counter
retained independently of observer lifetime. Only v0 and host counter change.

Full build/run and prerequisite suites passed, including all completed-list
contract tests. Original AOT continuation reaches unbound DrawSyncB287BD61,
PC08A2F680 RA08A0EA38, mode0, same SP/UID. Entry/return/final complete CPU,
main-RAM and VRAM match; exactly one contract call. Retained list/register,
earlier heap/object/worker proofs and time16684/deadlines16800/17684/41684
preserved. Initialization flag remains0. Evidence:
local/reports/gu-list-sync-first.log. Headers pass with/without macros; no new
compile/runtime failure. Corpus stays244 AOT routines/217 import wrappers.

Next: state-derived DrawSync, then verify original initialization return and
next native dependency. General queued GPU execution, rendering, interrupt
callbacks and hardware timing remain unsupported. CPU has no interpreter/JIT
fallback. No framework changes, new tools, tracked game files or publication.
Review: docs/ge-state-list-review.md, narrow native ListSync section.

## 2026-11-27 — bounded DrawSync retires list; native GU initialization returns

Added completed_draw_sync contract after inspecting pinned GPUCommon DrawSync:
wait mode0 validates all lists/context/timing then retires completed slots;
poll mode1 preserves slots. Retired records kept as history but ListSync refuses
their IDs. No ID recycling yet (16-submission diagnostic limit). Validation is
atomic across multiple lists. Empty idle queue supported. No constant-success
handler, active work wait, renderer or hardware timing claim.

Expanded Test-GeStateList passes actual synthetic list processing, poll/wait,
two-list retirement, incomplete sibling refusal, timing/mode/context refusal,
retired-ID refusal, empty idle queue and preserved registers/full CPU/RAM/VRAM.
First standalone compile had misleading-indentation warnings on two test lines;
fixed formatting before full build, which reruns the suite without warnings.
Evidence: ge-draw-sync-contract.log and gu-draw-sync-first.log.

-GuDrawSync native binding requires actual worker109/safe-call guard and known
PC08A2F680 RA08A0EA38 SP09FABE40. Explicit synchronous no-cycle-charge policy.
Full build/run passed original marker store08AF6180=1, GU return0, restored
callee registers/stack and original caller arguments, then missing helper
08A0EA9C RA0891EA3C SP09FABE70 UID109. Exact service entry/return/final CPU,
main-RAM/VRAM, list retirement and earlier heap/object/worker checks passed.
Time16684/deadlines16800/17684/41684 unchanged. 244 AOT routines/217 wrappers.
No native compilation/runtime failure. Header/whitespace/asset audits passed.

GU marker means completion of this state-only initialization path, not rendered
graphics. Next inspect/recompile08A0EA9C and actual command-buffer requirements.
No general queued GPU timing, callback delivery, drawing, transfers or display
presentation added. CPU AOT with no interpreter/JIT fallback. No framework
changes, installed tools, tracked game assets or publishing. Review and primary
source: docs/ge-draw-sync-review.md.

## 2026-11-27 — native command-buffer context start

-GuListStart adds complete08A0EA9C/268 throughED00 (nextED04 excluded):245 AOT
routines/217 wrappers. Actual context0, buffer08AFE340, capacity1000. Native
context linking, cached alias48AFE340, seven stack saves includingFPR20 and two
balanced interrupt pairs verified at every service entry/return with full CPU,
main-RAM/VRAM and enabled-state checks. Aligned cache-line path emits no padding.
Game reaches enqueue list=stall48AFE340 callback0 opts08AB53F0; existing handler
explicitly refuses. PC08A2F678 RA08A0EC70 SP09FABE40 UID109. Retired initialization
list, registers and IDs preserved; refused count1. All earlier checks/prerequisites
pass. Receipt local/reports/gu-list-start-first.log. No new compile/runtime failure.
Inspected actual current PSPSDK start/header and pinned GPUCommon enqueue as
behavior references; binary differences remain authoritative. No code copied.
Next retain a truly stalled list without executing/completing it, after checked
callback/options contracts. No framework change, assets tracked or publishing.
Review docs/gu-list-start-review.md.

## 2026-11-27 — retained initial stall and first native command-buffer writes

Added checked initially-stalled enqueue after native GU list-start entry. Requires
mapped/aligned start=stall aliases, existing callback slot, size16/context0
options and mapped aligned1..32-entry32-byte stack array. Duplicate active
buffer/stack and capacity refuse atomically; rejecting shared pre-start stacks
is a documented diagnostic restriction. Canonical PC equals stall, zero words,
not finished/completed/retired; callback/opts/stack retained. No command fetch,
stack/context write, callback invocation, timer charge or fabricated completion.
Both sync helpers reject incomplete work. New Test-GeStalledList passes actual
synthetic predecessor/retirement, real callback registration, cached-slot handler
replacement, alias normalization, deliberately unsupported unfetched first word,
metadata, blocked sync, atomic refusal and full CPU/RAM/VRAM/register/callback
preservation. Receipt ge-stalled-list-tests-first.log. Actual framework handler
replacement/cache code and primary SDK GE/options/stack layout inspected.

-GuStalledEnqueue full native passed atF208 RA08A0EC14 SP09FABE40 UID109; actual
options16/0/32/08AF66C8 and new ID35000001 retained. Original caller stores ID at
08AF6198. CPU/main-RAM/VRAM and all earlier proofs passed; still245 AOT routines.
Receipt local/reports/gu-stalled-enqueue-first.log.

-GuDither adds complete08A0F208/12C throughF330 (nextF334 excluded), now246 AOT
routines/217 wrappers. Original leaf reads real private4x4 matrix, emits four
E2..E5 command words through48AFE340 and advances write pointer16 bytes. No data
or commands supplied by host. Initial strict check reached right boundary but
failed v0 prediction(C00 vs actualC10): independent formula omitted the third
row's second nibble. Original OR instructionsF2C8/CC confirmed it; corrected
expected formula pack(row2)&FFF0. Generated game code and all memory already
matched and were unchanged. Read-only mismatch diagnostics retained. First ad
hoc diagnostic lacked storage-root env and stopped earlier; reran configured.
Receipts gu-dither-first.log and gu-dither-diagnostic-configured.log.

Corrected full reproducible build/run passes nativeF334 RA08A0EC20 SP09FABE40
UID109, args16/16. Complete CPU/main-RAM/VRAM, four word stores/pointer advance,
all interrupt boundaries, earlier heap/object/worker checks and prerequisites
pass. New list still zero executed words at original stall; original retired
initialization list/GE registers preserved. Time16684/deadlines16800/17684/41684
unchanged. Receipt local/reports/gu-dither-corrected.log. Headers with/without
macros, whitespace and tracked-asset checks pass. No new framework change,
installed tool, tracked game files or publication. CPU remains AOT; no CPU
interpreter/JIT fallback. GPU/service compatibility still lacks rendering,
stall advancement and callback delivery. Next native patch-division/default
writers, then real stall-update execution. Review docs/gu-list-start-review.md.

## 2026-11-27 — remaining GU first-start defaults and native return

-GuDefaults adds full F334/2C,F360/28,F388/2C,F3B4/44:250 AOT units/217 wrappers.
Native patch division/material/specular/texture-scale entries each match full
CPU/main-RAM/VRAM prediction; five additional words plus three original tail
framebuffer words bring buffer to12 commands/48 bytes. GU first-start flag and
context dimensions updated by original code, saved registers/FPR20/stack restored.
Caller vector load/store and scalar-zero store update worker first16 bytes;
full final FPU/VFPU/integer CPU/RAM/VRAM passes at0891E7E4 RA0891EA5C SP09FABE70,
UID109. GPU remains initially stalled, zero commands fetched/completed. Earlier
heap/object/worker/timer proofs unchanged. Prerequisites/full build pass; no new
compile/runtime failure. Receipt gu-defaults-first.log. Next actual object
setup body configures draw/display/depth buffers and viewport; inspect its
real command outputs. No new hardware HLE, framework changes, assets or publish.

## 2026-11-27 — native draw/display buffers reach real display-mode service

-GuBuffers adds0891E7E4/124,F0F0/118,F578/74,EF4C/DC:254 AOT units/217 wrappers.
Full entries/final CPU/main-RAM/VRAM match, including multiplyHI/LO22000, stack
frames, three new buffer commands, five context defaults and automatic depth
88000. Stalled buffer now15 words/60 bytes; GPU registers/queue remain unchanged,
VRAM untouched. Missing display-mode0E20F177 PC08A2F6A0 RA08A0EFC4 SP09FABE30,
UID109 args0/480/272. Prerequisites and earlier proofs pass; no native compile/
runtime failure. Initial header-only checks warned about two independent
statements' indentation; corrected before full build. Receipt gu-buffers-first.log.
Inspected pinned sceDisplaySetMode source: success waits for vblank, so instant
zero would be wrong. Next real mode state/timed wait, with earlier deadlines
preserved. No HLE success, renderer, framework changes, assets or publishing.
Review docs/gu-buffer-review.md.

## 2026-11-27 — display-mode configuration retains real vblank wait

Added exact idle timed-HLE-result preflight/staging to ThreadServices, using
existing validated idle timer engine. No DelayThread duration rounding, no
clock jump. Mode service validates0/480/272, retains mode and owner/deadline/
resumePC; result remains staged until actual scheduler selection. Completion
requires matching saved continuation at/afterdeadline; no premature success.
Uses generic timed-result representation, not complete PSP wait-type reporting.

Standalone tests pass full CPU/main-RAM/VRAM, scheduling refusals, earlier16800
selection before external17502/display33367, external-event guard, isolated
owner completion at33367 and no duplicate completion. First compile warned one
independent statement's indentation, fixed before full build. Full prerequisites
and -GuDisplayWait native build pass, same254 AOT routines/217 wrappers. Actual
LCD mode retained and native wait staged atPC/RA08A0EFC4 SP09FABE30 UID109;
requests1/completions0, timer33367. Time16684 unchanged; SoundMain16800/input17502/
main17684/DevModule41684 remain earlier/later as appropriate. Only owner context
updated; all other saved CPU contexts/main-RAM/VRAM and earlier proofs pass.
Receipt gu-display-wait-first.log. No native compile/runtime failure.
Next commit wait and run earlier native SoundMain polls through timer arbiter.
No renderer, framebuffer submission, GPU stall advancement, CPU fallback,
framework changes, game assets or publication. Review docs/display-mode-review.md.

## 2026-11-27 — display wait commits; native SoundMain reaches contended COModule gate

-GuDisplayAudio commits the actual display-owner timed wait via existing idle
arbiter: current109 parks until33367 and original SoundMain106 resumes at16800,
before input17502. Display mode remains pending/incomplete. Corpus stays254.
First attempt wrongly expected four old idle polls; actual native control flow
instead requests semaphore4000. No fake signal/release or forced old path added.
Receipt gu-display-audio-first.log. Follow-up lock observer initially filtered
parent08B0A570 rather than actual lock subobject08B0A5E0; corrected filter reads
actual argument's semaphore member, with no game/service behavior change.
Trace-mode attempts stopped at earlier constructor-observation guards and were
not evidence for this phase. Normal diagnostic replay passed after the filter
correction: gu-display-audio-checked.log.

Observed actual semaphore name COModule,count0. Independent local lock model
at08932194 predicts16-byte frame/two saves/arguments and full final CPU/main-RAM/
VRAM at WaitSema08A2F808 RA089321B4 SP09FC3E50, args4000/1/0. Prior SoundMain
caller writes are bounded to its own stack; no other RAM or VRAM changes. No
claim of independent prediction for every intermediate caller volatile register.
Scheduler currently refuses semaphore wait with no ready peer, so no waiter/block
count is committed. Native SoundMain stops at this explicit unsupported boundary;
resource count/waiters unchanged. This is the identified missing functionality.

Display worker really waits33367; currenttime16800, main/storage17684 and
DevModule41684 preserved; input17502 untouched/no sample manufactured. All saved
contexts and retired/stalled GE records/registers preserved; zero GPU commands
fetched past stall. One real timer selection, serial/delay/expiry/handoff deltas
checked. Display tests also cover expired/zero/duplicate timer orders, inconsistent
ready flags, disabled multiple timers and peer callbacks. Next idle-semaphore
park/wake plus input-event delivery before later deadlines. No render, framebuffer
presentation, CPU interpreter/JIT fallback, framework changes, assets or publish.

Final full reproducible -GuDisplayAudio rebuild/run passes all prerequisite
suites and exact native contention boundary, with one timer-serial/delay/expiry/
handoff increment and unchanged semaphore waiter/block state. Evidence:
local/reports/gu-display-audio-final.log. Default header and whitespace checks
pass, and tracked-asset audit is empty. Initial audio expectation/filter failures
were checker assumptions; no native game instructions, fake semaphore tokens
or service completion results were changed to make this checkpoint pass.

## 2026-11-27 — idle semaphore queue/park/real wake

ThreadServices now has opt-in pending idle semaphore record and common safe
preflight. WaitSema queues the original waiter without token/time advancement;
idle timer arbiter can park it on its exact resource and select a real due peer.
Other scheduling paths reject unconsumed semaphore state. Existing SignalSema
FIFO/priority path grants the token only after a real signal. No semaphore
timer, fake release, timeout/cancel or callback support added.

Standalone test passes actual synthetic semaphore creation, queue, external
horizon refusal, timer park17684 with display33367 preserved, actual signal and
priority resume with full saved CPU/RAM/VRAM. Eight atomic refusals and corrupt
resource commit guard pass. Added follow-up earlier FIFO waiter case for next
full run. Initial test warnings (existing name-parser indentation and fixture
aggregate initialization) corrected before full build. Receipt idle-semaphore-
tests-first.log and gu-idle-semaphore-first.log.

Native -GuIdleSemaphore full build/prerequisites pass, same254/217 corpus.
Actual SoundMain wait saved atPC/RA089321B4 SP09FC3E50 UID106, COModule4000 queue
appended once/count0/block+1. No critical-section execution, no token. Input17502
prevents timer jump to17684; time16800 unchanged. Display33367 and loader41684,
saved contexts, all main-RAM/VRAM and stalled GPU records preserved. No new
native compile/runtime failure. Next explicitly neutral sampling test at17502,
then real timer selection, while keeping live input support separate.
Review docs/idle-semaphore-review.md. No framework/assets/publishing change.

## 2026-11-27 — explicit neutral input and main-thread timer selection

-GuNeutralInput passes the full reproducible build and native checks (254 AOT
routines / 217 wrappers). An explicitly declared neutral test source supplies
buttons0/axes128 at17502. This is a deterministic test scenario, not live input.
The idle sampler preserves pending semaphore state, exact CPU/RAM/VRAM, and
all thread timers. It then parks SoundMain on COModule4000 and selects Main100
at17684 with its actual missing-metadata result80010002 and saved PC088FE8D4.
No native main continuation executed in this checkpoint. Display33367,
DevModule41684, semaphore count0/queue and stalled GE state remain intact.
Standalone tests cover supplied sample contents, exact sampling/event order,
subsequent timer commit and ten atomic refusals. Earlier FIFO semaphore test
also passes. Evidence: local/reports/semaphore-input-event-tests-first.log and
local/reports/gu-neutral-input-corrected.log. First full build failed from a
checker-local duplicate variable name; renamed the new snapshots, syntax
checked, then reran the complete build successfully. No game code changed to
resolve that compile error. Next: execute Main's real metadata continuation.

## 2026-11-27 — real second installation metadata lookup

-MainSecondMetadata full build and native run pass, same254/217 corpus. Main's
actual missing PARAM.SFO return executes through the original scan loop and
path builder to ms0:/PSP/SAVEDATA/ULUS10560Install/PAC1.BIN. One real host query
returns missing80010002 in this local storage root. Explicit opt-in idle timed
Getstat stages Main100's exact continuation until18684 without advancing time
past17684. Full predicted CPU/main-RAM/VRAM, path-builder stack effects, saved
context and existing thread waits pass. No file/metadata was synthesized.
The diagnostic1000us I/O duration is inherited policy, not measured PSP timing.

Storage tests now cover actual present/missing idle results, exact field/private
byte publication, external horizon refusal, earlier real timer selection and
seven new atomic refusals (27 total). First test attempt used ready_id=0,
which sets a present optional ID rather than clearing it; corrected fixture to
reset(), added readable exception reporting, and reran successfully. Receipts:
local/reports/storage-metadata-idle-tests-corrected.log and
local/reports/main-second-metadata-first.log. Next is real second return and
native scan completion toward existing storage unlock. Renderer, live input,
GPU stall advancement and CPU interpreter/JIT fallback remain absent.

## 2026-11-27 — original second return and native scan completion

-MainStorageReturn full reproducible build and native checkpoint pass, still
254 AOT routines/217 wrappers. Main's real metadata continuation is selected
at18684, returns through the original missing-second-file path and restores its
caller's saved registers. Native code clears device bytes4/5/108 and requests
ms0: devctl02425824 (write protection), output4bytes atSP09FDF9E0, RA088FED10,
PC08A2F948. Current FFIV service deliberately refuses the unimplemented query.
Exact predicted full CPU/main-RAM/VRAM pass before and after that refusal;
output untouched, input record unread, SoundMain4000/display33367/loader41684
and stalled GE preserved. Storage unlock has not executed.

Initial route prediction assumed FAT-ready byte0 and expected unlock first;
it failed a pre-execution guard. Follow-up diagnostic showed actual byte1,
already set by the earlier native capacity continuation. Corrected prediction
follows that real branch and preserves device handleFFFFFFFF. This was a checker
assumption, not a game failure or changed guest state. Private receipts:
main-storage-return-explore.log, main-storage-return-route.log (guard failures),
main-storage-return-first.log (complete passing build/native run).

Reviewed pinned framework VCS host command at vcs_profile.cpp:8805 and primary
PPSSPP/Jpcsp code identifying write-protection ABI. Links/limitations and exact
reproduction commands are in docs/main-storage-return-review.md. Next task is
explicit virtual-device write-protection policy, guarded output and native
return/lock-release checks. No arbitrary host permission success, manufactured
file result, renderer, interpreter/JIT fallback, asset or publication added.
README current state updated. Tracked-asset audit empty; preexisting external
framework src/elf32.cpp modification left unchanged.

## 2026-11-27 — explicit card switch and real storage lock release

-StorageProtection complete build/prerequisites and native checkpoint pass,
254 AOT bodies/217 wrappers (storage-protection-full.log). Added explicit
optional virtual write-protection switch, default unset. Supported02425824
ms0:/fatms0: queries report configured0/1 through exactly four checked bytes;
no host ACL or save-write support inferred. Both states/names, aliases/endRAM,
FAT independence and13 atomic refusals pass (write-protection-tests-first.log).

Native profile opts into writable virtual card at actual unsupported boundary.
Full CPU/RAM/VRAM checks pass at result, native unlock wrapper, original method,
real LwMutex HLE input and validated workarea release. Original object counter
then decrements to0 and processor returns to new missing getter088F0CD8,
RA088F0F20/SP09FDFA00. Entire predicted final CPU/RAM/VRAM pass. Time18684,
COModule4000 waiter, display33367/loader41684, unread input and stalled GE retained.
Fast native receipts storage-protection-native-first.log and
storage-protection-exact-return.log also pass; no checker failure this phase.
Review docs/storage-protection-review.md. Next: actual three-instruction flag
getter, worker-status polling, next main-loop vblank request. No asset, renderer,
CPU interpreter/JIT fallback or publish. Earlier profiles keep unset policy.

## 2026-11-27 — native loop getter and seven real worker status queries

Added original three-instruction getter088F0CD8 (12bytes) to opt-in-MainLoopWait
corpus:255 AOT routines/217 wrappers. Native run passes at actual next vblank
wait08A2F6B8/RA088F0EE0/SP09FDFA00 at18684. Complete CPU/RAM/VRAM predictions
cover getter, group entry, seven status helper frames/arguments and actual
live-worker results800201A4, group return and final unsupported idle vblank.
Original clear flag is read, never forced. Exit-status query sequence/count
matches actual worker table. Storage release, input/semaphore/GE state preserved.
Fast receipt main-loop-wait-first.log; compiler receipts main-loop-wait-boot-
build.log and main-loop-wait-generated-build.log. Existing full prerequisite
suites passed immediately before this native-only corpus/checker extension.
Next: opt-in idle vblank staging and same-deadline timer arbitration. No new
HLE result or scheduling behavior was added for this checkpoint.

## 2026-11-27 — idle Main vblank and actual display/Main timer tie

-MainIdleVblank full reproducible build/prerequisites/native run pass255/217
(main-idle-vblank-full.log). ThreadServices adds explicit opt-in idle vblank,
using a tagged existing idle timer and distinct stop reason. Original result0
and PC088F0EE0 are staged at18684 for33367; no time/count/committed-order
advance at stage. Common idle arbiter honors external horizons and marks actual
vblank kind on park, accounts vblank wait/expiry separately and keeps FIFO/
priority. Old profiles default off and all full prerequisites still pass.

Standalone idle-vblank-tests-first.log passes exact stageCPU/RAM/VRAM, equal
FIFO and higher-priority winners, earlier-timer park, separate accounting,
external guard, nine atomic refusals and disabled-policy commit refusal.
Native actual priorities select display109 at33367 PC08A0EFC4; Main100 becomes
ready with saved PC088F0EE0. Both real deadlines expire once, all saved contexts
and full RAM/VRAM pass, Sound4000 and loader41684 retained, sample unread andGE
stalled. No selected native continuation executed in this profile; display-mode
completion still separate. Diagnostic60000/1001 phase, not hardware cycle time.
Review docs/idle-vblank-review.md. No checker failure this phase. Next: complete
actual display-mode service wait and execute original display-buffer return.

## 2026-11-27 — real display wait completion and original buffer return

-DisplayReturn full reproducible build, all prerequisite tests and native
checkpoint pass255/217 (display-return-full.log). Actual display109 mode wait
completes once at33367; repeat completion refuses. Recompiled configuration
and display-buffer continuations run from08A0EFC4, restore both real saved
frames and repeat five actual context values without other RAM changes. They
return to original caller, which reaches new uncompiled depth-buffer helper
08A0F5EC, RA0891E820, base00110000/stride512. Complete predicted CPU/main-RAM/
VRAM match. Actual display-enable global0 selects the existing no-framebuffer-
publication branch; no branch/guest state is patched. Main100 stays ready,
Sound4000/loader41684 retained, input unread, GE registers/list still stalled.
Fast receipt display-return-first.log also passes. No runtime/checker failure.

Critical review added atomic vblank commit refusals for callbacks newly queued
on another blocked worker, deadline inconsistent with the next diagnostic phase,
and timer order beyond committed serial. Standalone idle-vblank-review-guards.log
and final full script pass nine stage/four commit refusals. These guards were
added before the final script reached its idle-vblank suite/native compilation;
that final receipt includes the updated tests and implementation.

Next reviewed source body: depth-buffer writer08A0F5EC,84bytes, two GE words
and new GU depth address. Recompile original body and predict exact command/
context effects before advancing to caller's next requirement; command emission
is not GPU execution. Reviewed private source dump next-depth-buffer-helper-
inspection.txt. Current result still has no renderer/framebuffer presentation,
GE stall advance or CPU interpreter/JIT fallback. No game assets tracked or
publishing. README and review/reproduction notes updated; preexisting external
framework elf32.cpp change left alone.

## 2026-11-27 — original native depth-buffer writer

-GuDepthBuffer complete reproducible build/prerequisites/native checkpoint pass
256 AOT bodies/217 wrappers (gu-depth-buffer-first.log). Recompiled original
08A0F5EC,84bytes through return delay slot. At actual caller base00110000/
stride512 it emits9F000200 then9E110000, advances list48AFE37C->48AFE384 and
replaces prior automatic depth88000 with110000. Complete predicted CPU/RAM/
VRAM at native entry and next missing state-disable08A0F698/RA0891E828 match.
All expected stores derive from original instructions; game data/state are not
patched. GE registers/list records remain stalled and unchanged; worker109 at
33367, Main100 ready, sample unread and semaphore/timers retained. No new HLE,
renderer or CPU interpreter/JIT. Earlier -DisplayReturn corpus remains available.
Next inspected original gu_disable08A0F698 and table dispatcher08A0F9D8.
Actual state6 table entry08AB549C contains08A0FAE4. No framework change required;
all instructions in supplied bodies are registered as native resumable entries.

## 2026-11-27 — original state6 disable and table dispatcher

Fast native checkpoint gu-disable-state-first.log passes258 bodies/217 wrappers.
Added original gu_disable08A0F698 (92bytes) and original command dispatcher
08A0F9D8 (524bytes), through their return delay slots. Verified actual state6
table08AB549C->08A0FAE4 and original native dispatcher entry, full predicted
stack/CPU/RAM/VRAM. It emits20000000 at48AFE384, advances pointer48AFE388,
and clears bit40 of actual GU flags. No other state indices are claimed tested.
Original caller reaches next missing depth-range08A0F7E4 with0710/0778 and
RA0891E834. Actual GPU register/list state stays stalled/unchanged; time33367,
Main ready, sample unread and other waits retained. Compiler receipts under
local/reports/gu-disable-state-*.log. Final full profile to follow with next
original two-word depth-range writer. No HLE or framework change or fallback.

## 2026-11-27 — original depth-range writer and final full graphics setup proof

-GuDepthRange complete reproducible build, all prerequisites and native run pass
259 AOT bodies/217 wrappers (gu-depth-range-full.log). Added original
08A0F7E4,60bytes through its return delay slot. Actual0710/0778 inputs produce
4C007100/4D007780 and pointer48AFE388->48AFE390. Independent complete CPU/RAM/
VRAM at entry and caller's next state-enable08A0F640, requested state2,
RA0891E83C pass. This full run also verifies preceding original depth and state6
writers/dispatcher. Twenty command words emitted total; no GPU command execution
or frame is claimed. GPU records/VRAM unchanged, Main ready/display109 running
at33367, semaphore4000/loader41684/input buffer preserved. No compile/runtime
checker failure in this batch. No new HLE, framework change or CPU fallback.

Next original enable08A0F640 size58hex (88bytes) uses same dispatcher withstate2.
Actual table08AB548C contains08A0FA28; unlike tested state6 this branch reads
context coordinate/extent fields and emits multiple commands. Must model their
actual retained values, wrapper flags/frame restoration and caller viewport
requirement, keeping list stalled. Private inspected source receipts next-gu-
state-enable-inspection.txt and next-gu-state-two-table-inspection.txt.
Review docs/gu-depth-state-review.md; README current status updated. Tracked
asset audit empty. Earlier profiles retained; nothing published and preexisting
external framework elf32.cpp modification untouched.

## 2026-11-27 — state2 enable and native viewport; naming correction

Fast native gu-viewport-first.log passes261 bodies/217 wrappers. Original
88-byte enable08A0F640 uses actual state2 table08AB548C->08A0FA28, emits four
commands using retained context coordinates, marks context clipping active and
sets actual GU bit4. Original viewport08A0F714 (164bytes) emits four float24
scale/center words; exact FPR/CPU/stack/RAM/VRAM at enable/dispatcher/viewport
entries and next call08A0F7B8 match. GPU list still stalled; scheduler/input
state retained. No state values or HLE results manufactured.

Caught prior naming error:08A0F7E4 producing4C/4D is sceGuOffset (screen offset),
not near/far depth range.08A0F7B8 and helper08A0FBE4 implement actual near/far
call. Primary PSPSDK sceGuOffset.c/sceGuDepthRange.c confirm semantics. Rename
current CSV/debug/checker labels; keep old -GuDepthRange switch as compatible
alias, add -GuScreenOffset. The older checked bytes/effects stay unchanged;
historical receipts retain old labels. Next: original near/far wrapper/helper
and following state4 disable. Full final-profile build follows this extension.

## 2026-11-27 — actual near/far depth range and state4 disable

Fast gu-near-far-first.log passes263 bodies/217 wrappers. Added original
near/far wrapper08A0F7B8 (44bytes) and helper08A0FBE4 (168bytes). Actual near65535/
far0, retained depth-offset integer and binary's float0.5 constant determine
scale/center and min/max stores. Complete FPR/CPU/stack/RAM/VRAM pass at wrapper,
helper, following original state4 disable/dispatcher and next scissor08A0F944.
This binary uses floating half65535 (32767.5), so current PSPSDK integer-half
source is semantic context only, not a substitute implementation. Actualstate4
table08AB5494->08A0FACC emits21000000 and clears flag10hex without disturbing
others. No HLE, callback, GPU execution or scheduler changes. Next scissor plus
following original state8 enable. Final full reproducible profile follows batch.

## 2026-11-27 — original scissor and following state8 enable

Fast gu-scissor-first.log passes265 bodies/217 wrappers. Added original
08A0F944 scissor wrapper60bytes and08A0FDBC helper128bytes. Original0/0/480/272
request sees actual context clipping-active1, stores inclusive479/271 end
coordinates and emits four corresponding clipping/region words. Complete
CPU/RAM/VRAM at wrapper/helper and next state8 enable/dispatcher pass. Actual
state8 table08AB54A4->08A0FAFC emits1C000001 and sets actual flag100hex. Caller
reaches original blend08A0F980. No GE execution/timer/input changes; next blend,
depth compare and front-face calls are being inspected. Final reproducible full
profile follows batch. No runtime/checker failure this phase.

## 2026-11-27 — blend, depth compare, depth enable and shade model

Fast gu-raster-first.log passes269 bodies/217 wrappers. Original blend emits
DF000032/E0000000/E1000000; depth comparatorDE000007; original state1 enable
(table5488->FA1C) emits23000001, preserves other flags; original shade wrapper
F848/helperFE3C emits50000001. Complete CPU/RAM/VRAM over17 native boundaries
and next LOD-biasF89C match. Code/CSV naming corrected before commit:50000001
is shade mode (SDK sceGuShadeModel), front face is later9B writer, notF848.
Initial private receipt text used earlier provisional label; bytes/checks passed.

Checker now records ordered predicted word writes and reconstructs full expected
RAM at each boundary, rather than retaining a whole RAM copy per boundary.
Full native comparisons and final reconstructed-vs-predicted RAM pass; no guest
behavior changes. This permits longer initializer coverage with bounded RAM
snapshot overhead. No renderer/GPU execution, HLE success substitution or CPU
fallback. Next final texture/face/context setup and original initializer return.

## 2026-11-27 — complete original defaults initializer and full final build

-GuTextureDefaults complete reproducible build, all prerequisites and native
checkpoint pass276 bodies/217 wrappers (gu-texture-defaults-full.log). Added
seven original LOD/texture/context/front-face bodies after raster checkpoint.
Original clamp/truncation at bias-8*16=-128, slope1.6f, contextD4/D0 stores,
texture filterC6000101, front-face9B000001 and state5 enable1D000001 pass exact
CPU/FPR/stack/RAM/VRAM. Full initializer0891E7E4 returns to0891EA5C and reaches
uncompiled finish08A0F3F8/RA0891EA64. Twenty-six native boundaries checked in
extended pipeline,49 total list words, pointer48AFE404. All GPU register/list
records and VRAM unchanged; current worker109 at33367, Main100 ready, semaphore
4000/loader41684 and unread input retained. No rendering, HLE substitutions,
CPU interpreter/JIT fallback or framework changes.

Fast gu-texture-first.log passed. Initial quick generated build failed from
copied private CSV retaining old provisional shade name gu_front_face, colliding
with newly added true front-face body. Corrected private labels, duplicate-
checked/regenerated/recompiled (gu-texture-generated-corrected.log) and ran
successfully. Canonical script already used corrected labels and duplicate
checks; final fresh full corpus/build passes. No game instructions or return
values changed to fix the compile failure.

Current documentation corrects historical4C/4D screen-offset naming and labels
shade50 versus front-face9B using primary PSPSDK references. Legacy-GuDepthRange
still aliases screen offset; new-GuScreenOffset preferred. Older receipts retain
historical names. Review docs/gu-defaults-completion-review.md records exact
source/profile/evidence and limitations. README updated276-routine status.

Next inspected finish wrapper08A0F3F8 size1C; body08A0ED04 mode-table08AB545C
mode0->ED64 emitsFINISH/END then helper08A10028 size58hex. A helper mode0/context
branch calls sceGe_userE0D68148 (list stall update); native selection and service
semantics remain to verify. Do not fake successful stall advance/retirement.
Tracked asset audit empty; no publishing. Preexisting external elf32.cpp left.

## 2026-11-27 — original list finish reaches real stall-update import

Fast gu-finish-first.log passes279 AOT bodies/217 wrappers. Added original
finish wrapper08A0F3F8 size1C, body08A0ED04 size248 and update helper08A10028
size58hex. Actual mode0/context0 and table08AB545C->08A0ED64 execute original
FINISH0F000000/END0C000000 stores, pointer48AFE404->48AFE40C. Originalhelper
requests list35000001/current pointer through08A2F690 (sceGe_userE0D68148).
Thirty exact native boundaries and complete CPU/RAM/VRAM pass at deliberately
unbound import. GPU/list state unchanged, no fabricated stall success. Next
state-only stall-update service must respect retained finish callback descriptor;
queueing/delivery must not be silently bypassed. Primary PPSSPP sceGe.cpp
GeIntrHandler inspected for FINISH interrupt and callback ABI/complete timing.

## 2026-11-27 — bounded state-only stall release with finish interrupt pending

Test-GeStallUpdate passes real callback registration/stalled enqueue, aliases,
exact terminal boundary, no premature completion, null-finish-handler case and
17 atomic refusals (ge-stall-update-tests-first.log). Added first-release-only
service for one active state-only list, explicit synchronous/no-charge diagnostic
policy, bounded reads before new stall, transactional register/list publication.
Retained nonzero finish callback queues explicit descriptor/token/PC event,
saves result/return context and stops before native caller continuation; list
remains incomplete. No callback silently dropped, draw/control/transfer supported
or hardware timing claimed.

Fast ge-stall-update-native-first.log passes279/217. Actual51 original words
processed, independent full raw-register prediction matches, main-RAM/VRAM and
full CPU exact, predecessor/IDs/callback registry preserved. Pending event is
list35000001/token0, FINISH08AFE404/END08AFE408, descriptor finish08A0FEE8 arg
08AF6150. Original caller saved at08A10070 with result0; GPU list incomplete.
Timers, ready Main and input/COModule unchanged. Next bounded original finish
interrupt execution/restoration, using primary PPSSPP GeIntrHandler and
GPUCommon FINISH/END code as ABI context, not substitute code.

## 2026-11-27 — actual recompiled finish callback and exact IRQ restoration

Fast ge-finish-callback-first.log passes280 bodies/217 wrappers. Added original
52-byte callback08A0FEE8. Bounded dispatcher reserves1024-byte scratch through
real UserMemory allocator, masks IRQs/marks interrupt context, sets SDK6 ABI
(token0, descriptor arg08AF6150, third argEND+4=08AFE40C), runs original actual
empty-user-handler path and verified host kernel-return boundary. Complete CPU/
RAM/VRAM match original prologue/return; full interrupted context/scratch/arena
reservations restored, IRQ state restored, event removed and list completed.
Native caller still saved at08A10070; time33367, other threads/input unaffected.
This diagnostic publishes completion after verified callback return, a more
restrictive boundary than reference interrupt-start publication; no timing or
general interrupt-stack fidelity is claimed. Unknown user handlers/nesting refuse.

Dispatcher synthetic tests pass SDK old/new arg policy, real pending event,
reserved stack/exact restoration, seven atomic begin refusals and unsafe-return
in-flight preservation (ge-finish-dispatch-tests-corrected.log). First fixture
compile tried a capturing function-pointer callback; used noncapturing fixture
with explicit state-check HLE. First native checker compile mixed unlike auto
declaration types; split declarations. Corrected builds and native execution
passed; receipts kept. No guest instruction/result altered to resolve errors.
Next execute actual finish continuation through saved frames/IRQ pair and caller.

## 2026-11-27 — actual finish return and final full end-to-end profile

-GuFinishReturn complete reproducible build, all old/new prerequisites and native
run pass280 bodies/217 wrappers (gu-finish-return-full.log). Native update helper
resumes at08A10070 after original callback/restoration, finish mode0 executes
its real interrupt pair and restores original parent=-1/currentGUcontext=null.
Original size204 return and full saved frames/CPU/RAM/VRAM pass at missing GU
sync08A0F49C, RA0891EA70. Complete GPU state/list records preserved from actual
processing/callback completion. No extra time/input/thread scheduling or rendering.
Fast gu-finish-return-first.log also passes. No new runtime/checker failure.

Full run covers first state-only stall update,17 atomic parser/service refusals,
bounded interrupt dispatcher SDK/restoration/seven begin+unsafe return refusals,
actual original callback body and full native continuation. Review
 docs/gu-finish-interrupt-review.md records exact ABI, conservative completion
publication, dedicated diagnostic stack, unsupported general IRQ/user handlers,
private compile errors and reproduction. README current280-body status updated.

Next inspected original GU sync08A0F49C size6Chex, mode table08AB5470 mode0->
08A0F4C8 callsDrawSync08A2F680. Existing host completed-list contract is valid but
its earlier caller guard must get a separately checked new binding/frame after
real callback-completed state. Following original call08A0F460 configures callback;
do not skip unknown user-handler requirements. Evidence next-gu-sync-*.txt.
Asset audit empty, no publication, preexisting external elf32.cpp unchanged.

## 2026-11-27 — original GU sync and real user callback configuration

Fast gu-user-callbacks-first.log passes282 AOT bodies/217 wrappers. Added original
sync08A0F49C108bytes and set-callback08A0F46060bytes. Actual mode0 table5470->
F4C8 requests DrawSync. New narrowly checked caller/frame binding uses existing
completed_draw_sync contract only after actual list processing/finish callback;
retirement and result0 observed with exact CPU/RAM/VRAM. Retained GPU registers
unchanged. Original code installs finish0891E6C8 at08AF6154 and signal0891E6EC at
08AF6150, returns previous null handlers, writes object+10/+14/+18=0,+1C=1.
Full entry/post-import/caller predictions pass at missing display08A0F508,
RA0891EAAC. No service registration/callback execution is faked by these pointer
stores. Future nonempty user-handler delivery remains unsupported by existing
bounded IRQ dispatcher. Next original display enable/framebuffer request.

## 2026-11-27 — original display enable reaches framebuffer import

Fast gu-display-request-first.log passes283 bodies/217 wrappers. Added original
08A0F508112bytes. Original buffer fields select actual request04088000,stride512,
format3 (RGBA8888),sync1 at import08A2F6B0/RA08A0F53C. Exact CPU/fullRAM/VRAM,
original frame stores and unchanged prior display-enable flag0 pass while import
unbound; no claimed framebuffer publication. Mode0 remains480x272, no rendering.
Primary PPSSPP sceDisplay.cpp inspected: next-frame state is latched separately,
SetFramebuf should not itself delay the thread. Next bounded deferred service,
then actual guest display return/flag store and vblank request. No runtime
checker failure. New user callbacks remain nonempty and unsupported for future
finish delivery until their original bodies are recompiled/tested.

## 2026-11-27 — deferred framebuffer and original worker handoff

Full -DisplayFramebuffer build passes283 bodies/217 wrappers, every prerequisite
suite and native exit10 (display-framebuffer-full.log). Bounded deferred service
retains actual04088000/512/format3/sync1 request for50050 without clock/pixel
writes or immediate visibility. Same-vblank replacement supported; exact latch
is separately tested but not invoked by this native checkpoint. Unit fixtures
cover aliases, replacement, early/late/exact latch and13 atomic request refusals.
First fixture compile mixed unlike auto declarations; corrected separate types,
reran unit and fast native, then full profile successfully. Receipts retained.

Actual GuDisplay return writes08AF6188=1, restores original frame and requests
vblank. Checked scheduler stages and commits109->100 handoff at33367: worker109
parks until50050, original Main PC088F0EE0 restored, ready queue empty. Full CPU,
RAM/VRAM, GPU records, SoundMain semaphore4000, DevModule41684 and input34185
preserved. No new image, latch, user callback execution or host presentation.
docs/gu-sync-framebuffer-review.md records service limits and primary display
source research. README updated283 and reproduction. Next actual Main code and
earlier event arbitration; nonempty callback handlers still unsupported.

## 2026-11-27 — actual Main second loop and input during idle vblank

Fast main-after-display-corrected.log passes283/217, no new game bodies. Original
Main resumes088F0EE0 at33367, increments counter1->2, follows actual unchanged
pending10E4/root state, executes four real mutex pairs and idle storage path,
queries seven actual workers and stages idle vblank50050. Full CPU/RAM/VRAM,
root/tail entry CPU, route and result counts pass. Only counter has net RAM
change across the loop; residual frame writes repeat their previous values.
Discovery receipt deliberately threw without a prediction claim. First checked
guard wrongly assumed absent-card flags; prior capacity evidence/disassembly
corrected expectation to ready flags1, with no guest-state modifications.

ControllerSamplingClock now accepts explicitly enabled, phase-valid staged idle
vblank alongside its old delay/semaphore paths. New actual-service fixture checks
sample34185 before module41684, retained vblank/accounting and13 atomic refusals.
Fixture expectations for peek history/digital axes corrected; corrected2 unit
receipt passes. No production sample semantics changed to satisfy fixtures.

Fast main-vblank-input-first.log passes: actual second-loop vblank receives
declared neutral event34185, both unread records17502/34185 retained, next input
50868. Existing timer arbitration bounded by pending framebuffer50050 selects
DevModule102 at41684/PC0891D848, with original Main/display waits tagged vblank
until50050. CPU/all saved contexts/RAM/VRAM/counters/GPU/contended semaphore and
pending framebuffer verified; selected module body not yet run. Review
docs/main-vblank-input-review.md records evidence and limits. Full latest profile
passes every prerequisite suite, fresh generation/compilation and actual native
diagnostic exit10: main-vblank-input-full.log,283 bodies/217 wrappers. Earlier
delay/semaphore controller paths pass their existing regression suites. Source
inspection of DevModule0891D848 and loop0891DA50 saved privately for next work;
no continuation execution or further module-load success claimed. Asset audit
empty; preexisting external src/elf32.cpp patch preserved, nothing published.

## 2026-11-27 — original DevModule return, SASCORE load state and joint latch

Actual0891D848 return at41684 advances original request index0->1, calls mapper
0891D32C and requests301 at08A2F420/RA0891D848. Full CPU/helper/import/RAM/VRAM
and saved contexts pass. Unsupported load stops without result/time mutation.
Private discovery deliberately throws without prediction claim; checked runs
pass. Primary PPSSPP sceUtility.cpp inspected:301 HLE load has no guest allocation,
dependency or notification callback, retains its registry entry and delays25000us.
Added explicit SASCORE load-state contract, no fake backend/core/audio API.
Existing300 registry is passed explicitly between native diagnostic stages.

Utility timed results now support validated last-thread idle staging. Real301
request retains loaded{300,301}, stages loader102 until66684 at41684, preserves
all earlier display/input work. Probe's unsupported attempt is recorded before
retry: attempts3/loads2/unavailable1. Existing provider/duplicate/concurrent/timing
tests plus new no-SAS-core/API and10 atomic scheduling refusal cases pass first
run (sas-module-load-tests-first.log); fast sas-module-load-first.log also passes.

New joint framebuffer operation uses existing scheduler preflight/event callback:
latch metadata at50050 before same-time vblank waiters release. Ordinary timer
jump first refuses at the framebuffer external limit. Native combined check
selects display109/PC0891EAB4, makes Main100 ready, parks loader66684, and retains
input50868. Actual buffer04088000/512/RGBA8888 current; no pixels/RAM altered and
no host presentation. CPU/all saved contexts/GPU/semaphore/timer counters pass.
Fixture covers real idle scheduling/priority/FIFO and8 atomic joint refusals;
framebuffer-latch-tests-first.log and framebuffer-latch-first.log pass first run.
No new game bodies:283/217. Latest full -FramebufferLatch profile passes all
prerequisite suites, fresh generation/compilation and actual native exit10
(framebuffer-latch-full.log). No new checked-run failure. Asset audit empty,
preexisting external src/elf32.cpp unchanged, nothing published.

Next inspected0891EAB4 jal0891E908 (currently missing body): graphics object VRAM
fields/EDRAM queries/new allocation, private receipts retained. Review
docs/devmodule-sas-latch-review.md records limits/reproduction and primary source.

## 2026-11-27 — original graphics arena allocations and range publication

Added original0891E908104hex bytes,08930298118hex,08930188110hex,
0893012464hex and08930E6C14hex: latest corpus288/217. Actual worker109 at50050
performs two backed EDRAM queries, writes VRAM-related object fields, allocates
28->32-byte owner,64-byte descriptor and65536-byte4096-record array using three
real manager lock/allocation/unlock chains. Original range setup clears records,
creates lists, finds first record, links actual free range04174000..04200000,
updates cursor/count1, and returns through native constructor/parent. Arena
published at object+48, byte25 cleared, configuration restored; next missing
graphics initializer08907D5C/RA0891EB68. No pixel or command writes.

Independent complete RAM model covers all front-split metadata, saved frames,
fields, record clear and publication. Full CPU entry/service/return/final and
complete RAM/VRAM match; inspect_manager verifies full partition,3 extra blocks,
65632 extra used bytes and65680 less free including headers. Saved contexts,
ready Main100, loader66684, input50868, latched framebuffer and SoundMain/GPU
state preserved. No new HLE, instruction/result patch, interpreter or JIT.

Private exploratory discovery deliberately throws without prediction claim.
Fast284 graphics-arena-first.log and285 graphics-arena-construct-first.log pass.
First range checker wrongly treated pre-dispatch stop as an execution barrier:
framework still ran caller epilogue, so final CPU failed despite exact observed
return/RAM/VRAM/counts. First/inspect-counts receipts retained; read runtime and
generated code, removed artificial stop, predicted real epilogue/missing target.
graphics-arena-range-corrected.log passes all final predictions. No guest or
framework code altered for correction. Review docs/graphics-arena-review.md
records source sizes, path limits and reproduction. Full latest profile passes
all prerequisite suites, fresh288-body/217-wrapper generation/compilation and
actual native exit10 (graphics-arena-range-full.log). Final CPU/RAM/VRAM allmatch;
input50868, loader66684 and framebuffer/GPU state intact. No assets tracked,
preexisting external elf32.cpp patch untouched, nothing published.

## 2026-11-27 — original graphics globals cleanup and resource-init entry

Added seven inspected original bodies:08907D5C2B0hex,08907C88D4hex,
08907C4048hex,0891C3704Chex,0890EF04BChex,0890EED82Chex,0892F6904Chex.
Latest295/217 corpus executes actual null previous-resource branches, real
globals reset (including conditional unsigned high-water update) and empty
resource-list destruction. Original resource-init next requests pool constructor
0890EA74/RA0890EF44 with real head08AC9A28,label08A6B794,flag0. No free,
allocation or service success invented; larger initializers remain incomplete.

Independent composed model verifies original arena entry into globals, every
new helper entry and final full CPU/RAM/VRAM, saved frames, exact call sequence
and absence of new HLE work. Existing arena heap partition/accounting/publication,
all saved contexts/timer counters, ready Main, loader66684, input50868, latched
framebuffer, contended semaphore and GPU state preserved.

First292-body graphics-global-first.log failed checker because import count
included earlier arena calls. Scoped count to observed globals entry; no guest
or service changes.295-body graphics-resource-init-first.log passes full checks
including292-body intermediate boundary. Review docs/graphics-globals-review.md
records limits/failure/reproduction. Inspected next pool constructor privately;
its body has not executed. Latest full -GraphicsResourceInit profile passes all
prerequisite suites, fresh295-body/217-wrapper generation/compilation and actual
native exit10 (graphics-resource-init-full.log). Asset audit empty; preexisting
external elf32.cpp patch preserved and nothing published. Next stage must scope
shared byte-fill/manager observation after globals entry before testing the pool.

## 2026-11-27 — original resource-pool constructor and dimensions

Added0890EA741BChex,0890DAACChex,0890DAB880hex,0890DB38Chex and088F8D5C74hex.
Latest300/217. Actual pool08AC9A28 uses reserved VRAM04154000; original64-byte
descriptor clear, label copy,256x256 halfwords and field setup pass. Handed shared
helper observation to globals/pool stage after observed globals entry, preserving
old arena assertions. Fast296-body graphics-pool-first.log passes first run.

Original width/height, rounding loop/popcount, exact1/256 scale calculations and
ten main-RAM command-template stores execute. Constructor restores its frame and
returns0890EF44; caller reaches missing allocator-hook setter08A100E8/RA0890EF60
with actual manager wrappers0890D75C/0890D824. No hook registration/invocation or
GE submission claimed. Full original helper-entry/return/final CPU and complete
RAM/VRAM prediction pass; arena heap, timer/context/input/framebuffer/GPU/semaphore
state unchanged. No new HLE, interpreter/JIT, allocation or pixel writes.

Initial300-body checker compile had a local const dimensions name shadowing its
bool member. Renamed local packed word; no expected values/game code changed.
Private compiler notes/corrected compilation retained; native
graphics-pool-dimensions-corrected.log passes. Review docs/graphics-pool-review.md
records actual path limits, failure, templates, source sizes and reproduction.
Next original hook setters/configuration helpers inspected, remain uncompiled.
Full latest -GraphicsPoolDimensions profile passes every prerequisite suite,
fresh300-body/217-wrapper generation/compilation and actual native exit10
(graphics-pool-dimensions-full.log). No further native failure. Asset audit
empty; preexisting external elf32.cpp patch preserved and nothing published.

## 2026-11-27 — actual allocator hooks, configuration and resource return

Added08A100E844hex,08A1012C34hex,08A102483Chex,08A102843Chex,
08A1017080hex and08A101F058hex. Latest306/217. Native SDK setters store actual
game allocator/free pairs0890D75C/0890D824 and0890D7C4/0890D860 in SDK fields.
Real16/64-byte configuration wrappers/write/inheritance routines execute,
preserving explicit destination configuration. No allocator callback invoked,
allocation/free result, HLE or GPU operation invented. Original resource init
restores its frame and returns to global caller, which reaches missing0891C270,
RA08907D80. Full entry/final CPU/RAM/VRAM predictions and prior pool/arena checks
pass, including heap, saved contexts/timers, input50868, loader66684, framebuffer,
SoundMain contention and GPU state preservation.

Fast302 graphics-allocator-hooks-first.log and306 graphics-allocator-config-first.log
both pass first checked runs. No compile/native failure; unused prediction-helper
argument removed before final fresh build. Review docs/graphics-allocator-review.md
records exact scope, source sizes and reproduction. Next0891C270 inspected
privately (allocation, matrix/float initialization,0891C08C dependency); unexecuted.
Full latest -GraphicsAllocatorConfig profile passes all prerequisite suites,
fresh306-body/217-wrapper generation/compilation and actual native exit10
(graphics-allocator-config-full.log). Asset audit empty; preexisting external
elf32.cpp patch preserved and nothing published.

## 2026-11-27 — original640-byte graphics object and matrix defaults

Added0891C270F8hex,0891BD5C40hex and0891BC4011Chex:309/217. Actual first-object
path allocates640 bytes under one original manager lock/unlock pair. New owned
import checks use existing real mutex handler, exact pre/post CPU/RAM and
ownership states; unknown work refuses. Composed observers route those imports
to the active object phase, preserving earlier no-import and arena assertions.
Independent front-split model/full partition validates used+640/free-656/block+1.

Original concrete/common-base constructors initialize links/fields and object ID,
then scalar defaults, preserved prior VFPU C720 quad and two identity matrices.
Primary PPSSPP VFPU register mapping inspected; previous worker math constants
established quad lanes120..123 as zero. Generated matrix-init statements are
fixed-argument native semantic helpers, no interpreter/JIT. Exact full CPU/FPU/
VFPU/control/RAM/VRAM predictions pass before missing0891B744/RA0891BD50 with
maskFFFFFFFF. Constructor incomplete; global08AC9CB4 remains null. Parent's later
publication/identity/float stores have not executed. No pixel/GE state changes.

Fast307 graphics-object-allocate-first.log and309 graphics-object-defaults-first.log
both pass first checked runs; no compile/native-state failure. Replaced a redundant
local heap comparison with explicit delta checks before final fresh build.
All earlier heap/hook states, contexts/timers/input50868/loader66684, framebuffer,
SoundMain contention and GPU state preserved. Review docs/graphics-object-review.md
records limits, primary mapping source and reproduction. Latest full
-GraphicsObjectDefaults profile passes all prerequisite suites, fresh309-body/
217-wrapper generation/compilation and actual native exit10
(graphics-object-defaults-full.log). No further failure. Asset audit empty;
preexisting external elf32.cpp patch preserved, nothing published.

## 2026-11-27 — native viewing vectors and angle-helper inputs

Added0891B7444FChex and0891B654F0hex:311 AOT bodies/217 wrappers. Original
constructor defaults enter the first routine with object pointer/maskFFFFFFFF.
Its observed finite-vector path normalizes target-eye, builds a view basis and
translation at object+90 and a second basis at+110 using the preceding global
vector. Original helper scales forward by ten, zeros Y, compares length100>1
and calls the actual atan2-style library dependency08A08BBC with FPR12=10,
FPR13=0, RA0891B6C0. No angle return or constructor completion is invented.

Independent pre-execution predictions cover stack stores, signed zeros, register
aliasing, FPU/VFPU/control state and full RAM/VRAM; exact entries for both new
bodies also checked. Existing heap/mutex, scheduler, saved-context, input50868,
loader66684, framebuffer and GPU assertions remain. Global08AC9CB4 stays null.
Generated game instructions remain AOT with fixed native VFPU semantic helpers,
no interpreter/JIT fallback or new service binding. Host PSP state models remain.
Host floating-point reciprocal-square-root arithmetic is not established as
hardware-bit-exact for arbitrary vectors; current evidence covers this observed
path. No framework arithmetic change made. See docs/graphics-vector-review.md.

Fast310-body graphics-vector-setup-first.log and311-body
 graphics-view-angle-first.log both pass their first native runs (diagnostic
exit10), without a compiler/state failure. Source-only next-library inspection
shows08A08BBC calling08A0966C with sign/quadrant/zero handling; neither selected
yet. Canonical reproduction: Build-AvcodecLoadProbe.ps1 -GraphicsVectorSetup.
Full latest profile passes all prerequisite suites, fresh311-body/217-wrapper
generation/compilation and actual native diagnostic exit10
(graphics-vector-setup-full.log). No further failure. Asset audit empty;
preexisting external elf32.cpp change preserved and nothing published.

## 2026-11-28 — original angle-library return and transformed matrix

Added08A08BBC164hex,08A0966C394hex and08A0C32020hex:314 AOT bodies/217 wrappers.
Original core takes actual Y10/X+0, returns3FC90FDB; wrapper retains library
mode1, calls the actual classifier for0 then10 and returns after both produce0.
Original view-angle helper stores -pi/2 BFC90FDB at object+150 and returns.
Caller initializes its static scale/transform, re-orthogonalizes the existing
view, stores the transformed matrix at+1B0 and copies scale at+1E0. The original
40-degree FOV computation reaches tangent08A08B28 with FPR12 bits3EB2B8C3 and
RA0891BACC. No tangent result, later projection or constructor completion invented.

New composed checks predict wrapper/core frames, both classifier entry contexts
and final complete CPU/FPU/VFPU/control/RAM/VRAM. Earlier heap/mutex/context,
time50050, ready Main100, input50868, loader66684, framebuffer and GPU assertions
remain. Object still unpublished at08AC9CB4. No service/renderer/pixel writes,
interpreter/JIT fallback or host atan2/classifier substitution added.

Separate Test-AngleLibrary.ps1 generates three actual original bodies and runs
14 signed-axis/zero/infinity-quadrant cases plus10 NaN-classifier bit patterns.
All24 pass exact result/frame/preservation checks; original pi-high40490FDA is
retained. Test-only host return sentinel replaces no library/game function.
General finite atan helpers and wrapper error paths are not established by
these cases. Existing host PSP state and floating-point limits remain.

313-body graphics-angle-core-first.log passed first. First314-body
 graphics-angle-return-first.log failed final-state prediction. Diagnostic
 graphics-angle-return-diagnostic.log identified model mistakes in float decoding
(42200000=40), reused A2 scale pointer, constant store/MTC1 ordering and transposed
VMMUL source selection. Inspected original instructions/generated register views
and corrected only independent expectations; no guest patch or weaker assertion.
Corrected graphics-angle-return-corrected.log passes exact native state/exit10;
angle-library-tests-first.log passes24 cases. Failing receipts retained privately.
See docs/graphics-angle-review.md for scope and reproduction.

Canonical -GraphicsAngleLibrary runs all prerequisites, new library cases and
fresh generation/compilation. Source-only next tangent wrapper08A08B28 size94hex
would take direct08A0BA24 with A0=1/FPR13=0 for the observed argument below pi/4;
neither tangent body is selected/executed. No compiler failure in this batch.
Full latest profile passes all prerequisite suites,24 library cases, fresh314-body/
217-wrapper generation/compilation and actual native diagnostic exit10
(graphics-angle-library-full.log). Asset audit empty; ignored private receipts
retained, preexisting external elf32.cpp patch preserved and nothing published.

## 2026-11-28 — tangent polynomial, VBFY1 fix and perspective matrix

Added original08A08B2894hex and08A0BA24260hex:316 AOT bodies/217 wrappers. Actual
20-degree half-FOV input3EB2B8C3 takes direct A0=1/FPR13=0 path. Original tangent
polynomial uses13 real coefficients at08AB4EB4 and returns naturally; caller
computes symmetric frustum bounds with near6.5/far4000/aspect480/272/scale1.
Independent full CPU/RAM/VRAM prediction first passed at the actual unsupported
D0428080/0891BB88 instruction boundary (graphics-tangent-first.log), exit10.
This exposed a real missing VBFY1 quad/pair lowering, not a missing service.

Implemented pair/quad VBFY1 decode, fixed-argument native emission and prefix-aware
semantic helper in the pinned framework. Snapshots preserve overlap, S odd-lane
negation and T neighboring swizzle preserve other controls, D mask/saturation
apply and prefixes are consumed. Scalar/triple VBFY1 and VBFY2 stay unsupported.
Primary PPSSPP Int_Vbfy inspected; no interpreter integrated. New framework tests
cover decode/refusal forms, in-place/transpose overlap, pair tails, prefix cases,
D masks/saturation, CC/prefix state and signed zero. Build-Framework full build,
all framework tests and stripped-PRX regression pass (framework-butterfly-build.log).
Durable patches/framework-fixes.patch includes this change; preexisting elf32.cpp
patch verified byte-identical to previous committed patch and reverse-check passes.

Original two butterfly instructions now build perspective matrix at object+D0
and combined projection/view in caller stack+32. First post-fix native316-body
run passes full CPU/FPU/VFPU/control/RAM/VRAM (graphics-butterfly-first.log), exit10,
before next08A17FF8 with A0=stack+32/A1=object+1F0/RA0891BC24. Earlier heap/mutex,
saved-context/time50050/ready Main100/input50868/loader66684/framebuffer/GPU checks
remain. Constructor incomplete; object unpublished at08AC9CB4. No pixels/new
services/host tangent substitution/CPU interpreter/JIT fallback added.

Test-TangentProjection.ps1 independently generates actual tangent bodies and
the original two-instruction butterfly fragment.18 signed small-range inputs,
including +/-zero and game input, are within2 float ULP of a double host oracle;
exact frames, natural returns and preservation pass. Host oracle is test-only.
Actual quad/pair AOT fragment passes full CPU/RAM/VRAM. Existing24 angle cases
remain prerequisites. Native model uses independently evaluated original
polynomial groups, frustum formulas and matrix multiplication, not host tan or
generated instruction helpers. Evidence does not certify arbitrary NaNs,
subnormals, all prefixes, large-angle reduction or hardware-bit-exact float math.
See docs/graphics-tangent-review.md. No compiler/state-test failure this batch.

Reproduce Build-Framework.ps1 then Build-AvcodecLoadProbe.ps1 -GraphicsTangent.
Next08A17FF8 privately inspected: non-null64-byte matrix copy into static state,
then original helper path; not executed or selected. No publication invented.
Full latest -GraphicsTangent profile passes all prerequisite suites,24 angle
cases,18 tangent inputs, actual AOT butterfly fragment, fresh316-body/217-wrapper
generation/compilation and actual native diagnostic exit10
(graphics-tangent-full.log). Asset audit empty; all game/generated/inspection
files remain ignored. Framework patch reviewed/reproducible, nothing published.

## 2026-11-28 — matrix storage and original concrete constructor return

Added08A17FF8104hex and08918938Chex:318 AOT bodies/217 wrappers. Original helper
copies actual64-byte combined matrix to08AF6B80 and four object+1F0 parameters
to08AF6B70. Original tail setter stores future handler08A180FC at08AC9C78 and
returns; that handler remains uncompiled and is not invoked or synthesized.
Original vector/defaults/concrete constructor return chain now executes, with
saved FPU/GPR frames restored. Parent publishes original640-byte object at
08AC9CB4, resets its view matrix and writes BCA3D70A at+C0/+C4, then reaches
0891C08C with A0=08A6EB00/RA0891C350 and its32-byte frame still active. Concrete
constructor complete; parent initializer still pending its orthographic step.

New composed storage checks predict entry/setter full CPU/RAM, complete frame
unwind, publication, matrix/scalar stores and exact final CPU/FPU/VFPU/control/
RAM/VRAM. Outer heap guard now checks exact profile-dependent pointer state,
not a blanket null: null before constructor return, actual object after it.
Full child RAM equality remains required. Heap used+640/free-656/block+1,
mutex/flags, saved contexts, time50050, ready Main100, input50868, loader66684,
framebuffer and GPU checks remain. No additional allocation, service, pixel
writes, host presentation, interpreter/JIT or fabricated callback added.

First318-body graphics-matrix-store-first.log passes full native state/exit10.
Test-MatrixStorage.ps1 passes all four supplied/null matrix/parameter combinations
with exact CPU/RAM/VRAM and natural returns. A fifth isolated case executes
original0891C08C6Chex against its actual480x272/-65535/+65535 constants, checking
orthographic matrix, all scratch lanes, negative depth zero and full CPU/RAM/VRAM.
This uses a separate fixture object pointer; it does not advance/patch native
startup. C08C is still unselected and unexecuted in the full318-body corpus.
Receipt matrix-storage-tests-first.log passes first; no compiler/state failure.
See docs/graphics-matrix-storage-review.md for scope and reproduction.

Canonical -GraphicsMatrixStore includes earlier suites,24 angle cases,18 tangent
inputs/AOT butterfly fragment and five matrix cases before fresh generation/
compilation/native run. Source-only next global continuation08907D80 would lock
the manager and request393280 bytes after C08C returns. Additional allocation/
ownership/accounting and globals require a new model; not executed in current
checkpoint. Reviewed framework patch unchanged; no future handler execution claimed.
Full latest profile passes all prerequisite suites,24 angle cases,18 tangent
inputs/AOT butterfly fragment, five matrix cases, fresh318-body/217-wrapper
generation/compilation and actual native diagnostic exit10
(graphics-matrix-store-full.log). Asset audit empty; private/generated files
ignored, framework patch unchanged and nothing published.

## 2026-11-28 — native orthographic return and new command context

Added original0891C08C6Chex and08A0F4143Chex:320 AOT bodies/217 wrappers.
Orthographic480x272/-65535/+65535 matrix now runs in actual startup with exact
scratch/matrix/control/negative-zero predictions, and original object initializer
returns to08907D80. Global initializer allocates393280 bytes through original
allocator under one real manager lock pair. Front-split header/link model and
complete heap partition require used+393280/free-393296/block+1. Actual held
count1/owner109, released count0/owner0 and restored flags/depth verified.
Original64-byte alignment retains enough allocation for both196608-byte capacities.

Original GU context4 start selects its existing free record under one real
suspend/resume pair; exact entry/result CPU/RAM and modeled enable state checked.
Stateful PSP service handlers remain unchanged, no fake import result. Context4
returns without GE enqueue/default work. Original null-output cursor query returns
current aligned pointer; caller writes D2000003/9D000200/9C000000 and advances
its global cursor by12. Next08A0F450 cursor setter remains uncompiled; context
record cursor still at buffer start. No new GE submission/pixel writes/presentation.

New composed command-phase observer owns only its actual phase and strictly
checks four import entry/result pairs, allocator/GU/query entries and final
complete CPU/FPU/VFPU/control/RAM/VRAM. Earlier phase counts retained. Object/arena
heap assertions extended by exact payload/header/block totals. Read-only interrupt
state query uses existing ThreadServices capability; no service rebound.
Original object/arena/callback state, saved contexts, time50050, ready Main100,
input50868, loader66684, framebuffer and GE state remain checked. Existing PSP
memory/service/interrupt/hardware/timing models remain; CPU all selected AOT,
no interpreter/JIT or guest-state shortcut added. Framework patch unchanged.

First319 graphics-orthographic-first.log passes to08A0F414. First320
graphics-command-header-first.log passes to08A0F450. Added four isolated cursor
query cases (null/distinct output and cursor/base-field aliases), preserving
original write-before-reload behavior. All nine matrix/orthographic/cursor cases
pass full CPU/RAM/VRAM/natural returns in matrix-storage-cursor-tests-first.log.
No compiler/state-test failure. See docs/graphics-orthographic-review.md.

Full latest -GraphicsOrthographic profile passes all prerequisite suites,24 angle
cases,18 tangent inputs/AOT butterfly fixture, nine matrix/cursor cases, fresh
320-body/217-wrapper generation/compilation and actual native diagnostic exit10
(graphics-orthographic-full.log). Asset audit empty; private receipts/generated
code ignored. Next cursor setter08A0F450 privately inspected0x10 bytes; later
original buffer configuration needs its next native model. Nothing published.

## 2026-11-28 — cursor resume and repeated display request with ready Main

Added original08A0F45010hex:321 AOT bodies/217 wrappers. Setter commits context4
cursor to aligned+12. Existing original configuration/draw/display bodies run:
three more D2000003/9D000200/9C000000 words appended (six total), cursor+24,
five context format/dimension fields retained, depth110000/stride512 unchanged.
No automatic depth MULT/HI/LO path. Actual LCD-mode stub gets0/480/272 at50050
with RA08A0EFC4 and Main100 ready. Old idle-only service atomically refuses;
-GraphicsBufferResume preserves this diagnostic checkpoint, not fake success.

First graphics-buffer-resume-first.log and diagnostic log failed my expected
V0 at draw return: original08A0F134 LUI leaves9D000000. Corrected only prediction.
Then graphics-buffer-resume-corrected.log failed the result-notification count:
Runtime intentionally skips post-import hook for stopping HLE. Inspector now
checks actual final HLE state after unwind, with full CPU/RAM/state assertions.
Corrected graphics-buffer-refusal-verified.log passes the real service gap.
Failure receipts retained privately; no guest patch forced agreement.

DisplayModeServices.allow_ready_peer is explicit/default false. New latest
-DisplayModePeerWait enables it before binding. Ready path reuses existing
strict can_request_timed_result/request_timed_result; idle path retained.
Actual repeated request now stages Wait{109,08A0EFC4,66734} plus delayed handoff
109->100. Saves full owner context/result/continuation, retains LCD metadata,
time50050 and input50868/loader66684 ahead of66734. No early handoff commit,
timer creation, mode completion, epilogue or following native configuration.
Native diagnostic ends at real Thread wait switch pending, expected exit10.

Composed buffer checks predict six complete entry CPU/RAM images and final
stopped result, exact display request/pending/counter state. Outer guards permit
precisely delays+1, pending handoff and new exact saved109 context; all other
contexts, serial, expired waits, completed switches/handoffs/idle resumes stay
unchanged. Existing heap/ownership, publication, framebuffer, input/semaphore
and full GE state remain checked. No GE submit/pixels/new renderer or CPU
interpreter/JIT. Existing PSP timing/interrupt/memory/service models retained;
deadline policy remains diagnostic, not hardware timing certification.

New Test-DisplayModePeer.ps1 tests real handoff/Main selection, earlier external
horizon refusal, loader66684 before display66734, owner wake, single completion
and18 atomic malformed/disabled refusals. Full CPU/RAM/VRAM/saved-context/state
checks pass. Initial test source indentation warnings cleaned; clean suite pass
in display-mode-peer-clean.log. Old suite passes display-mode-idle-regression.log.
First new native staged-wait run passes display-mode-peer-native-first.log.
See docs/graphics-buffer-resume-review.md. Framework patch unchanged.

Latest full reproduction: Build-AvcodecLoadProbe.ps1 -DisplayModePeerWait.
Includes earlier suites,24 angle cases,18 tangent inputs/AOT fragment, nine
matrix/cursor cases and new display-peer suite, then fresh321-body generation/
compilation/native run. Next must commit actual pending Main handoff after
native unwind and check Main's original continuation. No completed display
wait or executed Main continuation claimed at this checkpoint.
Full latest -DisplayModePeerWait profile passes all prerequisite suites,24 angle
cases,18 tangent inputs/AOT fragment, nine matrix/cursor cases, new ready-peer
suite/18 refusals, fresh321-body/217-wrapper generation/compilation and actual
native staged-wait diagnostic exit10 (display-mode-peer-full.log). No later
native failure. Asset audit empty, private receipts/generated code ignored,
reviewed framework patch unchanged and nothing published.

## 2026-11-28 — actual Main handoff, third loop and SASCORE return

New -MainAfterModeWait commits the real staged display109->Main100 handoff at
50050, parks109 until66734 and restores Main088F0EE0. Exact full CPU/RAM/VRAM,
all saved contexts and scheduler counters checked. Original Main third loop
advances counter2->3, completes four manager lock/unlock pairs and seven actual
live-worker queries, and stages vblank66734. Only net RAM change is the counter;
earlier loader66684/input50868 retained. First native run passes in
main-after-mode-wait-first.log. No game corpus or service implementation change.

New latest -SascoreReturn declares the third neutral diagnostic sample at50868,
checks all three retained records and next input67552, then asks the existing
idle scheduler to arbitrate. Main's actual vblank commits, DevModule102 resumes
at66684 before Main/display66734. Original loader success branch advances
index1->2 and original mapper requests302 at utility stub08A2F420/RA0891D848.
Full mapper/import CPU predictions and complete RAM/VRAM match. Stops honestly
at Utility module backend unavailable: 0x00000302; loaded remains{300,301},
loads2/attempts4/unavailable2. No ATRAC load or result is invented. All saved
contexts and exact scheduler accounting checked. First run passes native
exit10 in sascore-return-first.log with no compiler/native assertion failure.

Display mode wait66734 stays pending, framebuffer04088000/512/RGBA8888 stays
latched once, Main vblank66734 and SoundMain semaphore contention retained.
Complete GE register/list state unchanged; no new rendering or presentation.
CPU remains selected native AOT with fixed VFPU helpers; existing PSP memory,
service, interrupt, timing and GE models remain. No interpreter/JIT or guest
patch. See docs/main-mode-sas-return-review.md. Next302 contract needs separate
allocation/version/load-state implementation, as earlier module review records;
isolated PCM decoding is not proof of that contract. Framework patch unchanged.

Full -SascoreReturn reproduction passes all prerequisite suites,24 angle cases,
18 tangent inputs/AOT butterfly fixture, nine matrix/cursor cases, ready-peer
display tests/18 refusals, fresh321-body/217-wrapper generation/compilation and
actual native diagnostic exit10 (sascore-return-full.log). No failure in this
batch. Reviewed external framework diff matches patches/framework-fixes.patch;
tracked-asset audit empty, private receipts/generated code ignored. Nothing
published. Current exact boundary is302 at66684, before Main/display66734.

## 2026-11-28 — ATRAC302 resources and actual display-mode completion

Inspected pinned PPSSPP8a78c7b actual utility and ATRAC notification source;
private source copies/hashes recorded in docs/atrac-module-load-review.md.
Web fetch failed; permitted public-source download succeeded. New opt-in302
load-state contract reserves0x8000 through the shared thread/partition UserMemory
allocator, records version105/CRC0/BSS67C/six256-byte contexts, clears precisely
1536 bytes and requests the existing25000us timed result. No codec/API/voice
initialized. Invalid scheduling/dependency/allocation/backing refuse before
resource/RAM publication; duplicate checks real ownership and preserves bytes.
Conflicting provider/contract registration refuses. No-memory fallback and
unload are not implemented; unsupported paths stop explicitly.

Test-UtilityModules now includes dirty-sentinel ATRAC load tests: real lowest
gap/shared ownership, metadata/exact clear, idle and peer waits, earlier display
timers and duplicate preservation. Ten actual FFIV ATRAC NIDs remain unbound,
unload remains unavailable. First21-refusal suite passed in
atrac-module-load-first.log. Review added unsafe duplicate timing and changed
arena-bound cases (23 refusals total), and strengthened duplicate range checks.
Initial full reproduction passed atrac-module-load-full.log. Further review
caught generic backing accepting VRAM/cached RAM aliases. Explicit physical
main-RAM range checks and two refusals added;25-refusal suite passes in
atrac-module-load-range-review.log. No compiler/native assertion failure.

Latest -AtracModuleLoad reuses321 AOT bodies/217 wrappers. At actual302 import
66684 it enables/retries the justified contract with no guest patch, checks
allocation09F0A000..09F12000 and all previous reservations, complete CPU/RAM/VRAM
and loaded{300,301,302}/loads3/attempts5/unavailable2. Loader stages91684. Actual
idle arbitration releases display/Main66734 first; timer order selects109,
Main100 ready. Existing mode completion guard completes once at exact owner
PC08A0EFC4, no native epilogue executed yet. Every saved context and scheduler
counter retained/checked. First native run passed exit10 in
atrac-module-load-native-first.log, without compiler/assertion failure.

Input67552/three unread neutral records, contended SoundMain4000 and single
latched04088000 framebuffer retained. GE registers/lists unchanged. No pixels,
decode/playback or CPU interpreter/JIT; existing PSP host models retained.
Next actual display continuation needs enabled-buffer branch and context4 GU
predictions, preserving ready Main/input67552/loader91684. Framework unchanged.

Final full reproduction passes25 ATRAC refusal cases, all prerequisite suites,
24 angle cases,18 tangent inputs/AOT butterfly fixture, nine matrix/cursor cases
and ready-peer display suite/18 refusals, then fresh321-body/217-wrapper
generation/compilation and actual native diagnostic exit10. Receipt:
atrac-module-load-reviewed-full.log. No compiler/native assertion failures.
Framework diff matches reviewed patch, tracked-asset audit empty and private
game/source/generated/receipt files ignored. Nothing published.

## 2026-11-28 — bounded resumed-display framebuffer checkpoint

User requested a smaller batch with14 percent usage remaining. New latest
-DisplayModeBufferRequest reuses321 bodies/217 wrappers, actual display109
continuation08A0EFC4 at66734. Original enabled branch reads real globals and
calls08A2F6B0/RA08A0F010 with04088000/512/format3/deferred1. Full original entry
and actual result CPU/FPU/VFPU/control predictions pass, complete RAM/VRAM
unchanged. Real existing service queues framebuffer83417, requests1->2; current
buffer and single earlier latch retained. No new service implementation.

Explicit post-import diagnostic observer stops after the successful API effect:
Display framebuffer request checkpoint. This is deliberately not a natural
missing-service stop, wait, completed native epilogue or new frame. Generated
wrapper only writes PC=RA when not stopped, so final PC remains import08A2F6B0
with result0 and original RA. Future longer profile must replay from08A0EFC4
with pause disabled, not reissue the import or patch PC. Source wrapper guard
inspected. See docs/display-mode-buffer-request-review.md.

Ready Main100, input67552/three unread records, loader91684, pending buffer83417,
all saved contexts, allocations, scheduling counters and contended SoundMain
4000 retained/checked. Complete GE state unchanged. First fresh host/native
run passes exit10 in display-mode-buffer-request-first.log, no compiler/native
assertion failure. No guest/service shortcut or CPU interpreter/JIT added.
Next native epilogue and GU context4 writes remain to predict. Framework unchanged.

Full -DisplayModeBufferRequest reproduction passes all prerequisite suites,
25 ATRAC refusals,24 angle cases,18 tangent inputs/AOT butterfly fixture, nine
matrix/cursor cases and18 display-peer refusals, fresh321-body/217-wrapper
generation/compilation and actual native diagnostic exit10. Receipt:
display-mode-buffer-request-full.log. No compiler/native assertion failure.
Framework patch unchanged, tracked-asset audit empty, private files ignored.
Nothing published; bounded batch ends at the documented post-import pause.

## 2026-12-01 — standalone AOT runner (Phases A–F: FMV, gameplay, battles, save/load, collection)

Built and verified the standalone native Windows AOT runner (`runner/`, built via
`scripts/Build-Runner.ps1` into `build/runner/ff4_recomp.exe`) compiling all 188
auto-generated AOT units (`150,611` registered functions, `208` HLE imports) with
strict fail-closed HLE/GE/PRX boundaries and zero external runtime DLLs.

### Summary of verified phases

- **Phase A (Core Runner + VFPU4 RNG + 64-bit `madd`/`msub`)**: Cooperative PSP
  thread scheduler with microsecond virtual event clock, read-only ISO9660 `disc0:`,
  writable `ms0:`, and reviewed framework fixes in `patches/framework-fixes.patch`
  covering Allegrex VFPU4 MT19937 RNG (`vrnds`/`vrndi`/`vrndf1`/`vrndf2`), `vi2us`/
  `vi2s`, and 64-bit `hi:lo` carry/borrow for `madd`/`maddu`/`msub`/`msubu` (all
  backed by unit tests in `external/framework-1/tests/test_main.cpp`).
- **Phase B (GE Software Rasterizer + Win32 Window)**: Direct-VRAM software
  rasterizer (`runner/src/gpu/`) with `CALL`/`RET`/`ORIGIN`/`BASE`, stall-address
  resumption, `GU_SPRITES` mirroring and flat-v1 color, `CLEARMODE`, CLUT4/8/16/32
  textures, `TRXKICK`, headless PNG capture (`--dump-frame`/`--dump-every`), and
  optional Win32 display/input window (`--window`, `--scale`, `--pace`).
- **Phase C (Audio Stack)**: `sceAudio`, `sceSasCore` (reusing FF4's verified
  `SasCoreServices`/`SasPcmMixer`/`SasEnvelope`/`VagDecoder`), statically linked
  `at3_standalone` ATRAC3/ATRAC3+ decoding, cooperative microsecond audio blocking,
  and low-latency WinMM host playback in `--window` mode.
- **Phase D (`sceUtility` Dialogs & Savedata)**: Complete PSP dialog lifecycle for
  `MsgDialog`, `Savedata` (modes 0–22 backed by `--ms0/PSP/SAVEDATA/`), `Osk`,
  `GamedataInstall`, and `Screenshot`, with 32-bit-safe capped Memory Stick free
  cluster reporting.
- **Phase E (`scePsmfPlayer` + H.264 FMV)**: Integrated MIT PSMF demuxing, Windows
  Media Foundation H.264 decoding (`h264_mf.c` via dynamic `LoadLibrary`), ATRAC3+
  FMV audio, and deterministic `--inject-input` testing through `FF4TA_DEMO.pmf`,
  Collection menu, Title Screen, and 3D Red Wings overworld.
- **Performance, Frame Pacing & Audio Low-Latency Overhaul**: Profiled and fixed
  software rasterizer bottlenecks (raw-VRAM color/depth pointers, early-Z rejection,
  content-validated decoded texture cache, persistent present buffer, AOT production
  fastpaths, optional `-ReleaseOpt`), improving 3D Red Wings overworld frame time
  by **20.3×** (`105.59 ms/f` / `9.5 FPS` → `5.19 ms/f` / `192.5 FPS`). Added
  `timeBeginPeriod(1)` hybrid sleep+spin-wait 59.94 Hz pacing, live FPS title
  reporting, and separate WinMM write/seal audio timelines.
- **Phase F (Deep Gameplay, `BEZIER`/`SPLINE`, Save/Load Round-Trip, Collection)**:
  - Uncovered and implemented bicubic `GE_CMD_BEZIER` (`0x05`) and Cox-de Boor
    cubic `GE_CMD_SPLINE` (`0x06`) patch tessellation during `Red Fang` and
    `Blue Fang` battle animations (with unit tests in `runner/tests/test_gpu.cpp`).
  - Added compact repeating `--inject-input <v:b:d:period:end>` syntax.
  - Visually verified Baron Castle gameplay (Cecil movement, Guard NPC dialogue,
    Pause/Equipment menus, Rosa & Cid cutscenes, Cecil's Bedchamber night scene,
    Kain joining; profiled `12000..13000` at `5.40 ms/f` / `185.1 FPS`), scripted
    airship battles (`6200..6700` at `8.50 ms/f` / `117.6 FPS`), and playable
    World Map random ATB battle (`Goblin ×3` → `42 EXP earned.`, `35 Gil`, battle
    ATRAC3+ BGM & SAS SFX; profiled `4020..5020` at `2.56 ms/f` / `390.1 FPS`).
  - Verified full Save & Load round-trip via `--ms0`: saved `Data 01` on the World
    Map (`ULUS10560FFIV/PLAYDATA.4` + `ULUS10560System/PLAYDATA.ALL`), restarted a
    fresh `ff4_recomp.exe` instance, confirmed `Load` menu (`Data 01 | 2026/12/01 |
    Lv 10 | Time 0:07`), reloaded directly onto the World Map, and completed a
    subsequent battle.
  - Verified **`-Interlude-`** and **`THE AFTER YEARS`** both launch directly
    through `main.elf` (zero additional PRX overlays) into their title screens and
    in-game prologues with separate ATRAC3+ BGM.

All four runner unit suites (`test_gpu`, `test_audio`, `test_utility`, `test_psmf`),
the framework suite (`psprecomp_tests`), and the historical bounded boot-probe and
component regression suites remain green. Private assets, captures, and generated
code remain untracked under `local/` and `build/`.
