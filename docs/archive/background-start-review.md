# Actual Background initialization — 2026-11-14

`scripts/Build-BackgroundStartProbe.ps1 -IsoPath '<your ISO path>'` runs the
preceding regression chain and derives a separate 174-routine corpus. It adds
the inspected entry 0x08932B1C/0x38 bytes, initializer 0x08931B10/0x94,
constructor 0x08931A14/0xFC and getter 0x08931C84/0x0C. The 170-routine
checkpoint retains its exact untranslated-Background-entry stop.

The entry calls the real cold initializer, requiring global 0x08ACA1E8 to be
zero beforehand. Game code allocates its root, constructs a queue and mutex,
publishes the root at that global, returns and obtains it through the getter.
It then passes that root to untranslated processing routine 0x08931CD8.
No host root/readiness result or work item is supplied.

The six distinct new manager allocations are checked against the manager's
complete used/free lists: root 16 bytes, queue container 16, pool descriptor 32,
pool data 144, bitmap 16 and mutex 64. Used payload bytes rise by 288, from
102272 to 102560, and manager block count rises from 119 to 125. The root's
original allocation request is eight bytes; its aligned payload is 16.

The queue has stride 16/count eight/span 128. The bitmap's first word is one:
slot zero is an occupied sentinel, rather than a queued job. Its next pointer
and flag are zero; container+4 is zero and container+8 points to the sentinel.
Other node fields and unused/padding bytes are not assigned invented values.
No queued work is processed in this checkpoint.

The mutex has kind two, name pointer 0x08A703B8, work area at mutex+24, attributes
0x300 and UID 0x2007. Guest fields require count zero and unlocked owner state.
The existing lightweight-mutex service's host registry must contain exactly
eight objects/creates, next UID 0x2008, and the new object's address, attributes
and name must match the real guest work area. No new HLE function is added.

The exact stop is No recompiled function registered at 0x08931CD8, PC equal to
that address, RA 0x08932B3C, SP 0x09FD5EB0 (initial minus 16), UID 0x101.
The only remaining live entry frame contains the initial saved return address;
the initializer/constructor have returned. Callee-saved registers, GP/frame
register, FCR31 and all FPR/vector bits and controls remain checked. This does
not claim a full byte comparison of Background's residual stack frames.

Every previously used heap payload is byte-identical, and the manager's
allocation-mode flags are restored. All nine blocked full stacks/contexts,
exact sound/vblank deadlines and timer ordering, Disc wait mask, empty ready
queue, twelve switches and pending media state remain checked. Virtual time
stays zero. Kernel mutex counters/ownership for the earlier Bgm work stay intact.

Only cold initialization on successful allocations has executed. Reuse,
allocation-failure paths, queue processing, sleep/post-wake behavior and cleanup
remain untested. The processing routine has not executed. Existing bounded
PSP memory, scheduling, synchronization and media emulation remain necessary.
There is no interpreter/JIT fallback, mounted/readable disc0:, activation
completion, guest asset read, audio, rendering, title screen, gameplay or saves.
Game files/generated bodies remain outside Git; nothing is published.

Next: inspect the complete 0x08931CD8 processing loop and its queue operations
before translating the actual path it takes.
