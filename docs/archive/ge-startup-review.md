# GE startup, EDRAM query and backend assessment — 2026-11-27

The later [GU reset/event-flag checkpoint](gu-state-reset-review.md) adds the
complete reset helper and a narrow creation service. The checkpoints below
remain reproducible historical boundaries; the renderer assessment still applies.

## Native checkpoints

`scripts/Build-AvcodecLoadProbe.ps1 -GeInit -IsoPath '<own ISO>'` adds the complete
original routine 0x08A0E960/0x13C for 243 recompiled routines and 217 import
wrappers. The error-cleanup tails through 0x08A0EA98 are included; the next
function at 0x08A0EA9C is excluded. The previous object/configuration checkpoint
is verified before this body executes. Its actual initialization flag at
0x08AF6180 is zero; the check does not overwrite it to select that branch.

The unbound profile passed at the original EDRAM import: PC 0x08A2F698,
RA 0x08A0E998, SP 0x09FABE40, UID 0x109, with the expected missing
sceGeEdramGetAddr handler. The 48-byte frame's five register saves, all other
CPU state, complete main RAM and complete VRAM matched the prediction.
Evidence: local/reports/ge-init-first.log. A missing service is the intended
diagnostic boundary, not a failed build or a completed graphics initialization.

`-GeEdramQuery` uses the same 243-unit corpus with one additional, narrow host
service. It passed at the next untranslated helper, 0x08A0FF1C, RA 0x08A0E9A0,
with the same SP/UID. The query entry/publication matched complete CPU/main-RAM/
VRAM expectations. Original guest code stored its returned address at
0x08AF6194 before calling the next helper. VRAM remained byte-identical and the
graphics-initialized flag stayed zero. Evidence:
local/reports/ge-edram-query-first.log. The helper's opening stores reset GU
state, including 480/272 dimensions; its complete body has not been added yet.

All earlier heap, mutex, controller/object publication, saved-context and timing
checks remain. Time stays 16684 us with deadlines 16800/17684/41684 us. Both
full builds passed existing prerequisites; the query build also runs
scripts/Test-GeEdram.ps1. Its standalone tests passed backed AOT mirror-boundary
writes and cached/uncached alias reads, full CPU/main-RAM/VRAM preservation,
repeated queries, binding lifetime and an explicitly unbound GE enqueue call.
Evidence: local/reports/ge-edram-tests-first.log and the query build log.
There was no new native compile/runtime failure. Earlier source audits and
this increment changed no framework files or existing service implementations.

## What is implemented

The pinned GuestMemory already allocates a 2 MiB EDRAM image at guest address
0x04000000, supports physical mirrors and canonical aliases, and routes AOT
accesses through its VRAM-aware slow path when the main-RAM fast path declines.
Inspected code: external/framework-1/include/psprecomp/guest_memory.hpp and
src/guest_memory.cpp, particularly construction, resolve/raw_pointer and AOT
accessors. This is memory backing, not a GPU renderer.

The new GeEdramServices binds only sceGeEdramGetAddr (E47E40E4). It verifies
that full existing backing is present, then returns that backing's PSP address.
It changes only v0 and its host query counter. It allocates no fake surface,
executes no display list, registers no callback and reports no GE completion.
The read-only behavior/address are independently corroborated by the pinned
[PPSSPP GE source](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceGe.cpp).
No PPSSPP source was copied or linked. Service-cycle charging is not modeled;
these diagnostic clocks are not a claim of cycle-accurate PSP timing.

## Actual startup requirements

The inspected binary's sequence matches the GU startup structure in the primary
[PSPSDK sceGuInit source](https://github.com/pspdev/pspsdk/blob/master/src/gu/sceGuInit.c).
This is a behavioral comparison, not a claim that this binary uses the current
SDK version. The binary's own branches and cleanup tails remain authoritative.

| Requirement | Actual import/NID | Current FFIV host status |
| --- | --- | --- |
| EDRAM address | 08A2F698 / E47E40E4 | Tested backed address query only |
| Event-flag creation | 08A2F7D8 / 55C20A00 | Tested retained creation; see GU reset review |
| GE callback registration | 08A2F670 / A4FC06A4 | Tested idle descriptor registry; delivery unsupported |
| GE list enqueue | 08A2F678 / AB49E76A | Tested state-only processing and initially stalled registration; no stall advancement/drawing/callback delivery |
| List synchronization | 08A2F650 / 03444EB4 | Tested completed-list call at verified worker/site; diagnostic no-charge timing |
| Draw synchronization | 08A2F680 / B287BD61 | Tested completed-work retirement at verified worker/site; diagnostic timing |
| Error cleanup: event flag | 08A2F790 / EF9E4C70 | Unbound; not yet reached |
| Error cleanup: GE callback | 08A2F658 / 05DB22CE | Unbound; not yet reached |

Event flags, callback delivery, queued work and synchronization need stateful
contracts. Returning an ID or success cannot establish that the initialization
list was processed. The current FFIV profile binds narrow creation/registration
services. A later bounded frontend processes the initial state-only list;
callback delivery, rendering and general synchronization remain unsupported.
See the [state-list checkpoint](ge-state-list-review.md).

## Existing backend candidate, outside the reusable core

The initial src/include audit found only GE name-registry entries, not handlers.
The repository's profiles/vcs layer does contain substantial GE support. This
scope distinction matters: absence from psprecomp_core does not mean absence
from the entire framework repository. Inspected actual files include:

- host/vcs_profile.cpp: callback records/list state, enqueue/sync services,
  pending guest callbacks and an optional asynchronous GE worker. Its address
  query also returns GuestMemory's backed address.
- host/ge_renderer.hpp/.cpp: GuestMemory-based transform/primitive rendering,
  including software rasterization; implementation also includes VCS configuration,
  Project2DFX and overlay dependencies.
- host/ge_gpu_backend.hpp and ge_gpu_backend_dx12.cpp: draw descriptors and
  Software/DirectX12 backend selection, with VCS-specific configuration/camera
  features mixed into the implementation.
- tests/vcs_profile_tests.cpp: actual sprite framebuffer assertions plus
  scissor/blend tests; tools/dx12_ge_probe_main.cpp: synthetic draw probe.
- CMakeLists.txt: Windows backend/probe targets link d3d12/dxgi/d3dcompiler/dxguid.

The root README and docs/ARCHITECTURE.md explicitly put renderer/HLE integration
in profiles; profiles/vcs/README.md documents a VCS ULUS-10160 target and a
Visual Studio 2022/DX12 build. Those are documented VCS capabilities and source
tests, not FFIV compatibility evidence. No VCS build, renderer test or FFIV
draw was run in this increment. No VCS profile source or assets were imported.

Assessment: a candidate exists for selective reuse, but it is not a drop-in
FFIV backend. Scheduler/callback ownership, asynchronous memory visibility,
game-specific configuration and command coverage need isolation and testing.
The GE decoder's default path retains state-setting commands for renderer use;
that is not evidence that every FFIV-used state is implemented. Reuse must
preserve explicit unsupported behavior and verify the commands FFIV submits.
Framework provenance instructions were read; reference behavior was used for
the independently written query, with no third-party implementation copied.

## Next steps and execution model

Inspect/recompile the complete state-reset helper next, then verify the real
event-flag and callback requirements. Separately isolate candidate GE state/
primitive interfaces and run meaningful sprite/list/callback/sync tests before
selecting a rendering integration. Check its actual installed build requirements
before installing or changing tools. Do not enable VCS's whole host as an FFIV
compatibility layer.

CPU instructions still execute recompiled AOT code, with no MIPS interpreter or
JIT fallback. The EDRAM query is PSP service modeling. A future GE command decoder
would emulate PSP graphics hardware, distinct from a CPU fallback. Rendering,
active GPU lists, callback timing, live keyboard integration, gameplay and saves
remain unverified. Game files stay untracked and nothing was published externally.
