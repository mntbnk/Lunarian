# Disc entry and UMD callback registration — 2026-11-14

`scripts/Build-DiscProbe.ps1` rebuilds/runs the preceding probe chain, then
derives a separate 153-routine corpus. Two reviewed game routines are added:
Disc entry 0x08932BF4, size 0x70 through its return before the next entry;
UMD initializer 0x08902200, size 0x7C through its return. The initializer's later
activation/status/cleanup calls remain genuinely unsupported if reached.
Generated code and game inputs remain ignored under local/.

The --disc-start mode follows the existing seven-switch startup sequence. Main
waits on its real zero readiness state, and the scheduler selects Disc UID 0x103.
Disc's actual entry and initializer now execute. The initializer creates a real
modeled callback through the existing create service: ID 0x3003, owner 0x103,
entry 0x08902140, common argument zero. The game stores that ID at 0x08AC97B0.
The callback body remains untranslated and unexecuted; creation requires neither
a fabricated body nor its execution. There is a second callback owner now, with
the original three callbacks still belonging to user_main.

The first checkpoint is the missing UMD callback registration import:
sceUmdUser::sceUmdRegisterUMDCallBack, PC 0x08A2F518, RA 0x08902230.
Tests derive the expected complete Disc CPU from its untouched initial context,
including both actual 16-byte stack frames and saved return addresses. They
require the callback's real name from guest memory, ownership, pending count,
entry, common argument, game ID store and still-clear UMD status globals.

A second mode, --umd-registration, verifies that exact checkpoint before
binding only registration and re-entering the actual import wrapper. The host
records one UMD callback slot. Known callback IDs are accepted even with
untranslated bodies; a later valid ID replaces the slot. Unknown/wrong-type IDs
return 0x80010016 without replacing an existing registration. Registration does
not move callback ownership or queue/deliver a notification. Diagnostic trace
exhaustion stops before mutation. No disc backend is implied by registration.

The contract was reviewed in the primary
[PPSSPP UMD implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.cpp),
specifically sceUmdRegisterUMDCallBack. The import NID 0xAEE7404D and address
were verified against the user's local main import report. No implementation
source was copied or linked. Tests cover the single slot, replacement/repetition,
unknown IDs, untranslated entries, existing pending notifications, owner/context/
memory isolation, service-instance isolation and bounded-capacity refusal.

After the real registration call returns zero, the game calls sceUmdCheckMedium.
That service is still unbound: PC 0x08A2F500, RA 0x08902238, owner UID 0x103.
The probe requires that exact missing query, complete CPU preservation except
the real return value/PC/RA, registry slot 0x3003, unchanged callback ownership,
no queued UMD notification and unchanged game callback ID. There is no claim
that a disc is present, activated, mounted or readable.

Both modes retain four paused full stacks/contexts, the seven switches/five
blocking switches, ready queue, four pending waits, zero virtual time/expiry,
completed memory-stick/power callback effects and the 101-block/57872-byte
startup heap checks. Main's readiness state remains zero. PSP UMD hardware and
filesystem operations have not been implemented; the added host service is
only a callback registry. No ISO read, disc activation or gameplay file access
is performed by the recompiled code. Audio, graphics, title screen, gameplay,
saves and interpreter/JIT fallback remain absent.

Next: design a real dump-backed UMD/media/filesystem path, verify the user's
local ISO through the established private input handling, and review the medium
query and subsequent activation/wait contracts. Never force media-ready results
to bypass missing activation, timing, filesystem or callback behavior.
