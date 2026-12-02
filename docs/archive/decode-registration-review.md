# Actual Decode shared-root registration — 2026-11-14

`scripts/Build-DecodeRegistrationProbe.ps1 -IsoPath '<your ISO path>'` runs the
complete preceding regression chain, then derives a separate 157-routine AOT
corpus. It adds the inspected 0xBC-byte routine at 0x0892FF50, including its
complete return before the next function. Generated game code remains ignored.
The original 156-routine mode retains its untranslated-registration checkpoint.

The --decode-register mode executes real Decode entry, construction and the
new registration body. The latter finds global 0x08ACA1D0 empty, allocates a
0x24-byte requested root through previously translated manager helpers, runs
the existing base constructor and links Decode's object through the already
translated 0x0892FA6C helper. No HLE replacement or synthetic registration result
is added. Function names remain analyst labels, not recovered debug symbols.

The resulting graph is checked directly:

| Field | Required result |
| --- | --- |
| Global 0x08ACA1D0 | New allocated shared root |
| Root +0 | Zero |
| Root +4 | Decode object |
| Decode object +0 | Shared root |
| Decode object +4 | Zero |
| Root +12 | Next serial after Decode's own serial |
| Root +32 | Base vtable 0x08AF2574 |
| Decode object +32 | Decode vtable 0x08AF1FCC, preserved |

The root receives 48 allocated payload bytes. Together with the four Decode
allocations, new used payload is 34352 bytes: total 92224, with 106 manager
blocks. The independent traversal checks full partition/list/accounting bounds,
and every used allocation that existed before Decode startup retains its exact
payload bytes. The new root must be distinct from those old blocks and from the
object/pool allocations. Decode's pool remains eight free 0x10B0-byte slots;
no record processing is established.

The real registration and initializer return. Decode then calls the readiness
helper at 0x088FB8D8, which remains untranslated:
No recompiled function registered at 0x088FB8D8, RA 0x08932BBC,
SP 0x09FC8EB0, UID 0x104. The initializer's frame has genuinely unwound, with
its saved registers restored and only the entry frame remaining. The probe
checks the actual return/argument registers and saved return address. It does
not provide a readiness value or claim that the Decode worker can process data.

All five full paused stacks/contexts, thread states/deadlines, ready queue,
eight switches, pending Disc wait/notification/activation, virtual time zero,
zero Main readiness and existing startup object graphs remain checked. The
nonempty-root/multiple-child registration branch is translated but has not been
exercised at this checkpoint. Unregistration/cleanup and processing are untested.

This step adds game AOT code, not PSP service functionality. Existing bounded
PSP memory, synchronization, scheduler and UMD models remain required. There is
no interpreter/JIT fallback, mounted/readable guest disc0:, activation completion,
game asset read, rendered output, audio, title screen, gameplay or saves.

Next: execute the real readiness helper and follow the worker's actual processing
entry, checking its requirements without inventing readiness or dropping Disc's
pending wait/notification.
