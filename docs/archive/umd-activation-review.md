# Pending UMD activation request — 2026-11-14

The media build now also runs --umd-activate with the same 153 AOT game routines.
It verifies all earlier startup/medium checkpoints and the full held ISO identity
before binding activation. The old --umd-medium mode still stops at its original
missing activation import.

Reviewed [PPSSPP activation/notification handling](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.cpp),
its [status bits](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.h),
and [PSPSDK's UMD interface](https://github.com/pspdev/pspsdk/blob/master/src/umd/pspumd.h).
The reference validates the request name/mode, notifies a registered callback
and schedules a later activation-state change. That distinction matters: a
successful request return alone does not complete the subsequent drive wait.
No implementation source was copied or linked.

The bounded service accepts only mode 1 with an exact user-space "disc0:" string,
a consistent started/running owner, known compiled SDK and a live verified-image
backend. Invalid mode/name arguments return 0x80010016; mode 2 is explicitly
unsupported. Invalid pointer ranges, unknown owner/SDK/backend, backend errors,
unknown callback lifecycle, notification/trace capacity and deadline overflow
stop before changing the return value or pending notification/request state.

On the actual game request, the host records owner 0x103, mode 1, name pointer
0x08A6B018, callback 0x3003, virtual time 0 and activation deadline 4000 us.
It queues one notification with argument 0x32 to that callback, then returns zero
for request acceptance. SDK zero uses 0x22 in synthetic tests. Bit 0x20 is named
READABLE by PPSSPP and READY by the PSPSDK interface; 0x10 is the additional
initialized/ready bit. The callback argument is the reviewed protocol notification,
not a host drive-status query asserting that the filesystem is already usable.

The deadline is a pending diagnostic record, not an integrated global timer
event. No completion handler, filesystem mount or readiness transition exists.
The model's activated flag remains false. Repeated accepted requests reschedule
the pending deadline and retain new callback notification counts. The static
4000-us profile follows the reviewed reference; it is not hardware timing proof.
The native clock remains zero, so no event can have matured at this checkpoint.

The game executes its real return path and calls sceUmdWaitDriveStat with mask
0x20. That service remains genuinely unbound:
PC 0x08A2F510, RA 0x08902260, SP 0x09FCB6A0, owner UID 0x103.
The probe requires the exact complete CPU/argument effects, request record and
notification. Callback 0x3003 is still untranslated/unexecuted, with count 1 and
argument 0x32; the game-side UMD status globals remain zero. This non-CB wait has
not enrolled or returned. No callback is discarded to let it proceed.

All four existing paused full stacks/contexts, seven switches, ready queue,
four thread waits, zero time/expiry, zero Main readiness and 101-block/57872-byte
startup heap remain checked. Tests cover repeat scheduling, SDK-zero flags,
no registered callback, bad modes/names/pointers, unsupported mode, owner/identity/
SDK/backend errors, pending handoffs, capacity and deadline overflow. They check
request/notification/context preservation on refusal, including vector/NaN data,
and preserve original backend failure reasons.

Remaining work: drive-wait enrollment, unified activation/thread deadline
coordination, filesystem-backed completion and actual UMD callback execution.
Do not mature the activation record or return a readable drive state without
those semantics. There is still no mounted/readable guest disc0:, asset-file
access, audio, rendered output, title screen, gameplay, saves or interpreter/JIT
fallback. The host services continue to model PSP behavior around AOT game code.

Later checkpoint: [UMD event review](umd-event-review.md) adds real bounded
ISO9660 lookup/reads before releasing the observed activation wait. It preserves
the pending notification and explicitly leaves guest file IO/mounting and other
UMD operations incomplete; the historical checkpoint above remains reproducible.
