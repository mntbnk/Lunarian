# Staged complete-buffer SetData — 2026-11-15

Rechecked the actual setup routine 0892A328–0892A50C and explicit import call
sites in the pinned main ELF. After acquiring its object lock, it requests
ATRAC3+ (0x1000), writes the ID to object +AC and passes source/size from +0C/+10
to SetData at 0892A3B0. WRONG_CODECTYPE (80630007) leads to release/reallocate
as ATRAC3 (0x1001) and retry at 0892A3E8. Subsequent states query second-buffer
requirements, sample/loop limits and output properties. This turn inspected
those instructions; it did not execute the full source-setup routine or capture
normal in-game source pointers.

The pinned [PPSSPP reference](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAtrac.cpp)
analyzes the source and codec match, synchronizes with the SAS mixer, installs
the decoder and delays the result. Its delay depends on codec initialization,
skipped frames, clock scaling and ME scheduling. First-frame decode failures
have different timing from analysis failures. This is reference-emulator
behavior, not measured PSP timing. Our diagnostic job deliberately withholds
the new track until completion; it does not reproduce that reference's
publication order under concurrent mixing.

scripts/atrac-setdata-job.hpp adds an isolated complete-buffer load job. It uses
the existing bounded real RIFF/FFmpeg loader on private RAM. Preparation can
perform substantial synchronous host work, but publishes no guest RAM, CPU
result, new track or cursor reset. A fresh ID still has no usable track; an
existing ID retains its old cache and playback position. Only after successful
preparation does the job acquire the registry's exclusive lease and serial.
The same lease excludes both decode and load operations across both slots.

Completion requires the exact caller/thread generation and execution flags,
an explicit elapsed deadline, matching lease and unchanged full CPU/RAM.
It installs the owned track/source range and writes v0=0 only. It changes no
guest bytes, PC, clock or scheduler state. Cancellation/destruction drops the
candidate and lease; it preserves the old track and never rolls back external
CPU/RAM changes. Shared state survives adapter-facade destruction; Runtime
must outlive the job. Snapshots are not write-history/ABA guards or a concurrent
memory model. There is no HLE binding or successful utility-module provider.

Unsupported IDs, ranges, malformed RIFF and decoder failures are explicit host
refusals with no staged publication. They are not fabricated PSP error results.
This path still supports only bounded complete stereo ATRAC3+ buffers and eager
owned PCM caches. ATRAC3 fallback, streaming/second buffers, PSP codec memory
accounting, mixer synchronization and actual SetData error/timing semantics
remain unsupported. The deadline 500 in tests is a fixture, not a latency
recommendation or real asynchronous decoding.

Test-AtracSetDataJob.ps1 compiles with warnings enabled and tests the four
private menu/PAC1 samples. All pass:

- Invisible fresh/replacement preparation; v0-only completion; first PCM agrees
  exactly with direct loading, including whole RAM and playback position.
- Invalid caller/range/deadline/ID and wrong Runtime refusal; early/stale/wrong
  caller and changed CPU/FPU/VFPU or unrelated RAM refusal.
- Decode/load competition in both directions, registry mutation blocked while
  pending, cancel/destructor/retry, double completion and retained facade state.
- Malformed and genuinely corrupt packet replacement preserve the old track;
  successful replacement resets it only at completion. Later source mutation
  cannot alter the owned PCM.

Initial run: local/reports/atrac-setdata-job-first.log. Final run adds actual
decoder-error replacement coverage: atrac-setdata-job-final.log. Four labelled
`Invalid start bit!` messages are expected corrupt-packet refusals; original
samples pass. No compiler warnings in the new suite. Existing decode-job and
idle-import regressions pass: atrac-setdata-decode-regression.log and
atrac-setdata-idle-regression.log. The main module-contract build includes the
new suite; its unchanged full build chain was not rerun.

Normal host remains at expected AVCODEC exit ten with full CPU/RAM and held
semaphore intact: atrac-setdata-native-baseline.log. Main corpus remains 190;
no new game routines were translated this turn. No title/frame, gameplay, saves
or normal audio. PSP services/hardware still need host models; no CPU
interpreter/JIT fallback added. Game data, generated code and logs remain
ignored, and nothing was published.

Next: connect this staged load to an exclusive diagnostic thread wait and the
real native source-setup caller, keeping actual locks and cache-service
requirements explicit. Normal multi-thread loading/mixing and capability
registration require further work before enabling AVCODEC at boot.
