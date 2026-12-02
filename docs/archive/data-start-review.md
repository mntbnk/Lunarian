# Actual Data constructor and pointer commit — 2026-11-14

`scripts/Build-DataProbe.ps1 -IsoPath '<your ISO path>'` rebuilds/runs the entire
preceding regression chain, then derives a separate 163-routine AOT corpus.
Three routines were inspected through their complete returns:

| Diagnostic label | Address | Bytes |
| --- | --- | --- |
| Data thread entry | 0x08932B54 | 0x50 |
| Data initializer | 0x088FAB1C | 0x8C |
| Data constructor | 0x088FA958 | 0x1C4 |

These are analyst labels, not recovered symbols or proof of asset-loading
compatibility. The original 160-routine mode retains its untranslated-Data
checkpoint. The new mode validates the same ninth switch and all six paused
contexts before running Data's actual entry.

The real constructor uses existing AOT manager/base-record/pool/mutex helpers
and the already modeled lightweight-mutex create service. It allocates:

| New allocation | Allocated payload bytes |
| --- | ---: |
| Data root (requested 0x14) | 32 |
| Mutex object (requested 0x38) | 64 |
| First base record | 48 |
| Second base record | 48 |
| Pool descriptor | 32 |
| Storage for 64 100-byte records | 6416 |
| Bitmap | 16 |

Seven distinct allocations add 6656 used payload bytes. Full manager traversal
checks 113 blocks/98880 used bytes, partition coverage, bounds and list/accounting
consistency. Every payload existing before Data starts, including Decode's new
object/pool/root, is compared byte-for-byte afterward. No earlier payload changes.

The root fields point to the two records, mutex and descriptor; the constructor-
written byte at root+16 remains zero. Record serial IDs increment the actual
global twice, both records retain vtable 0x08AF2584 and their empty link/queue
fields are checked. The mutex's name pointer, kind, owner/count, work-area
pointer, attributes 0x300 and new UID 0x2006 are checked. The pool has span 6400,
stride 100, count 64 and three zero bitmap words; no record slot is checked out.

The actual initializer writes the root to 0x08AC96C8, which Main's first
readiness helper tests. This is a real game write, not a host readiness patch.
Main is still blocked on its prior vblank and has not executed another check.
The initializer then calls untranslated 0x088F8F80 and stops before its body:
No recompiled function registered at 0x088F8F80, RA 0x088FAB90,
SP 0x09FC66A0, UID 0x105. Its associated global 0x08AC96C0 is unchanged.
Data initialization has not returned or established usable file access.

Checks require the actual root/argument/return registers, live saved frames,
restored allocator mode, preserved callee/vector state, all six full paused
stacks/contexts, unchanged thread states/deadlines/ready queue, nine switches,
zero virtual time and pending Disc activation/wait/notification. The actual
Data sleep flag remains zero: this thread has not reached its idle path.

No new HLE implementation or fallback was added. Existing bounded PSP memory,
synchronization, scheduling and media service models are still needed. No game
record processing, readable/mounted disc0:, activation completion, asset read,
rendered output, audio, title screen, gameplay, saves or interpreter/JIT is
claimed. Next: inspect/translate the actual 0x088F8F80 helper and verify its
allocation/state changes before allowing initialization to continue.
