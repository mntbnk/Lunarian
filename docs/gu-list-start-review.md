# Native GU command-buffer start — 2026-11-27

`scripts/Build-AvcodecLoadProbe.ps1 -GuListStart -IsoPath '<own ISO>'` adds the
complete original helper 0x08A0EA9C/0x268, including error tails and final delay
slot at 0x08A0ED00, for 245 AOT routines/217 wrappers. The next function at
0x08A0ED04 is excluded. The prior GU-return checkpoint is checked before entry.

The actual caller selects context zero, buffer 0x08AFE340 and capacity 0x1000.
The original code saves seven stack words (including raw FPR20), selects the
first context at 0x08AF61CC, links its previous context, publishes the current
context and initializes cached/uncached buffer aliases. Two balanced pairs of
existing CpuSuspendIntr/CpuResumeIntr services protect context publication and
cache-line alignment. The buffer is already 64-byte aligned, so that alignment
loop emits no padding. The CPU cache operation is compatible with the host's
coherent guest-memory model; it does not render anything.

Full CPU/main-RAM/VRAM and actual interrupt-enabled state match at all four
service entries/returns and the final enqueue boundary. The game requests:
list=stall=0x48AFE340, callback ID zero, options 0x08AB53F0. At this point it has
not supplied executable commands beyond the stall. The old GE handler refuses
those unsupported arguments without allocating an ID or changing graphics
state. Stop: PC 0x08A2F678, RA 0x08A0EC70, SP 0x09FABE40, worker 0x109.
Evidence: local/reports/gu-list-start-first.log. The full prerequisite suites
and earlier native heap/object/worker checks pass. No new compile/runtime failure.

The current primary [PSPSDK sceGuStart source](https://github.com/pspdev/pspsdk/blob/master/src/gu/sceGuStart.c)
corroborates the direct-list start/stall pattern, but differs from this binary's
signature, cache handling and options. The actual binary is authoritative. The
[SDK GE header](https://github.com/pspdev/pspsdk/blob/master/src/ge/pspge.h) specifies
the 16-byte options and 32-byte stack-entry layouts. The pinned
[GPUCommon enqueue implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/GPU/GPUCommon.cpp)
was inspected for alignment, queue, callback and argument handling. No reference
source was copied or linked.

Next: retain a genuinely stalled list, validate its callback/options, and return
its ID without reading commands or marking it complete. Stall advancement and
callback delivery must remain unsupported until their execution contracts exist.
CPU remains AOT; GPU/services remain compatibility work, without renderer or
measured PSP timing. Game data, dumps and generated code stay ignored locally.
