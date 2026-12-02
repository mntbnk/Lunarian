# First DevModule request reaches utility-module loading — 2026-11-15

`scripts/Build-DevResumeProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain, tests the new resume path with the prior 189-routine corpus,
then derives a separate 190-routine corpus. The sole added seed is module-ID
mapper 0x0891D32C, size 0x2C, through return delay 0x0891D354. The next prologue
at 0x0891D358 is excluded. The complete helper was inspected before generation.

The first-vblank checkpoint is validated before any new execution. DevModule
resumes its 0x08932CFC branch, obtains its real device object and executes the
existing request processor 0x0891D784. It locks the object's semaphore and
selects request zero, whose state is one. No host operation changes the request
state or marks a module loaded.

With the old corpus, the exact stop is missing mapper 0x0891D32C, RA
0x0891D840, SP 0x09FD3580, UID 0x102, a0=0. This baseline is required to pass
in the reproducible script before the new corpus runs.

The actual mapper uses the game's table at 0x08A6EB5C for indices zero through
five, and otherwise returns the input unchanged. Its six table words are
0x300, 0x301, 0x302, 0x303, 0x100 and 0x101. The tested input is only zero.
The later indices and negative/out-of-range paths are not claimed exercised.
It returns 0x300; caller code passes that value to import 0x08A2F420,
sceUtility NID 0x2A2B3DE0 (sceUtilityLoadModule).

The new exact stop is `Missing HLE import sceUtility::0x2A2B3DE0`, PC
0x08A2F420, RA 0x0891D848, SP 0x09FD3580, UID 0x102, a0/v0=0x300.
[PSPSDK's primary definitions](https://pspdev.github.io/pspsdk/psputility__modules_8h_source.html)
identify module 0x300 as AVCODEC. The three existing requests correspond to
AVCODEC, SASCORE and ATRAC3PLUS, but only the first load call has been reached.
There is no implementation, fake zero return or fabricated already-loaded
result for that loader in this step.

Static review of the following code adds a requirement for the next step:
0x0891D864–0x0891D880 compares the result with already-loaded code 0x80111102.
That result writes request state three; an ordinary zero follows the next-slot
path with state one retained. Loader bookkeeping and duplicate-load behavior
therefore matter: an always-zero handler would leave these requests pending.
These post-import paths have been inspected, not executed at this checkpoint.

The device semaphore is deliberately still held at the stop: guest kind three,
UID 0x4000, nesting word one; host count zero, 242 acquires and 241 signals,
with no waiters/blocks/wakes. The unmatched acquire represents the outstanding
real operation and must not be hidden by an automatic unlock. All eight slot
handles stay 0xFFFFFFFF; slots zero through two remain state one, the others
state zero, and the device request counter remains three.

Saved s0–s7, FP and return words are checked in the actual 304-byte processor
frame, including return 0x08932CF4 and the entry's saved 0x09FD36C0 return.
Live index/stride/device/table registers, GP/TLS, FPR/vector bits and controls
match the inspected code. The active DevModule stack is allowed to contain its
new frame; no full active-stack byte-preservation claim is made. Its stored
thread context stays unchanged because no wait or context switch occurs.

All nine other full stacks and all ten stored contexts remain intact. Every
heap payload remains byte-identical except the semaphore's exact four-byte
nesting-word transition from zero to one. That exception is applied only to
the expected snapshot, never to game memory. Complete manager partition and
accounting remain 131 blocks/496368 used bytes. All earlier object graphs are
therefore preserved.

Time stays 16684, with 16 handoffs/14 blocking switches, 79 expired delays and
three expired vblank waits. SoundMain's real 16800 deadline/order 83 stays
pending; user_main and MyThread-Main remain ready in order. DevModule retains
two wake credits. The UMD callback stays delivered and its actual game flags
are unchanged. No timer, thread, callback or request is advanced past the
missing module-load service.

Both focused native probes passed on their first runs:
`local/reports/dev-before-map-check.log` and `local/reports/dev-resume-check.log`.
Native exit 10 means an incomplete checked milestone. The new resume runs
inside the existing nested checks while their bound service-state owners are
still alive; it is not resumed after those local service objects are destroyed.

The [audio backend assessment](audio-backend-assessment.md) inspects actual
pinned framework code, reports the missing API coverage and identifies data-
source/error-path issues before any module can be reported available. Next:
establish a real, tested audio module/backend contract and integrate loader
state, then retry these requests. Do not force requests to state three or make
SoundMain leave state two merely to get past this failure.

PSP service/memory/scheduling behavior remains modeled on the host. All game
routines executed here are AOT compiled, with no interpreter/JIT fallback.
There is still no guest asset read, audio output, rendering, title screen,
gameplay or saves. Game files and generated bodies remain outside Git; nothing
is published.

The complete preceding regression chain, baseline resume and new utility-load
checkpoint pass: `local/reports/dev-resume-probe.log`. Old first-vblank and
other modes retain their exact stops; the new mode requires the unmatched
held semaphore and all requests pending. No native build or execution failure
occurred. The separate audio dependency inventory is partial and remains so;
its missing decoder is not hidden by a successful game-service result.
Whitespace review and tracked-game-file audit pass. Nothing is published.