# Native draw/display buffer configuration — 2026-11-27

`-GuBuffers` adds complete object setup0x0891E7E4/0x124, draw-buffer
0x08A0F0F0/0x118, display-buffer0x08A0F578/0x74 and display-configuration
0x08A0EF4C/0xDC:254 AOT routines/217 wrappers. The full build/run passes at the
unbound display-mode import0E20F177, PC0x08A2F6A0 RA0x08A0EFC4 SP0x09FABE30,
worker0x109. Evidence: local/reports/gu-buffers-first.log.

Original code writes three more command words (pixel format3, framebuffer
offset0, stride512), bringing the stalled buffer to15 words/60 bytes. It updates
all five GU context defaults, calculates the automatic depth offset0x88000 from
272×512×4, and retains display offset0x88000 with dimensions480×272. The GE
queue/command registers remain unchanged: no command has crossed the stall and
VRAM remains byte-identical. Function-pointer override slots are actually zero;
the checks do not force them to zero.

Each native draw/display/configuration entry and final complete CPU/main-RAM/
VRAM matches an independent prediction, including HI/LO from the native size
multiply, saved stack/registers, five context records and only the expected
command/global stores. Earlier proofs and all prerequisites pass. Time16684
and deadlines16800/17684/41684 remain. Initial direct-header checks reported two
test-checker indentation warnings; independent statements were separated before
the full native build. No native compile/runtime failure occurred.

The pinned primary
[sceDisplay implementation](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceDisplay.cpp)
confirms mode0/480×272 and, critically, an implicit wait for vblank on success.
A constant immediate success handler would omit observable scheduling. No source
was copied or linked. Next is a stateful display-mode configuration and real
timed wait using the existing scheduler, preserving earlier audio/input timers.
This checkpoint does not register display-mode success, present a framebuffer,
render or advance the stalled GPU list. CPU stays AOT without interpreter/JIT.

The later [display-mode wait profile](display-mode-review.md) retains the LCD
mode, honors its vblank wait and resumes the earlier SoundMain timer. The
`-GuBuffers` profile above remains the unbound-service checkpoint.
