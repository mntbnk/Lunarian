# Timeline-connected Output2 waits — 2026-11-16

Output2TimedIdle connects the explicit ideal-sample timeline to ThreadServices
in a new isolated import probe. The earlier Output2Idle fixture adapter remains
as independent regression coverage; its arbitrary 200us/150us policy is not
used by this new adapter. Both remain absent from the normal FFIV host.

The fixture creates/starts a single VFPU-enabled modeled worker using actual
import trampolines, module GP, reserved PCM/name storage and an owned stack.
Reservation uses the real Output2 import wrapper and the tested timeline. The
first blocking-output import returns 512 and arms the first scheduled 64-frame
event. No PCM is consumed or virtual time advanced by that immediate return.

service_running processes an explicitly supplied due event only at a stopped
native boundary with the validated running caller. It updates the privately
owned queue/phase and produces an owned PCM block without changing CPU, guest
RAM, thread state or caller-controlled virtual time. Late events are serviced
one at a time with their original timestamps. A due event must be serviced
before another submission; backward/overdue submissions are rejected rather
than silently reordering syscalls and audio.

When a second submission must wait, it is staged privately with its receipt.
The adapter computes the descriptor-completion deadline from the already-armed
phase and remaining head frames. It never starts a new duration at the wait
call. Full CPU/RAM and thread/queue/clock metadata are saved before publishing
the queue and parking the caller. A timeline lease blocks outside mutations.

After Runtime::run has unwound, step(exact_event_token) can jump the exclusive
idle clock to one scheduled block. Each step validates saved UID/generation,
callback/dispatch state, queues, thread metadata, CPU/FPU/VFPU, full RAM, clock
token, observation time and timer serial. It consumes privately, checks the
receipt boundary and revalidates before publishing. Intermediate blocks advance
queue/phase/time but leave the import result and caller parked. Only the block
that completes the head descriptor picks up its receipt, writes v0 and saved
return PC, and restores running thread context.

These are diagnostic waits represented with delay_until/timer metadata; no
sceKernelDelayThread call or new general kernel audio-wait implementation is
claimed. One timer serial is spent per staged caller wait, not per audio block.
Channel/clock progress is transactional per block, not an all-wait rollback.
Destroyed pending drivers explicitly halt with unresolved thread/queue state
and release only their internal lease. Already-consumed samples and elapsed
virtual time are retained, never rolled back or treated as a completed call.

The main test starts at time100, services the first block at1552, and submits
the second buffer at2000. Its completion remains11710 from the original anchor.
Seven more block events complete the first descriptor; no earlier block wakes
the caller. A late active-caller service at20000 catches up five blocks without
rephasing. A submission at20001 waits only for the last three head blocks,
ending23320. Two actual modeled caller resumptions, 16 total blocks, two spent
wait serials and exact FIFO PCM are checked. No per-call latency fixture
determines these completion deadlines.

Other tests cover null drain and fresh idle restart, 18 rejected request contexts,
stale tokens, changed callback/thread/timer/CPU/VFPU/RAM, leased mutation/reentry,
wrong Runtime, no premature result and saved caller returns. A pending driver
destroyed after one consumed block retains that progress and its parked caller.
The first build passed with one new misleading-indentation warning in test
setup; split the two loops and the final build passes without warnings.

Important limits: the profile is still ideal 64-frame/44100-Hz sample timing,
not CPU-cycle-rounded PSP timing. Tests explicitly set virtual time to simulate
instruction accounting; no real instruction hook advances it automatically.
Running service must be called after native execution returns, not reentrantly
from inside a translated call. There is no shared event scheduler, other active
workers/mixer channels, device sink, rate conversion, call-cycle cost or general
release/cancel cleanup. Dependencies must outlive cleanup. The adapter refuses
other scheduling states rather than pretending normal multi-thread output works.

Test-Output2TimedIdle.ps1 generates zero game-body units and 217 actual import
wrappers. This proves queue/timeline/thread-service integration, not execution
of the game's outer worker in this adapter or music playback. Synthetic PCM is
used; no game asset is embedded. The existing 202-routine worker and three-unit
SDK/SAS probes remain separate, with their capability/layout stops intact.

Initial result/warning: local/reports/output2-timed-idle-first.log and its error
log. Final expanded tests: output2-timed-idle-final.log, error log empty. Existing
timeline, old fixture-wait, descriptor and SDK/SAS-refusal regressions pass:
output2-timed-idle-timeline-regression.log,
output2-timed-idle-fixture-regression.log and
output2-timed-idle-sdk-regression.log. The main module build includes the new
suite; its unchanged full chain was not rerun. No new dependency installed.

Normal host remains at expected AVCODEC exit ten with CPU/RAM/semaphore intact:
output2-timed-idle-native-baseline.log. Main corpus stays190. No title/frame,
gameplay, saves, normal audio submission or Windows sound. Host PSP service/
hardware models remain required; no CPU interpreter/JIT fallback. Private data,
generated code, binaries and logs stay ignored; nothing published.

Next: introduce actual instruction/event boundary accounting and validate shared
multi-thread ownership before binding the native worker's output path. SDK/SAS
representation and normal module capabilities remain unresolved.
