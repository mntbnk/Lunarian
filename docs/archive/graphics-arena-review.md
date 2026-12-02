# Original graphics arena initialization

The new `-GraphicsArenaRange` profile contains288 AOT bodies/217 import wrappers.
It resumes the actual selected display worker109 at0891EAB4, virtual time50050,
after the prior framebuffer latch. Five original bodies were inspected in the
private ELF and added with their delay slots:

| Routine | Address | Bytes |
| --- | --- | --- |
| Graphics arena initialization | 0891E908 | 0x104 |
| Arena constructor | 08930298 | 0x118 |
| Range initialization | 08930188 | 0x110 |
| Free bookkeeping record search | 08930124 | 0x64 |
| List-head initialization | 08930E6C | 0x14 |

Original code performs two backed EDRAM address queries and writes graphics
object fields: offset154000, field30=100, address04154000, range start04174000
and end04200000. Its existing arena pointer is actually null, so the replacement
destructor branch is not exercised or claimed supported. It requests28 bytes
through the original manager; alignment produces a32-byte owner. The native
constructor then allocates a64-byte descriptor and65536 bytes for4096 records.
All three real manager lock/unlock pairs succeed, with original mode flags
restored. The constructor is still incomplete at the earlier
`-GraphicsArenaConstruct` boundary and has not published the owner there.

Range initialization clears the actual record allocation, creates two list
heads and obtains the first free record using the original search. That record
describes the remaining VRAM range04174000..04200000 (0x8C000 bytes). Original
list insertion links it into the free list; the cursor and descriptor count
become1. The constructor returns, its parent stores the arena pointer at
graphics-object+48 and clears the arena's byte25. The enclosing configuration
restores its frame and naturally reaches missing08907D5C/RA0891EB68.

The checker builds a separate expected RAM image from inspected source behavior:
VRAM-related object fields, saved frames, all three front splits, complete
manager/list headers, descriptor fields, record clear, free-list node and final
publication. Only this prediction image is edited; no stores are injected into
the runtime. Full CPU predictions are checked at both EDRAM calls/results,
first allocator entry, constructor entry, range entry, initializer return and
final missing-code boundary. Complete main RAM/VRAM match afterward. The real
heap must remain one complete partition with3 additional blocks,65632 additional
payload bytes and65680 fewer free bytes including headers. All prior live
payloads and unrelated memory are covered by the full-image comparison.

Timer/worker contexts, ready Main100, loader102 waiting until66684, input50868,
SoundMain's contended semaphore, GPU registers/list records and current
framebuffer04088000 are preserved. There are no new host service implementations
or fake return values in this step. Original generated code executes the
allocation, clear and linking routines. There are no VRAM pixel writes, draw
commands, new latch or host presentation. CPU execution remains AOT without an
interpreter/JIT; existing PSP service/hardware models and zero-charge diagnostic
execution timing remain in use.

Private fast runs `graphics-arena-first.log` (284 bodies) and
`graphics-arena-construct-first.log` (285 bodies) passed first checked attempts.
The exploratory `graphics-arena-discovery.log` deliberately throws without a
prediction claim. The first range checkpoint matched CPU/RAM at the observed
return but incorrectly assumed a pre-dispatch stop prevents the generated
function from running. The framework still executed the enclosing return
sequence, so its final CPU check correctly failed. Counts and RAM/VRAM matched;
receipts `graphics-arena-range-first.log` and
`graphics-arena-range-inspect-counts.log` retain that failure. No game code or
framework behavior was changed to hide it. Removing the artificial stop and
predicting the real caller epilogue/next missing target fixed the diagnostic;
`graphics-arena-range-corrected.log` passes complete final CPU/RAM/VRAM.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsArenaRange -IsoPath
<your-ISO-path>`. Earlier `-GraphicsArena` and `-GraphicsArenaConstruct` profiles
remain available. These checks cover the observed first-initialization path;
replacement, record exhaustion and general arena allocation/free behavior are
not established by this run.

The full reproducible profile passes all prerequisite suites, fresh generation
and compilation of288 bodies/217 wrappers, and actual native diagnostic exit10:
`local/reports/graphics-arena-range-full.log`. That exit identifies the checked
missing-code boundary, not gameplay or image presentation.

Next inspect08907D5C and its callees. The inspected prefix calls08907C88,
0890EF04 and0891C270 before another manager allocation. None is skipped or
replaced here. Private disassembly receipts remain under ignored `local/reports/`.
