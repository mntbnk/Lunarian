# Data auxiliary pools and initializer return — 2026-11-14

`scripts/Build-DataPoolsProbe.ps1 -IsoPath '<your ISO path>'` rebuilds/runs the
entire preceding regression chain, then derives a separate 165-routine AOT
corpus. It adds inspected helper 0x088F8F80 (0x10C bytes through its return)
and Data getter 0x088FACF0 (0x0C). The original 163-routine mode retains its
strict untranslated-helper endpoint. Labels describe observed behavior, not
recovered debug symbols or proof of file-loading functionality.

The helper initializes two global pool descriptors through previously
translated manager/pool routines. The new mode requires both globals to be
zero before Data starts and tests this cold-initialization branch only.
The already-initialized skip branch is compiled but unexercised.

| Pool global | Stride | Count | Span | Allocated data payload |
| --- | ---: | ---: | ---: | ---: |
| 0x08AC96C0 | 40 | 80 | 3200 | 3216 |
| 0x08AC96C4 | 1 | 64 | 64 | 80 |

Each descriptor receives 32 payload bytes and each bitmap 16. The helper adds
six distinct allocations and 3392 used payload bytes. All descriptor fields,
data/bitmap bounds and three zero bitmap words per pool are checked; no slot is
checked out. The storage includes the real allocator's rounding/extra word,
without assuming record contents have been initialized or decoded.

Together with Data construction, the manager has 119 blocks/102272 used bytes,
an increase of 13 blocks/10048 used bytes from the pre-Data checkpoint. Full
manager traversal validates partition/list/accounting invariants. Every prior
used allocation's payload remains byte-for-byte intact; new allocations must
be distinct from those old blocks and from each other. Data's root, mutex,
base records, serial IDs and 64-record pool remain checked and unchanged by
the auxiliary initialization.

Actual game code now returns through the helper and Data initializer, executes
the existing readiness test against its nonzero root pointer, and runs the new
getter. It passes the real root to untranslated processing entry 0x088FB1F0:
No recompiled function registered at 0x088FB1F0, RA 0x08932B84,
SP 0x09FC66B0, UID 0x105. Only the entry frame remains, with saved return and
callee/vector state restored. No host readiness value or fabricated result is
supplied. The processing body has not executed.

All six paused full stacks/contexts, thread states/deadlines/ready queue,
nine switches, zero virtual time/expiry, and pending Disc activation/wait/
notification remain checked. Main still has not resumed from its vblank wait.
No new HLE service implementation or interpreter/JIT fallback was added; existing
bounded PSP memory, synchronization, scheduling and media models remain needed.

The two pools' higher-level role has not been established by this checkpoint.
There is no Data record processing, mounted/readable disc0:, activation
completion, game asset read, rendered output, audio, title screen, gameplay or
saves. Next: inspect and translate the actual processing entry and follow its
requirements without treating successful allocation as working file access.
