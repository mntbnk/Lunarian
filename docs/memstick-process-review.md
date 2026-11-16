# Native memory-stick startup request — 2026-11-16

Follow-up: `-StorageCapacity` now supplies the observed query from a real local
volume snapshot with explicit virtual geometry and reaches0x088FE844. Previous
refusal profiles remain available. See the [capacity review](storage-capacity-review.md).

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -MemstickRequest -IsoPath
'<your ISO path>'`. It validates the known ISO/ELF hashes, runs utility tests,
generates197 game routines/217 wrappers, builds and checks the exact stop.
The separate196-routine `-MemstickProcess` profile stops before the startup
helper. Both retain earlier profiles and use separate ignored output folders.

## Actual code and path

Processor0x088FEB8C is0x1DC bytes, including return delay slot0x088FED64; its
complete body is translated. Startup globals0x08AC9724/25 are both one, so its
real first path calls0x088FE5AC with the device and argument zero. This helper
is a complete0xA0-byte function, through return delay slot0x088FE648. Each next
instruction starts a separate stack-frame function; no body is truncated.

The helper locks the actual device mutex, observes idle bytes at device offsets4
and0x106, sets byte4/0x108, clears byte5/0x109 and returns one after unlocking.
Its alternative string-copy path is not exercised. The processor then clears
global byte0x08AC9725, locks again, sees root byte4 clear and reaches the real
sceIoDevctl import. Other processor IO/stat/pending-work branches remain untested
or unsupported; their unprovided calls still stop explicitly.

| EABI argument | Actual value |
| --- | --- |
| a0 device | ms0: at0x08A6A924 |
| a1 command | 0x02425818 |
| a2 input | root+0x1C, containing a guest pointer |
| a3 input length | 4 |
| r8/r9 output pointer/length | 0/0 |

The root/device were allocated earlier by recompiled code. MemoryStickServices
currently models virtual insertion/FAT-ready state and the earlier fatms0:
callback-registration command0x02415821. It has no filesystem or capacity
implementation. Its name check produces `Unsupported devctl device` for ms0:
before command handling. The native mutex remains held and request pending;
the handler writes no result or RAM. No device success is fabricated.

## Reference and next service work

Inspected pinned PPSSPP
[sceIo.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceIo.cpp).
Its ms0: branch identifies0x02425818 as a capacity query: read a pointer from the
four-byte input and write a five-word DeviceSize with cluster/sector fields.
The inspected capacity values are synthetic; use this as ABI evidence, not a
backing-store implementation or hardware-parity proof. No code copied/linked.

Next: implement capacity from an explicit local save-storage directory and
actual available space. Validate nested guest buffers, field widths, geometry/
rounding policy and failures before binding it. Keep the policy documented;
unconditional success or invented free-space values would not satisfy this
contract. Then resume native code to its next real requirement.

## Validation and failures

Read-only observers verify full CPU/RAM at processor/helper entries. Final
prediction covers every register bit, all main RAM and exact stack/request/
global/lock writes. Saved contexts of all threads remain unchanged. The main
mutex ends released after three pairs; the device performs two locks/one unlock
and remains held at refusal. Host accounting matches both distinct mutexes.

Exact197-unit boundary: UID0x100, PC0x08A2F948, RA0x088FEC10, SP0x09FDF9E0.
Virtual time16684, SoundMain16800 and DevModule41684 timers remain unchanged.
Automatic CPU instruction-time accounting remains separate work.

The first197-unit test failed because it expected command rejection; inspection
of the actual string and handler established the earlier device-name rejection.
Corrected that assertion without changing service behavior. Review also changed
the expected-image builder to calculate a checked physical RAM offset before
pointer addition. Final exact CPU/RAM checks pass:
local/reports/memstick-request-final.log. The196-unit profile is rebuilt and
passes its missing-helper boundary: memstick-process-regression.log. Utility
state/timing tests pass in both builds. Initial exploration/failed expectation:
memstick-process-first.log and memstick-request-first.log. Full unchanged audio
chain not rerun; no dependency or framework patch changed.

PSP memory, threads/timers, devices and mutexes remain host models. Game CPU
code remains AOT without interpreter/JIT fallback. No host storage operation
or save implementation was added. Game inputs/generated code/logs/binaries stay
ignored. Nothing was published.
