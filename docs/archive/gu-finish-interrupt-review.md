# Original list finish, state processing and finish interrupt

`-GuFinishReturn` passes the full reproducible build, all prerequisite tests
and the native checkpoint: `local/reports/gu-finish-return-full.log`. The corpus
contains280 AOT bodies/217 import wrappers. The original finish wrapper,
mode-dependent body, stall-update helper and finish callback have been added.

Original mode0 code follows table08AB545C to08A0ED64, writes FINISH0F000000 and
END0C000000 at48AFE404/48AFE408, advances its pointer to48AFE40C, and requests
sceGe_userE0D68148 for actual queued list35000001. Thirty native entry boundaries
and full CPU/main-RAM/VRAM match before binding that formerly missing service.
No game stores or result were injected to reach it.

The new service supports only the first release of a single initially stalled
state-only list ending exactly at the supplied stall pointer. An explicit
transactional synchronous/no-charge diagnostic policy is required. Reads stop
at the new stall; malformed packets, draw/control/transfer commands, other active
lists and unsupported interrupt states refuse atomically. Callback descriptors
and submission options are retained. Independent fixture tests cover real
registration/enqueue, aliases, terminal boundary, a null finish handler and17
atomic refusals. Native processing of the51 original words matches a separate
raw-register prediction, including unchanged matrices/address/cache state.
Main RAM and VRAM remain unchanged. This is PSP GPU state emulation, not a
renderer or a cycle-accurate GPU.

The actual descriptor names finish callback08A0FEE8 with argument08AF6150.
The service queues its token/FINISH/END PCs and descriptor, prepares the native
update return, and stops with the list incomplete. It does not discard a
nonzero callback or return a completed-list result before delivery.

A separate bounded dispatcher runs only at this unwound normal-thread boundary.
It requires the actual compiled callback and an empty user-handler pointer,
refuses nested IRQs, and reserves1024 bytes through the existing guest allocator.
Its diagnostic interrupt stack is isolated from all existing allocations.
The CPU mask/context blocks thread handoffs during the body. The callback gets
token0, descriptor argument08AF6150 and third argumentEND+4=08AFE40C under the
verified SDK06030510 profile. A host kernel-return trampoline stops on the real
callback's return; it does not replace the callback body. The original13
instructions execute their actual empty-user-handler branch.

Full raw CPU/FPR/VFPU, stack stores, every main-RAM/VRAM byte, allocator
reservations and scheduler state are checked before restoring the interrupted
worker. Reserved scratch is restored/released, the finish event is cleared,
and the list becomes complete. Publication is deliberately deferred until the
verified callback return; the inspected reference marks completion at interrupt
start. This narrower diagnostic profile is observationally sufficient for this
empty-handler path and makes no general interrupt timing/stack-fidelity claim.
Unknown user handlers, signals, nested interrupts and a general PSP interrupt
controller remain unsupported.

The ABI and FINISH/END ordering were inspected in primary
[PPSSPP GE interrupt code](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceGe.cpp)
and [GPU command processing](https://github.com/hrydgard/ppsspp/blob/master/GPU/GPUCommon.cpp).
Those are semantic references, not code substituted for the original callback.
Dispatcher fixture tests cover old/new SDK argument policy, exact IRQ-stack/CPU/
RAM/VRAM/allocator restoration, seven atomic begin refusals and unsafe-return
preservation of the in-flight event. The native run separately verifies the
actual recompiled callback, not the fixture function.

Finally the interrupted original update helper and finish body resume. Native
SuspendIntr/ResumeIntr execute once, the original parent mode is restored to-1,
current GU context becomes null, and the original function returns size204
bytes. Complete predicted CPU/RAM/VRAM and completed GPU list state match at
the next uncompiled GU sync wrapper08A0F49C, RA0891EA70. Virtual time stays33367;
Main100 remains ready, SoundMain waits on4000, loader102 waits until41684, and
the input sample remains unread. No framebuffer or rendering was added. All
guest code is AOT; no CPU interpreter/JIT fallback is involved.

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -GuFinishReturn -IsoPath '<own ISO path>'
```

Earlier `-GuFinish`, `-GeStallUpdate` and `-GeFinishCallback` profiles retain
their deliberately earlier boundaries. Native exit10 means their specified
diagnostic checks passed, not playable-game compatibility. Game data/generated
sources/logs remain ignored under `local/`, and nothing was published.

Recorded build failures: a synthetic test used a capturing lambda where the
runtime requires a function pointer; a native checker declared unlike types
in one `auto` declaration. Fixed the fixture and split declarations, then reran
tests/native code successfully. No guest instruction or return value changed.

Next original sync wrapper08A0F49C is108bytes, mode table08AB5470. Actual mode0
targets08A0F4C8 and calls DrawSync08A2F680. The existing completed-list service
is scoped to the earlier initializer caller, so it needs a separately checked
new caller/frame binding. Its completion/retirement contract may only succeed
from this genuinely processed, callback-completed state. Then inspect the
original subsequent callback-configuration call08A0F460; do not bypass it.
