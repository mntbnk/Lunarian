# PSP service ledger — 2026-11-13

Two SysMemUserForUser services are implemented in the diagnostic host:

| NID | Name | Behavior |
| --- | --- | --- |
| 0x1B4217BC | sceKernelSetCompiledSdkVersion603_605 | Stores a0 as SDK version, returns zero in v0. |
| 0xF77D77CB | sceKernelSetCompilerVersion | Stores a0 as compiler version, returns zero in v0. |

Behavioral reference: [PPSSPP sceKernelMemory.cpp](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelMemory.cpp),
setter functions around lines 1084–1115 at inspection. They retain values and
presence flags; unexpected SDK families are logged rather than rejected.
The first NID/name mapping also appears in reviewed Yakumo configs/nids.csv.
No reference implementation was copied; these are independently written bindings.

Optional values distinguish unset from zero. State belongs to each host instance
and outlives runtime callbacks. No getter imports or compatibility consumers are
bound yet. Firmware edge cases have not been independently tested on PSP.
Focused tests cover state, replacement, isolation, register preservation, return
status, and failure on unimplemented imports. This is not full SysMem support.

The baseline still stops at the first setter. The version-enabled probe records
SDK 0x06030510 and compiler 0x00030306, each once, then stops at
sceKernelCreateThread: PC 0x08A2F7D0, return address 0x089FEA88.
Requested thread: `user_main`, entry 0x089FEAD0, priority 0x20, stack 0xA000
(40 KiB), attributes 0x80000000, null options. These are diagnostic-run arguments,
not an independently validated PSP boot trace.

Thread creation has no handler. Next work needs real thread state/IDs, stack
allocation, start arguments and scheduling semantics. The requested thread's
code is not translated yet. No rendering, audio, file access, gameplay, saves,
interpreter or JIT are involved in the probe.
