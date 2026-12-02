# Module-load gate review — 2026-11-16

Follow-up: the [shared-scheduler timed-result binding](module-timed-wait-review.md)
now implements the bounded ready-thread wait and tests load/duplicate timing.
Read-only preflight also passes on the real DevModule state. Default completion
and normal module providers remain unavailable; the next-work list below is the
plan as recorded at the time of this audit.

Normal boot has not moved beyond the 0x300 request. This review corrects the
scope of that blocker: completing all audio playback is not established as a
prerequisite to implementing utility-module loading. Earlier isolated audio
results remain useful, but they do not count as title-screen progress.

## Reference evidence and limits

Inspected PPSSPP at fixed revision
`8a78c7ba9632f562e23b88b14b76848311a11c84`, specifically
[sceUtility.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceUtility.cpp)
and [sceJpeg.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceJpeg.cpp).
These are emulator implementations, not a measurement on PSP hardware. No code
from them was copied or linked.

The utility table separates 0x300 (av_avcodec), 0x301 (av_sascore) and 0x302
(av_atrac3plus). Only 0x302 declares a dependency on 0x300 among these entries.
The first two request no guest allocation in that table; 0x302 requests 0x8000
bytes and notifies ATRAC with load/version information. The 0x300 notification
calls the JPEG notification, whose load path makes no state change; unload
resets JPEG state. This does not demonstrate FFIV movie or codec compatibility.

LoadModuleInternal validates IDs, existing state and dependencies, handles
resources/notifications and records the load. The public loader then delays
its result. For these IDs PPSSPP uses 25000 microseconds, with an explicit TODO
that timing differs by module. Its duplicate-load result also takes this delay.
That value is a reference policy, not a verified hardware timing requirement.

Our inference: utility load-time state/resources and scheduling should be
implemented separately from subsequent decoder, SAS and output operations.
The previous broad statement that a full audio backend must precede any module
load was not justified by this evidence. Conversely, setting a loaded bit and
returning zero immediately would not implement the reference's load contract.

Local main_imports.csv still contains 217 imports: 27 SAS, 10 ATRAC, 11 audio,
2 MPEG and 13 PSMF-player imports. It has no direct sceAudiocodec, sceVideocodec
or sceJpeg imports. This is only the main executable's import inventory; bundled
movie PRXs and indirect execution remain separate concerns. The two bundled
movie modules still have unsupported compressed relocations. Absence from this
table does not prove the whole game never needs an underlying codec service.

## Small implementation correction

UtilityModuleServices now defaults to unavailable timed completion. A provider
alone cannot trigger immediate initialization/success. Existing synthetic state
tests explicitly select synchronous_fixture mode, including their lifetime test.
Normal mode preserves CPU/RAM and loaded state when timing is unavailable; this
also covers duplicate and dependency-satisfied requests. Backend-unavailable
and dependency refusals keep their existing diagnostic boundaries.

This is a guard against accidentally enabling an incomplete loader, not a timed
loader implementation. No normal provider was registered, no game routine was
added, no success result was invented, and the existing 190-routine boot corpus
is unchanged. Provider comments now describe load-time initialization rather
than requiring every future media operation to work first.

The focused repeatable command is `scripts/Test-UtilityModules.ps1`. The full
module build calls the same script. Focused warning-enabled build and tests pass:
`local/reports/module-gate-audit-tests.log`. A freshly rebuilt native host exits
at expected checkpoint 10: `local/reports/module-gate-audit-native.log`. It
preserves full CPU/RAM at the unavailable module, pending requests and held
semaphore (242 acquisitions/241 signals). Existing startup/heap/thread checks
also pass. The unchanged full audio regression chain was not rerun.

## Next normal-boot work

1. Implement an explicit delayed utility-load result using the existing shared
   thread scheduler. Keep reference timing labeled and configurable. Test
   success and duplicate timing, dependency failures and invalid scheduling
   states before enabling a provider. Do not route this through DelayThread's
   different overhead policy or change the guest's argument register to do so.
2. Validate it against the actual DevModule boundary: UID 0x102, time 16684,
   ready queue [0x100, 0x109], and SoundMain UID 0x106 due at 16800. Other threads
   must run while the loader waits; jumping directly to its completion would
   skip that existing timer. Preserve the held semaphore and normal guest code
   for request completion. The single-worker audio adapters cannot supply this.
3. Add only the justified load-time resources/state for 0x300, with explicit
   stops on unsupported service use. Review 0x301 and 0x302 independently;
   neither should be advertised as complete because a decoder exists. In
   particular, 0x302's allocation/version behavior needs its own implementation.
4. Resume normal code to its next genuine missing function/service and record
   that boundary. SAS layout, movie services, asset IO and rendering remain
   real outstanding work, but should be tackled when their contracts are needed.

There is still no title screen, frame, gameplay, save support or Windows sound.
PSP memory, threads, timers and hardware/service behavior remain host models.
Game CPU execution remains AOT, with no interpreter/JIT fallback. Private game
files/generated bodies/logs stay ignored. Nothing was published.
