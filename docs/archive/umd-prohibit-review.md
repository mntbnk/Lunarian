# Real replacement prohibition and Disc initializer allocation — 2026-11-14

`scripts/Build-UmdProhibitProbe.ps1 -IsoPath '<your ISO path>'` runs the previous
regression chain, independent policy tests and a separate 182-routine corpus.
It adds inspected readiness getter 0x089021D4/0x2C bytes and Disc object
initializer 0x088FBEE0/0x98. The preceding 180-routine checkpoint retains its
exact missing replacement-prohibit import.

## Actual service behavior

Reviewed [the reference policy and NID mapping](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.cpp#L576).
sceUmdReplaceProhibit disables replacement permission and returns zero even
when it was already prohibited. The new project-owned policy stores that
permission explicitly, initially false, and exposes its resulting state. It
counts calls and actual true-to-false transitions; it is not an unrelated
readiness/completion success replacement. No reference source was copied or linked.

The native call executes once and leaves permission false with zero transitions,
the observed idempotent case. Independent tests also initialize the policy to
permitted and verify the real prohibition transition, repeat-call idempotence,
full CPU/NaN preservation except v0, memory preservation and capacity refusal.
That nondefault setup exists only in the service test. Permit/eject/swap services
and host replacement UI/integration are not supplied. This does not claim general
disc-swap support, and no fake notification/UI effect is produced.

## Actual game path

After the service returns, recompiled UMD initialization calls the newly
translated readiness getter. It reads the actual game-owned callback flags at
0x08AC97B8/0x08AC97B9, which remain zero, and returns false. Neither the service
nor the getter changes those flags or delivers callback 0x3003. The other branch
for nonzero flags is translated but untested.

The UMD initializer returns to the Disc thread entry. That entry's real next
call enters the newly translated object initializer regardless of the returned
readiness value. Cold initialization requires global 0x08AC96F0 initially zero.
Actual allocator code requests 0x108 bytes and obtains one aligned 272-byte
payload, restoring the manager's allocation mode and releasing its lock.
The initializer then calls untranslated constructor 0x088FBCDC.

The exact stop has PC 0x088FBCDC, RA 0x088FBF54, SP 0x09FCB690, UID 0x103,
with the actual allocation as argument and s0. The initializer's saved registers,
return address, outer entry-frame return, callee registers, GP/frame register,
FCR31 and all FPR/vector bits/controls remain checked. No full byte comparison
of Disc's residual stack is claimed at this deeper checkpoint.

The payload is not interpreted as a constructed object: the constructor has
not run and the publishing store has not executed. Global 0x08AC96F0 remains
zero. Manager accounting rises from 125 blocks/102560 used bytes to 126/102832.
Every older used payload remains byte-identical and the full manager lists
remain valid. No constructor field, serial ID or usable-object result is invented.

All nine other blocked full stacks/contexts and exact deadlines/order remain
checked. SoundMain is delayed to 4200; time stays 4000, with no new handoff or
timer expiry. Activation remains complete, the queued callback stays count
one/argument 0x32, its body remains untranslated, and game UMD status flags remain
zero. Earlier mutex/semaphore registry checks still pass. Initializer reuse,
allocation failure and actual construction remain untested.

Next: inspect constructor 0x088FBCDC before translating its real calls. The
existing bounded PSP service/memory/timing models remain necessary. No
interpreter/JIT fallback, guest file IO, guest asset read, audio, rendering,
title screen, gameplay or saves. Game files/generated bodies remain outside Git;
nothing is published.
