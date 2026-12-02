# Original GU synchronization and deferred framebuffer request

The full `-DisplayFramebuffer` build passes all prerequisite suites and its
native diagnostic checkpoint with283 AOT bodies/217 import wrappers. Private
receipt: `local/reports/display-framebuffer-full.log`. Exit10 means the checked
boundary was reached; it does not mean a playable game or a displayed image.

Original GU sync08A0F49C follows its mode0 table to DrawSync08A2F680. A separately
checked caller/frame binding uses the existing completed-list service only after
actual command processing and verified finish callback return. The service
retires the completed lists. GPU registers remain unchanged. Original
set-callback08A0F460 then stores finish0891E6C8 at08AF6154 and signal0891E6EC at
08AF6150, returning the previous null pointers. These are real guest stores;
registration alone does not execute these newly nonempty user callbacks. The
current bounded interrupt dispatcher must refuse their future delivery until
their original code and requirements are supported.

Original display08A0F508 requests sceDisplay289D82FE at08A2F6B0/RA08A0F53C:
address04088000, stride512, format3 (RGBA8888), sync1 (next frame). Full CPU,
main RAM and VRAM predictions pass at the request and original return. The
service retains pending metadata for virtual time50050, returns0 without
advancing time or writing pixels, and leaves the visible framebuffer unknown.
Original code sets08AF6188=1, restores its frame, and requests vblank at08A2F6B8.
The scheduler parks worker109 until50050 and selects already-ready Main100 at
PC088F0EE0, still at33367. Input34185 and DevModule41684 remain earlier events;
SoundMain still waits on semaphore4000. No framebuffer latch is performed here.

The bounded service requires the configured480x272 LCD, a valid normal-thread
caller, sync1/format3, aligned address, stride at least480 and a multiple of64,
and a fully backed span in the first2MiB of PSP VRAM (or its cached alias).
Immediate updates, display off, other formats, RAM and mirrored VRAM are
unsupported. Repeated valid requests before the same vblank replace the pending
request. Latching is a separate stopped-boundary operation requiring the exact
deadline and unchanged LCD mode; it changes host metadata only. It is not yet
integrated into native event arbitration or a host presentation sink.

The [primary PPSSPP display implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceDisplay.cpp)
was inspected for deferred-buffer replacement, nonblocking SetFramebuf behavior
and latching at vblank entry. Our60000/1001 diagnostic cadence does not reproduce
hardware cycle costs, interrupt timing or PPSSPP's per-game scheduling workarounds.

`Test-DisplayFramebuffer.ps1` verifies pending/replacement/alias behavior,
early/late latch refusal, exact one-time latch, full CPU/RAM/VRAM preservation,
and13 atomic request refusals. Its first fixture compilation used unlike types
in one `auto` declaration; separate declarations fixed that C++ error. The
corrected unit run, fast native run and full reproducible build passed; all
private receipts remain under `local/reports/`.

All game instructions continue to use generated AOT C++; there is no interpreter
or JIT fallback. Display metadata, thread waits, GPU state and interrupt context
remain host models of PSP services/hardware. No draw renderer, host window or
framebuffer presentation was added. Next inspect Main's actual continuation and
preserve earlier input/timer ordering before attempting the pending latch.
