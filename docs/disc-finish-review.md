# Actual Disc constructor return and publication — 2026-11-15

`scripts/Build-DiscFinishProbe.ps1 -IsoPath '<your ISO path>'` runs the preceding
regression chain, then derives a separate 185-routine corpus. One seed is added:
0x088FBBE8, size 0xF4, through its return delay slot at 0x088FBCD8. The following
constructor begins at 0x088FBCDC and is already a separate seed. Earlier modes
retain their original missing-function stops.

The complete helper was inspected before adding it. Its zero second argument
sets root+248 to zero and returns. No PSP device service is called on this
path. Some other inputs can call device control at 0x08A2F948, which remains
unimplemented. Those inputs, error handling and device-control results are not
claimed tested or supplied with fake success values.
Only the cold successful constructor path is exercised here. Warm initializer
reuse and allocation-failure paths also remain untested.

The actual constructor resumes after that helper. It clears bytes at offsets
224, 225, 226, 237 and 244 and the word at 240, preserves the already set
root+228 one/root+232 zero, returns the root, and restores its saved registers
and stack. The initializer then stores the root at global 0x08AC96F0 and returns
to the Disc thread. Checks require that published pointer to identify the
actual 272-byte allocation, not an earlier allocation or a host-created object.

The next call stops at untranslated object-existence check 0x088FC08C:
PC 0x088FC08C, RA 0x08932C14, SP 0x09FCB6B0, UID 0x103. Both initializer and
constructor frames have unwound. Callee registers s0–s7, GP and FP match their
pre-initializer values; FPR/vector bits and controls are unchanged. The returned
v0 and a0 identify the published object. The Disc entry's saved return word
remains 0x09FCB6C0. Selected residual constructor/initializer saved words and
locals remain checked, but no full residual active-stack comparison is claimed.

The existing checks still validate the root prefix, mutex UID 0x2008 and its
host/guest identity, two distinct records with serials incremented twice, two
real 192 KiB buffers with exact 0x30040-byte raw payloads, alignment and marker
recovery. The complete manager partition remains 131 blocks/496368 used bytes;
the helper adds no allocation and restores no invented data. Every older used
payload stays byte-identical and the manager mode stays restored.

Nine paused full contexts/stacks and exact deadlines/order remain preserved.
Virtual time stays 4000, SoundMain's next deadline is 4200/order 23, handoffs
remain 14 and blocking switches 12. Activation is complete; callback 0x3003
remains pending with count one/argument 0x32. Game UMD flags stay zero. Existing
kernel/lightweight mutex and 61 semaphore-pair checks remain in force.

Focused execution passed: `local/reports/disc-finish-check.log`. Native exit 10
means an expected incomplete milestone after all assertions pass. It never
means the title screen works. The build script explicitly accepts only that
native status and throws on generation, compilation or assertion failure.

The object is now constructed and published; its existence check, accessor,
virtual processing method and file operations have not executed. Initial
inspection shows 0x088FC08C tests whether the global is nonzero, while
0x088FC0A8 returns the global. Next: add these complete small routines and
inspect the actual vtable target before translating Disc processing. Object
existence must not be described as media/file readiness or successful asset IO.

Table inspection identifies adjustment zero and target 0x088FD5AC in the
descriptor at vtable+8 (0x08AF1FE4). The linear body was subsequently reviewed
through return delay 0x088FD9E8 (size 0x440). It locks the object's mutex,
checks game flags, dispatches through two state jump tables, may call further
helpers/services, and can sleep through 0x0893276C. The eight raw pointer entries
at 0x08A6A898 and ten at 0x08A6A8B8 were inspected: all target aligned block
starts inside that body. Its mutex lock/unlock and sleep wrapper dependencies
are already seeded. The observed native path still needs testing. Neither that
virtual call nor those flag paths have executed in this checkpoint. The
private preliminary disassembly is excluded from Git.

PSP memory, scheduling, synchronization and UMD services continue to use the
bounded host models. No interpreter/JIT fallback is involved. Guest file IO,
asset reads, audio, rendering, title screen, gameplay and saves remain absent.
Game dumps/assets and generated bodies remain outside Git; nothing is published.

The complete preceding regression chain and new native checkpoint pass:
`local/reports/disc-finish-probe.log`. This includes the old constructor/buffer
modes' exact stops and the new mode-specific host mutex identity/final stop.
The outer launcher checks PowerShell script success; native milestone exit 10
is accepted only by the script's explicit assertion guard. No generation,
compilation or execution failure occurred in this step. Whitespace review and
tracked-game-file audit pass.