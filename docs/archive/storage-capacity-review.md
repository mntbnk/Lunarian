# Host-backed storage capacity and native resume — 2026-11-16

Follow-up: `-StorageScan` now translates the device scan/path-building prefix
and reaches the real installation-metadata Getstat request. Capacity-only
behavior below remains reproducible. See the [scan review](storage-scan-review.md).

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -StorageCapacity -IsoPath
'<your ISO path>'`. It retains the197-routine corpus/217 wrappers, runs utility,
capacity and callback regressions, builds the native profile and checks the new
boundary. Its storage root is the ignored local/memstick directory; no game
asset is copied there. Previous profiles retain their unavailable-device stops.

The normal profile first passes its prior exact refusal checkpoint. Only then
the capacity profile configures the host directory and retries the stopped
import without altering game registers, branches or buffers on the host.

## Implemented device contract

The optional StorageCapacity backend canonicalizes an existing directory and
queries std::filesystem::space at call time. It does not create host files or
claim file-open/stat/save support. Each result owns one coherent capacity/free/
available snapshot. Available bytes are the caller-available value, not an
invented free-space constant. Directory/query failures stop before publication.

The [PSPSDK device-control header](https://pspdev.github.io/pspsdk/pspiofilemgr__devctl_8h_source.html)
defines command0x02425818, a pointer-containing input and five-word device info.
The previously inspected pinned
[PPSSPP implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceIo.cpp)
is additional ABI/reference-policy evidence. No reference implementation copied
or linked. Hardware parity has not been established.

This is an explicit directory-backed virtual-volume policy:

| Word | Derivation |
| --- | --- |
| maxClusters | floor(host capacity /32768) |
| freeClusters | floor(host available /32768) |
| maxSectors | total-cluster bound, retaining the inspected reference HLE policy |
| sectorSize | 512 virtual bytes |
| sectorCount | 64 virtual sectors per cluster |

Sector/cluster geometry is modeled, not a measurement of the PC disk or a PSP
card. The third word's physical PSP meaning/parity remains unverified; the model
reports a documented total logical-cluster bound. All capacity counts derive
from the real host snapshot. The root shares its host volume with other files;
it is not an exclusive reservation or save-space guarantee. Values change as
host usage changes. The model rejects unavailable/inconsistent snapshots and
capacities beyond UINT32_MAX clusters instead of wrapping. Its current accepted
space relation is available<=free<=capacity; other host/quota cases remain
unsupported. No storage quota or hard-coded two-gigabyte device is introduced.

MemoryStickServices enables only the observed ms0: command when configured.
Insertion/FAT readiness, exact four-byte input, zero ordinary output arguments,
alignment and complete main-RAM ranges are checked. The nested20-byte output
cannot overlap the input pointer or device name, including cached aliases.
Five words are written only after all validation and successful host sampling,
then v0 becomes zero. Other registers and memory remain unchanged. Invalid or
unsupported cases stop explicitly; comprehensive PSP errno/timing behavior is
not implemented. Other names/commands retain their earlier handlers/refusals.

## Native evidence

A read-only post-import observer checks the actual service result, sampled
values and exact20-byte publication. It does not stop or edit the caller.
Original recompiled code then sets root byte4 to one, retains its pending device
handle and calls0x088FE844. Execution stops before that untranslated helper.
Exact boundary: UID0x100, PC0x088FE844, RA0x088FEC60, SP0x09FDF9E0.

Full predicted CPU/RAM, saved thread contexts and held device mutex state pass.
Time remains16684, SoundMain due16800 and DevModule parked41684. No automatic
CPU instruction-time accounting or scheduling shortcut added. The earlier
unconfigured-device checkpoint is verified in this same freshly rebuilt host.
The pinned core's existing post-import observer hook is declared/used locally;
no framework source or generated body was patched.

Final build/tests/trace: local/reports/storage-capacity-native-final.log. Initial
native run also passed: storage-capacity-native-first.log. Standalone focused
command: scripts/Test-StorageCapacity.ps1. Tests cover real host sampling,
full CPU/RAM publication, mirrored and exact end-of-RAM outputs,12 invalid
buffer/device/directory cases, zero/rounding/maximum/overflow geometry and
unchanged callback-registration behavior. Invalid cases publish no partial data.
No runtime failure occurred. Full unchanged audio chain was not rerun.
Final review narrowed exception handling to host sampling, before guest writes;
the focused success/refusal and callback suites pass after that change:
local/reports/storage-capacity-focused-final.log.

Next: inspect/recompile helper0x088FE844 and implement the actual storage/path
services it reaches, with paths rooted under the local directory. A capacity
reply alone does not provide file IO or working saves. PSP device, memory,
kernel and timer behavior remains modeled; game CPU execution remains AOT with
no interpreter/JIT fallback. Game inputs/generated code/logs/binaries and future
save contents stay ignored. Nothing published.
