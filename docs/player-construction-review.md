# Native player allocation and worker handoff — 2026-11-15

Follow-up: the probe now includes the outer processor and reaches unbound
audio output. The original 196-unit checkpoint below is retained as history;
see player-outer-review.md for the current 202-unit scope and limits.

The source setup method 0892A328 has no explicit direct caller in the static
scan. Its relocated callback pointer is at 08ACA090; the next callback pointer
08ACA098 is 0892A50C. The inspected dispatcher at 0892A91C indexes eight-byte
records starting at 08ACA074 using source state +24 and calls through 0892A958.
Thus states three/four select setup/handoff. The probe verifies the two actual
relocated pointers, but does not execute this dispatcher or the entire handoff
callback. Static scans alone do not prove normal reachability.

Inspection of callback 0892A50C shows registry lookup, volume/source controls,
decoder/source transfer to 0892B150 and worker signaling. If a player is absent,
it can call factory 0892ACBC. The factory allocates a registry table, player,
shared mutex, aligned ring/work buffers and requests a worker at slot index+6.
This turn tests that factory using real live boot state, rather than supplying
a guessed initialized player or allocator.

Build-PlayerConstructionProbe.ps1 extends the generated 190-routine canonical
corpus with six complete guarded AOT units: player reset 0892AAD8 (48 bytes),
constructor 0892AB20 (19C), factory 0892ACBC (17C), source validity 08929050 (38),
playback entry 08932E68 (50) and player lookup 0892B014 (18). This 196-routine
diagnostic corpus remains separate from normal boot's 190 routines. Aligned
allocation 08930D4C and the allocator/lock/thread services already exist in the
canonical corpus. No allocator or native game helper is replaced with success.

The dedicated FF4_PLAYER_CONSTRUCT_PROBE harness reaches the already checked
--thread-args boot checkpoint and invokes factory(index=0, flags=0) on the live
Sound-Main thread. It uses the real game heap, initialized manager, source
registry, mutex registries and scheduler. Invocation is a diagnostic experiment;
the normal game has not requested playback here. The harness exits after its
checks and never resumes the original boot call chain.

The factory creates five distinct live allocations, independently checked
against the complete used/free heap partition:

| Purpose | Heap payload bytes | Checked contents |
| --- | ---: | --- |
| Registry table | 64 | Player zero published, other slots null, count one |
| Shared lightweight mutex | 64 | Native constructor and host/guest registration, unlocked |
| Player object | 240 | Defaults, zeroed controls, ATRAC ID FFFFFFFF |
| Ring backing block | 4160 | Aligned 4096-byte region, zeroed |
| Work backing block | 8256 | Aligned 8192-byte region, zeroed |

Both buffers are 64-byte aligned. Their game alignment tags recover the exact
owning allocation payloads, not just arbitrary ranges within the heap. Heap
accounting moves from 101 blocks/57872 used bytes to 106/70656. Source zero's
byte C6 is cleared by actual factory code; its other 223 bytes and all 224 bytes
of source one remain identical. Player contents, buffer zeros and distinct
ownership are checked. Every previously used heap payload remains byte-identical
except the one expected source flag, with its original allocation size retained;
the new blocks cannot alias old live allocations. The allocation stage is not a byte-for-byte prediction
of every unrelated RAM/stack write.

The initial test incorrectly assumed the worker already existed among the BGM
threads. The checked native data/code disproved this: playback slots 6..8 use
entry 08932E68, whereas BGM slots 9..11 use 08932EB8. A new higher-priority
playback worker is actually created. The test was rewritten around its real
priority handoff, rather than forcing the factory to return or pretending the
existing BGM worker satisfies the request.

StartThread creates UID 109, priority 10 hex, with a 32-KiB stack and an owned
four-byte argument containing source index zero. The game table's slot-six UID
is still FFFFFFFF because the parent is parked before its commit at 089324A0.
The pending handoff is 106→109. There is no artificial parent return, table
commit or manufactured worker success.

After native stacks unwind, the real ThreadServices handoff activates the new
worker. Original entry instructions read its owned argument and call the real
player lookup; the resulting pointer is passed to 0892BB30. That outer processor
is deliberately absent from this diagnostic corpus, so execution stops with
`No recompiled function registered at 0x0892BB30`. Full CPU/RAM match the expected
worker prefix exactly: two real stack-save words, register values, saved RA,
GP, HI/LO and FPU/VFPU state. The parent's saved context, uncommitted game UID,
heap usage and virtual clock remain intact. The worker has not processed or
decoded audio and the factory has not returned.

The new build is included by Build-ModuleContractProbe.ps1. Reproduce with
`./scripts/Build-PlayerConstructionProbe.ps1` after generating the canonical
boot corpus. It compiles the harness first, then AOT object and links, so harness
errors fail before the larger generated-code compilation.

Failures recorded during development: the initial script collided with the
PowerShell array Address method while accessing an address field, corrected
to explicit per-row numeric parsing; C++ multi-variable auto declarations
mixed counter widths, corrected to separate declarations; one new indentation
warning was fixed. An initial worker-slot assertion then exposed the BGM/
playback distinction above. Logs remain private under local/reports/:
player-construction-build.log, player-construction-second.log,
player-construction-debug.log and player-construction-handoff.log.

The complete revised build passes: player-construction-handoff-build.log. It
reports 79 existing harness/service/generated-code warnings, the same categories
recorded in atrac-manager-context-review.md. Final ownership/tag checks pass
after recompiling just the changed harness and relinking the unchanged AOT
object: player-construction-final-build.log and player-construction-final.log.
That harness compilation reports eight existing service/harness warnings and
none from the new check header. Normal baseline remains expected AVCODEC exit
ten with CPU/RAM/semaphore intact: player-construction-native-baseline.log.
The unchanged full build chain was not rerun.

No title/frame, gameplay, saves or normal audio output. No CPU interpreter/JIT
fallback or new normal module capability is enabled. Host PSP service and
hardware models remain required. Game files, generated game code, executables,
objects and logs stay ignored; nothing published.

Next: review the actual outer processor 0892BB30 in this newly created worker's
context, including source control, synchronization, post-processing and output
requirements. Normal source loading/SetData, mixer coordination, shared-ME
timing and broader multi-thread integration remain separate unresolved work.
