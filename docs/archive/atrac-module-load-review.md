# ATRAC3PLUS load-time resources and the next display wake

Date: 2026-11-28. The new `-AtracModuleLoad` profile extends `-SascoreReturn`
using the same321 AOT game bodies/217 import wrappers. It implements a bounded
utility-module load contract, then verifies the next real scheduler boundary.

## Reference inspected

Read the actual PPSSPP sources at pinned revision
`8a78c7ba9632f562e23b88b14b76848311a11c84`:

- [sceUtility.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceUtility.cpp):
  module table, `LoadModuleInternal`, `NotifyLoadStatusAtrac` and public timing.
- [sceAtrac.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAtrac.cpp):
  module notification, context size/capacity and BSS clearing.

Private copies reside under ignored `local/reference/ppsspp-8a78c7b`. SHA256:
utility3150BA74003C5B64E7B80CEC55D0E565EA1CE0445FAD48033C85F388F5194DDC;
ATRAC D33FF1063EA7650CDCCA503AF613DD14DC5C6E9AA93ACB44E1C03E2B4CD53150.
The web fetch failed initially; downloading the pinned public source through
the permitted network path succeeded. No reference source is vendored or linked.

The utility entry requires300 and reserves0x8000 user-memory bytes. Its load
notification supplies version105, CRC0 and BSS size67C. The ATRAC notification
records this metadata, selects six maximum contexts for that version, and
zeros six256-byte context records:600hex/1536 bytes. It does not clear the
entire reservation. The public utility result is delayed25000us. These are
emulator reference policies, not measured PSP firmware sizes/timing or proof
that FFIV audio works. The version is the reference's chosen recent version.

The reference has a no-memory fallback. Our bounded implementation instead
stops on allocation/backing failure; it cannot safely advertise a usable module
without the modeled resources. Unload and subsequent ATRAC APIs remain explicit
unsupported imports. Neither firmware execution nor a substitute decoder is
introduced by this contract.

## Implementation and state ownership

`UtilityModuleServices.enable_atrac_load_state()` is an explicit opt-in.
The timed handler uses `ThreadServices.memory`, the same allocator that owns
ELF/BSS, the game's partition and all thread-stack reservations. It plans the
lowest fitting256-aligned32KiB allocation on a copy, validates RAM backing and
preflights the existing scheduler before committing. Unsafe scheduling,
dependency failure, exhaustion or bad backing cannot reserve memory, clear RAM,
change CPU/result or publish a successful load. Attempts/last-module remain
diagnostic counters, as for earlier module requests.

The committed record retains address, allocation size, library version/CRC,
BSS size, maximum context count and context size. These are load metadata;
no decoder handle, live voice, codec slot or playback context is allocated.
Only1536 bytes are zeroed. The reservation remains owned while loaded; a
duplicate request checks its ownership/metadata, waits normally and returns
already-loaded without allocating or clearing live bytes again. Inconsistent
records, changed owners, missing blocks and invalid arena bounds stop explicitly.
Backing must be physical main RAM; VRAM and cached RAM aliases are refused as
allocator targets. This keeps the reservation in the modeled user-memory pool.
The unsupported unload import cannot silently release that ownership.

Normal provider fixtures continue to work independently. Registering a302
provider conflicts with the enabled contract in either order, and enabling the
contract on an already loaded302 is refused. Runtime captures preserve shared
state after the temporary service facade leaves scope; the scheduler must
outlive its handlers, as for the existing thread services.

## Actual native checkpoint

At the earlier302 refusal, time66684, DevModule102 is running at08A2F420 with
RA0891D848. The diagnostic explicitly enables the new contract and retries the
same original import stub; no guest instruction, argument or error result is
patched. Source-independent layout assertions identify09F0A000 as the first
fitting gap: the ELF gap is only0x800 bytes and the game partition ends at
09F0A000, below the lowest stack09FA4000.

The real load reserves09F0A000..09F12000, records the metadata and stages the
loader's saved result0/PC0891D848 until91684. Full CPU and predicted RAM/VRAM
match, every old reservation is preserved, and only the new module block is
added. The registry contains300/301/302, loads3/attempts5/unavailable2. The two
unavailable attempts are the earlier explicitly checked301 and302 diagnostic
refusals before enabling their contracts, not returned guest failures.

The next timer is66734, only50us later. The existing idle scheduler parks the
loader91684 and releases the already queued display109 ordinary wait and
Main100 vblank. Display's earlier timer order wins their equal-priority tie;
Main remains ready. Every saved CPU context, queue and accounting change is
checked. The actual display owner at08A0EFC4 completes its mode request exactly
once through the existing completion guard, before any native epilogue runs.

Input67552 is still next, with three unread explicit neutral records. SoundMain
still waits on semaphore4000 without a token. Framebuffer04088000/512/RGBA8888
retains its single earlier latch, with no pending replacement. Complete GE
register/list state is unchanged. No native graphics continuation after08A0EFC4,
new draw submission, Windows presentation, audio decode or loader return at
91684 is claimed by this checkpoint.

## Verification and next work

`scripts/Test-UtilityModules.ps1` includes the new warning-enabled test suite.
Dirty sentinels verify the exact1536-byte clear and preservation of the remaining
reservation. Tests cover low-gap allocation, metadata, timed idle and ready-peer
handoffs, earlier display/Main timers, duplicates preserving live bytes, all ten
of FFIV's ATRAC imports remaining unbound, and unsupported unload. There are25
atomic refusal cases for unsafe scheduling, dependency, allocation/backing,
missing allocator, duplicate timing and inconsistent ownership/metadata/bounds,
plus explicit configuration-conflict cases. The original utility, timing and
SASCORE suites remain in the same chain.

Initial focused tests passed in `local/reports/atrac-module-load-first.log`
(21 refusals before the review additions). First native run passed in
`local/reports/atrac-module-load-native-first.log`, expected exit10. Reproduce
the complete fresh build and native checks with:

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -AtracModuleLoad -IsoPath '<your ISO path>'
```

The initial full reproduction passed in `atrac-module-load-full.log`. Review
then tightened the backing check: generic `contains` also accepts VRAM and RAM
aliases, which are inappropriate allocator targets. The corrected guard and
two additional refusals pass in `atrac-module-load-range-review.log`. No failed
compiler or native assertion run occurred; the range issue was found by review.
The final full reproduction, `atrac-module-load-reviewed-full.log`, passes the
25-refusal suite, all other prerequisite suites,24 angle cases,18 tangent
inputs/AOT butterfly fixture, nine matrix/cursor cases and the display-peer
suite/18 refusals. Fresh321-body/217-wrapper generation, compilation and actual
native checks pass with diagnostic exit10. The tracked-asset audit is empty and
the external framework diff still matches `patches/framework-fixes.patch`.

Next follow display's original continuation at08A0EFC4, preserving ready Main,
input67552 and loader91684. Its enabled-display branch can request another
deferred framebuffer; later GU writes must be predicted against active context4.
Do not reuse earlier context0 assumptions or advance directly to the module
deadline. Subsequent ATRAC service use still needs its actual API contract.

CPU execution remains AOT with fixed native VFPU helpers; no interpreter/JIT
fallback. PSP memory, services, thread waits, virtual timing, display metadata
and GE state remain host models. Framework patch unchanged; private source
copies, game data, generated code and receipts remain ignored.
