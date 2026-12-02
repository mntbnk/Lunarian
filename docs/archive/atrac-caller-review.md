# Native FFIV ATRAC grain caller — 2026-11-15

An actual complete FFIV audio routine now runs against the isolated staged
decoder/wait adapter. It requests real decoded PCM, resumes through its own
instructions, copies grains into its output ring, retains leftover samples,
and executes its real return paths. This proves more than the prior import-only
test, but still does not establish normal boot reachability or game playback.

Build-AtracCallerProbe.ps1 pins the existing ELF and recompiles four reviewed
units: grain caller 0892B55C (0x2BC bytes), configuration getter 0892DBA8
(0xC), byte copy 089FFA28 (0x40), and byte fill 089FFD2C (0x34). The caller
starts at a real prologue and ends after its real return delay slot; no internal
fragment replaces its body. All helper calls execute native generated game
code. Only PSP imports are host service models; no helper has a fake success
replacement or CPU interpreter/JIT fallback.

Inspection reproduces the sole explicit call to the decode import at 0892B6C0
and the sole explicit direct caller of this function at 0892BD48. Both maps
have the expected MIPS26 relocations. Direct scans do not resolve arbitrary
indirect calls or establish execution from normal startup. Disassembly,
generated bodies and call maps remain under ignored local/atrac-caller-probe.

The reviewed function uses these fields of its supplied object:

| Offset | Observed use on tested paths |
| --- | --- |
| +1C | Output ring base |
| +20 | Ring index |
| +24 | Two-call processing counter |
| +28 | Full decoded-frame working buffer |
| +2C | Consumed position in that buffer |
| +30 | Available decoded frames |
| +38 | ATRAC ID |

The real getter reads a pointer at 08ACA178. Test configuration supplies
64 requested stereo frames and a 256-byte ring stride. These values, object
fields, buffers and initialization are explicit fixtures. The actual normal
manager configuration and allocator/constructor path are not yet exercised.
Fixtures use separate main-RAM ranges beyond the loaded game image; the ELF
is loaded/relocated and its GP value is used by the modeled thread.

CreateThread and StartThread run through generated imports and the existing
ThreadServices model, reserving/initializing a VFPU worker stack. Activation
is explicit. The decoder ID/source is preloaded using the real bounded host
backend; no fake successful SetData import is provided. The only audio import
bound in this probe is DecodeData, using the isolated driver and explicit
400-us latency/identity fixtures. The normal host has no new binding/provider.

Each of four private samples runs two ordinary ring-index cases and one EOF
case, covering 28 completed native caller invocations. The ordinary cases run
three calls each: first decode, cached leftover copy, then the original
two-call-budget skip. Both initial indices zero and one are covered, including
the actual wrap back to ring zero. Twelve calls across the suite wait for
decoder completion; cached and budget paths do not request another decode,
advance the backend cursor or change virtual time.

At the first decode, the original 64-byte stack frame contains zeroed sample,
finish and remaining locals plus saved callee registers/RA. The actual import
arguments are ID zero, working buffer, SP, SP+4 and SP+8, with the fifth
argument passed in r8. RA is the real continuation 0892B6C8. Full main RAM is
compared with exact prologue writes at this stop; no PCM, manager accounting
or backend cursor is published early. The thread is genuinely waiting in the
host model, with no current running worker during the exclusive event.

Completion is compared with a separately loaded direct decoder in scratch
RAM, including every PCM/metadata byte and v0-only result plus continuation PC.
Explicit dispatch then runs the original instructions at 0892B6C8. They record
the decoded sample count, copy 64 stereo frames through the real byte-copy
helper, update consumed/remaining fields, increment the processing counter,
restore saved registers and return active status one. Full RAM, preserved
frame/GP/callee registers and FPU/VFPU bits are checked. HI/LO changes are
checked against the original signed ring-stride multiplication rather than
incorrectly requiring them unchanged.

The second native invocation copies the next 64 frames from the retained
working buffer and advances only the object's local cursor/available fields.
The third executes the original counter gate and returns without decoding or
copying. Its actual prologue/epilogue writes are still checked in full RAM.
These checks establish the selected two-grain configuration, not every
request size, refill loop, ring layout or manager state.

For EOF, the actual host decoder is first drained; its position is not forced
to a fabricated end value. The native call receives the genuine staged
ALL_DATA_DECODED result, count zero and finish one. The original caller then
uses its own byte-fill routine to zero the requested ring grain and returns
inactive status zero. This silence is real game EOF behavior, not a substitute
for unavailable decoding or a successful fake audio API. Negative-ID and other
error paths are not represented by this test.

All four generated bodies retain the existing scalar AOT memory guard. Four
additional attempts redirect the configuration pointer into the opaque SAS
core range: the actual native load traps before DecodeData or cursor/time
advance, preserving the poisoned opaque bytes and all RAM except legitimate
prologue writes. This is a guard for that known opaque region, not a general
proof of native memory safety or SAS firmware-layout compatibility.

First execution passed all ordinary/EOF cases, with three misleading-indentation
warnings in the test's loops. Split those statements without changing checks;
retained local/reports/atrac-caller-first-run.log. Final expanded run including
opaque-memory attempts passes without compiler warnings: atrac-caller-final.log.
Prior idle/thread/policy regressions pass in atrac-caller-idle-regression.log.
The full build chain now includes this reproducible probe.

The unchanged normal binary was rerun: atrac-caller-native-baseline.log,
expected exit ten at unavailable AVCODEC with full CPU/RAM and held semaphore
checks intact. Its main corpus remains 190 routines; these four units are a
separate probe, not a rebuilt or expanded normal executable. No title screen,
rendered frame, gameplay, saves or in-game audio output is demonstrated.
Private game sources/assets/generated code stay ignored; nothing published.

Next: trace the outer caller at 0892BD48 and the manager's actual configuration
and source setup. Larger/multiple-refill paths and broader error handling need
coverage. Real 333-MHz ATRAC latency/shared-ME scheduling, SetData/module timing,
normal multi-thread integration, cached-loop hardware parity, ATRAC3 fallback
and Windows audio output remain incomplete. The 222-MHz SAS estimate remains
inapplicable to the known boot clock request.

Follow-up (2026-11-15): the actual shared-manager constructor proves 512-frame/
2048-byte defaults before its explicit missing-in-probe allocator boundary.
Native caller tests now cover those values and multiple/refill decode waits
on all four sources. Outer processing and real timing remain unintegrated.
The complete manager was already constructed in the canonical boot harness;
its context is now reused by the refill tests. See
[manager context review](atrac-manager-context-review.md).
