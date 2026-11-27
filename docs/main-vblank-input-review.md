# Main's second loop and input before its vblank

The `-MainAfterDisplay` checkpoint follows actual Main100 from088F0EE0 at33367.
No additional game bodies are needed beyond the existing283 AOT bodies/217
import wrappers. Original root processing088F74CC increments
08AC9678 from1 to2, retains pending flags10E4 and takes its unchanged-object
path. Original tail, predicate and idle storage processing execute four real
mutex acquire/release pairs, followed by the loop getter and seven actual live
worker queries. Their host results are checked, not overwritten. Main requests
vblank and stages its own wait for50050. The full CPU and RAM prediction matches;
the counter is the only net RAM change across this loop, and VRAM is unchanged.
The residual stack writes are idempotent for this repeated caller path. Original
root/tail entry CPU states and route ordering are also checked. Saved worker
contexts, GPU state and the contended SoundMain semaphore remain unchanged.

The first guard incorrectly expected absent-card flags; earlier verified
capacity initialization and the disassembly show the actual ready card flags
are1. Correcting that checker expectation allowed the source-inspected idle
storage path to be validated. Guest flags were not changed. Private receipts:
`main-after-display-discovery.log` (explicitly exploratory, deliberately fails),
`main-after-display-first.log` (wrong guard), and
`main-after-display-corrected.log` (checked pass).

The next event is input34185, before DevModule41684 and vblank/framebuffer50050.
The previous idle sampling operation supported delay/semaphore waits but refused
the distinct idle-vblank stop. It now accepts an explicitly enabled staged
vblank with the correct next phase, preserving its wait kind, timer order,
saved CPU and deferred accounting. Incorrect phase/stop/policy, unsafe contexts,
pending callbacks and earlier or coincident events continue to refuse.

`Test-VblankInputEvent.ps1` stages a real vblank service request, checks exact
input delivery, preserves both vblank waits, and selects the earlier module
timer afterward. Thirteen unsafe cases must refuse without changing CPU, RAM,
VRAM, sample state, time or staged wait. Initial fixture expectations mixed up
peek history versus unread records and digital axes versus supplied analog
axes; those test expectations were corrected. The handoff deadline field names
the parked caller's deadline50050, not the selected module timer41684. Corrected
tests pass in `vblank-input-tests-corrected2.log`.

The native `-MainVblankInput` profile delivers an explicit neutral sample at34185
on Main's actual staged wait. Both retained neutral records17502/34185 are
verified. A subsequent timer operation uses the pending framebuffer deadline as
an external-event limit and selects DevModule102 at41684/PC0891D848. Main100 and
display109 are parked until50050, both tagged as vblank waits. Timer/accounting
increments, selected CPU, every saved context, full RAM/VRAM and the unchanged
pending framebuffer all match predictions. The module's selected continuation
is not executed by this checkpoint. Fast receipt: `main-vblank-input-first.log`.
The full reproducible build, all prerequisite suites and native diagnostic
exit10 pass in `local/reports/main-vblank-input-full.log` (283 bodies/217 wrappers).

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -MainVblankInput -IsoPath
<your-ISO-path>`. The full profile also runs the earlier controller scheduling,
service and native startup prerequisites. These are explicit diagnostic input
events and host PSP service/timer models; live keyboard/controller polling has
not been attached. There is no CPU interpreter or JIT fallback, framebuffer
latch or host presentation added by this step.

Next inspect the real DevModule continuation and preserve the framebuffer50050
event before input50868. Future nonempty GU user callbacks still require their
original bodies and supported interrupt delivery; they must not be discarded.
