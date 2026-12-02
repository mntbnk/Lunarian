# ATRAC IDs and checked guest-buffer transfers — 2026-11-15

A new AtracBufferInterface provides a bounded two-slot decoder registry,
PSP-shaped metadata queries and checked signed-PCM transfers into GuestMemory.
It is a direct C++ diagnostic adapter. No HLE imports or utility-module
providers are registered, and normal boot still refuses unavailable AVCODEC.
These synchronous host tests do not implement PSP SetData/DecodeData timing.

The two ATRAC3+ slots use IDs zero and one, matching those entries of the
inspected default table in the pinned
[ATRAC implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceAtrac.cpp).
This is a bounded baseline, not validation of the game's firmware module
version or complete ID/Reinit layout. Unknown codec, exhausted pool, bad ID,
no data, missing loop information and already-decoded results use the reviewed
[error definitions](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/ErrorCodes.h).
ATRAC3 requests stop explicitly because that decoder remains unavailable;
they are not converted to fake allocation failure or successful handles.

Allocation creates a real empty host slot. Loading copies a complete checked
main-RAM input into the existing real decoder/cache backend; no-data state
ends only after successful decode and metadata validation. The guest adapter
currently accepts stereo sources only. Failed first load remains no-data,
and failed replacement retains the old playable track and cursor. Release
destroys the slot, double release returns bad ID, and reuse starts empty.
Slots are independent and bound to one GuestMemory instance, which must outlive
the adapter. A foreign-memory invocation refuses before changing either RAM
or host playback state. This is single-threaded groundwork, without pending
jobs, module unloading, generation leases or concurrent decoder operations.

Implemented direct query shapes return next sample count, two output channels,
the complete-buffer remaining-frame sentinel, inclusive sound/loop limits,
and zero second-buffer requirement for complete resident sources. Loops use
the preceding cached-playback model; a track with no loop returns the reviewed
NO_LOOP_INFORMATION result. Outputs are validated as a group before any write.
Invalid/unsupported memory layouts throw diagnostic host errors instead of
inventing firmware error codes. Queries never advance playback.

Inspecting the actual FFIV call at 0892B6C0 established its fifth argument in
register r8, set by the delay-slot instruction at 0892B6C4. The first four
arguments are in r4–r7. Output-argument extraction now uses r5–r8, with the ID
supplied separately. No presumed o32 stack slot is read. This calling detail
is established by game disassembly, not execution through a newly bound import.

The checked transfer reserves a full 8192-byte stereo frame range even when
the next trimmed chunk is shorter, as the reference wrapper checks a full
frame. PCM must be two-byte aligned; the three scalar outputs must be four-byte
aligned. All must fit main RAM. Null/VRAM/wrapping/out-of-range cases, overlap
between outputs, cached/uncached alias overlap and overlap with the current
encoded source are refused. Physical bounds do not prove an allocation's
logical size; callers still need a correctly allocated full-frame output.
Source and overlap refusals are conservative supported-subset boundaries,
not claims that firmware rejects every such case.

PCM packing uses actual decoded floats, stereo interleaving and explicit
little-endian signed 16-bit output. The conversion policy follows the pinned
[standalone decoder](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HW/Atrac3Standalone.cpp):
scale by 32767, truncate and saturate symmetrically at plus/minus 32767.
It rejects nonfinite input. This reference policy is not an independently
measured PSP quantization guarantee, and differs from policies that map full
negative amplitude to -32768. No decoder implementation body was copied.

BufferedAtracTrack now stores immutable PCM in shared ownership. Its new fork
copies only playback metadata/cursors, preserving the 128-MiB cache budget
without re-decoding/copying a whole song for each chunk. A transfer renders
and converts a private fork first. Range, allocation, render and conversion
failures precede guest publication and changes to the live cursor. Checked
main-RAM copy/store primitives publish PCM, sample count, finish flag and
remaining-frame sentinel, then a no-throw move publishes the fork's cursor.
There is no asynchronous scheduling, concurrent writer detection or general
rollback after arbitrary external changes during those synchronous writes.

At the last successful transfer, finish is one and the returned samples are
the actual last trimmed chunk. On a later end-of-file call, the documented
ALL_DATA_DECODED result is returned, count zero and finish one are written,
PCM and the remaining-frame output are preserved. This follows the inspected
reference wrapper's error write set. Invalid/no-data IDs return before touching
output pointers. Metadata sentinels do not stand in for unavailable decoding.

Test-AtracBufferInterface.ps1 tests all four existing private inputs. Complete
signed-output runs contain 871/3785/189/1631 transfers for the menu and the
376/560/744 archive layouts, respectively. Every scalar and untouched output
tail is checked against separately rendered float PCM; fixed signed conversion
and saturation checkpoints test the numeric policy. The first successful
transfer and all refusal cases check full main RAM. Queries and EOF check exact
full-RAM write sets. All direct helpers preserve every CPU register bit.

Lifecycle tests include allocation/exhaustion/release/reuse, unknown codec,
unavailable ATRAC3, bad/no-data IDs, failed first/replacement load, independent
peer cursors and loop state surviving transfer forks. Range tests include
misalignment, missing scalar buffers, partial end-of-RAM frame space, source
overlap, overlapping/aliased outputs and foreign memory. Valid uncached
aliases produce the same output. Earlier complete playback, metadata, failure,
finite/infinite-loop and ownership regressions also pass after the cache change.

Initial new-interface run passed without warnings:
local/reports/atrac-buffer-interface-first-run.log. Final stronger checks:
atrac-buffer-interface-final.log. Earlier playback regression:
atrac-buffer-interface-playback-regression.log. The full build chain now runs
the new test after preparing the same private sources. No new asset, generated
game code or library binary is tracked.

The unchanged normal executable was rerun separately:
atrac-buffer-interface-native-baseline.log, expected exit ten at unavailable
AVCODEC, CPU/RAM and held semaphore intact. Main AOT corpus stays 190; no full
unchanged corpus rebuild. No title/frame, in-game audio, gameplay or saves.
Existing host PSP models remain; no CPU interpreter/JIT fallback introduced.

Next: stage SetData/DecodeData effects until validated scheduler completion.
The inspected reference uses a shared Media Engine job schedule with clock
scaling and publishes decode PCM at completion; an immediate HLE success would
miss this. No guessed latency is installed. Loop-seam hardware parity, eager
cache differences, complete module services and Windows output remain open.
The real boot requests 333/333/166, so the optional 222-MHz SAS estimate remains
inapplicable. Nothing published.

Follow-up (2026-11-15): ATRAC decode can now prepare invisible scratch output
and publish only at a checked diagnostic completion boundary, with registry
leases, full CPU/RAM guards and cancellation tests on all four real samples.
Deadlines remain fixtures; no HLE/provider, PSP latency or scheduler enabled.
See [staged decode review](atrac-decode-job-review.md).