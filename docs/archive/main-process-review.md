# Native main-object processing — 2026-11-16

Follow-up: `-MainTail` now executes the tail's actual flag-clear path and returns
to its caller. `-MainReady` also translates the native state predicate and device
getter, reaching0x088FEB8C. The192-unit profile below remains available. See the
[tail/state-check review](main-tail-review.md).

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -MainProcess -IsoPath
'<your ISO path>'`. The optional switch uses a separate ignored output folder,
local/main-process-probe, preserving the preceding getter-only profile. The
script validates the known ISO/ELF hashes, regenerates192 game routines and217
import wrappers, builds, and checks the exact native boundary. The existing
framework and190-routine DevResume corpus remain prerequisites.

## Inspected code and actual path

The complete processing function spans0x088F74CC through0x088F76B4 inclusive:
0x1EC bytes including its final return delay slot. The next instruction begins
a different stack-frame function. Its integer/branch instructions are supported
by the selected translator. Its sync-lock/unlock wrappers0x08931F54/0x08931FBC
are already recompiled. Other direct helpers remain untranslated:0x089208E8,
0x08920910,0x08920AF4,0x088F7324 and0x088F70F0. They retain explicit missing-code
stops if reached; adding this body does not supply all of its branches.

The actual initialized object has pending flags0x10E4, zero current flags and
zero bytes at offsets4 and20..23. Native code increments global counter
0x08AC9678 from0 to1, locks the real object mutex, copies pending flags into
the object's first word and follows the real mask/branch path. In this path it
does not enter the other untranslated state-transition helpers. It unlocks,
then calls0x088F70F0. Execution stops at that missing helper, before its body.
No game result, branch, callback, instruction or helper is replaced on the host.

The new corpus extends the actual cold-boot continuation from the preceding
AVCODEC load profile. DevModule stays parked until41684; user_main UID0x100
runs at virtual time16684. SoundMain remains due16800. No timer or priority
transition is bypassed; automatic CPU instruction-time accounting remains a
separate unresolved limitation of this diagnostic runtime.

## Checks and results

Read-only observers at both dispatch and chained-call boundaries verify the
getter's complete expected CPU and unchanged RAM before processing starts.
They count the actual processing entry and native lock/unlock wrappers, without
stopping execution or changing guest state. Scoped cleanup removes both hooks
on success or exception.

The independent expected final RAM image applies only the instruction-derived
stores: counter, object flags, four processing-frame words and three words in
the sync/LW-mutex wrapper frames. Every other byte must remain identical.
Expected final CPU predicts all modified argument/result, saved, stack and
return registers; comparison covers all integer/FPU/VFPU state, not just the
reported fields. These checks pass at exact missing-helper0x088F70F0,
RA0x088F76A4, SP0x09FDF9F0. All saved thread contexts remain unchanged.

Host lightweight-mutex accounting increases by one lock and one unlock, with
no create. Guest recursion/workarea count and owner return to their original
unlocked state. Earlier module/heap/worker/semaphore checks also pass.
Final evidence: local/reports/main-process-final.log.

An exploratory difference printer initially labeled RAM addresses using
0x08800000 rather than GuestMemory's physical base0x08000000, shifting its
printed labels by8MiB. It did not change guest state. The printer was removed;
final expected-memory validation uses GuestMemory::kPhysicalBase and the
independently inspected store addresses. Exploratory log
local/reports/main-process-first.log is not the final validation evidence.

The preceding191-routine getter-only profile was also rebuilt and run to ensure
its original missing-processing boundary remains intact:
local/reports/main-process-getter-regression.log. Utility state/timing tests run
through the same reproducible scripts. The unchanged full audio chain was not
rerun. No dependency or framework patch changed.

Next: inspect/recompile the tail helper0x088F70F0 and validate its actual flag
path before resuming the processing epilogue. If an unsupported status/report
or PSP service path is reached, stop there and implement its real contract.
Do not skip it to finish the loader wait. Module301/302 remain separate work.

PSP memory, kernel scheduling, timers and service/hardware behavior remain host
models. Game CPU execution remains AOT with no interpreter/JIT fallback. All
game inputs, generated code, binaries and logs stay ignored; nothing published.
