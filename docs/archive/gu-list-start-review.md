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

## Initially stalled enqueue contract

`-GuStalledEnqueue` uses the same 245-routine corpus and replaces enqueue only
after the original GU-return checkpoint, at the native list-start entry. The
earlier state-only initialization still uses its separately tested processor.
The cached import slot keeps a pointer to the registered handler object; actual
framework register_hle/invoke_import_cached code was inspected, and the new
test primes that cache before replacing the handler at the same NID.

The narrow enqueue accepts only aligned, mapped start/stall aliases of the same
physical address, a retained callback slot and a checked 16-byte options
structure. Context-save buffers are unsupported; stack counts 1..32 require a
mapped, aligned array of 32-byte entries. Duplicate active buffer/stack requests
and diagnostic ID exhaustion stop atomically. Rejecting shared stacks even
before a list starts is a deliberate diagnostic restriction, stricter than
the reference implementation's queue policy. No general enqueue compatibility
is claimed.

Successful enqueue retains a canonical PC equal to the stall, zero executed
words, no FINISH/completion/retirement and the callback/options/stack metadata.
It reads no command words, writes no context or stack data, and invokes no
callback. Existing registers and the retired initialization record stay intact.
ListSync/DrawSync cannot mistake this pending work for completed work. IDs remain
bounded and unrecycled. No cycle charge or asynchronous worker is introduced.

The actual request's options are size16, context0, stack count32 and stack
address0x08AF66C8. Enqueue returns ID0x35000001. Original code then stores that
ID at0x08AF6198 and reaches the first default-state helper,0x08A0F208, with
matrix pointer0x08AB5400. This helper must generate the commands; the host does
not fill the command buffer on its behalf. Stall advancement remains unbound.

`scripts/Test-GeStalledList.ps1` passes real synthetic predecessor processing
and retirement, actual callback registration, cached-handler replacement,
alias normalization, metadata retention, no fetch of a deliberately unsupported
first word, blocked synchronization, duplicate/argument/capacity refusals and
complete CPU/main-RAM/VRAM/register/callback preservation. Evidence:
local/reports/ge-stalled-list-tests-first.log. The test data are synthetic.

The full `-GuStalledEnqueue` native checkpoint passed at 0x08A0F208, RA0x08A0EC14,
SP0x09FABE40, UID0x109. Original code stored the real new ID at0x08AF6198. Entry,
return and final full CPU/main-RAM/VRAM matched; the new list has exactly zero
executed commands and remains incomplete at its initial stall. Existing GE
registers and the retired initialization record were unchanged. All earlier
proofs/prerequisite suites passed. Evidence:
local/reports/gu-stalled-enqueue-first.log. No new compile/runtime failure.

## Original dither command writer

`-GuDither` adds complete 0x08A0F208/0x12C through its final return delay slot
at0x08A0F330; the next helper at0x08A0F334 is excluded. This brings the corpus
to246 AOT routines/217 wrappers. The helper is a leaf: it reads the actual
matrix at0x08AB5400, packs each row's low four-bit values into command E2..E5,
writes four words through the uncached buffer alias and advances the context's
write pointer by16 bytes. It does not update the GPU stall or issue an import.

The independent prediction packs rows mathematically from the private matrix,
checks the complete returned register state, all main RAM/VRAM and the native
caller arguments at the next patch-division helper0x08A0F334. No matrix words
or generated game code are embedded in tracked tests. The queued list must
retain zero processed words and its original stall throughout this writer.

The first native writer checkpoint reached the right next helper but failed
the strict CPU check: predicted v0 was0xC00 while actual v0 was0xC10. Inspection
of the original OR operations at0x08A0F2C8/CC showed the prediction omitted
the third row's second nibble. The independent row formula was corrected to
retain all upper three nibbles. Generated game code and actual memory were
unchanged; four command words, pointer advance and all other registers already
matched. Receipts: gu-dither-first.log and
gu-dither-diagnostic-configured.log under local/reports. The first ad hoc
diagnostic run omitted the storage-root environment and stopped earlier;
that configuration mistake was corrected before comparing game state.

The corrected full `-GuDither` build/run passed at0x08A0F334, RA0x08A0EC20,
SP0x09FABE40, worker0x109. Dither entry and final complete CPU/main-RAM/VRAM
matched; four command stores and the16-byte context-pointer advance were the
only additional memory effects. The retired first list and register state stay
intact, while the new list remains stalled with zero executed words. Existing
prerequisite suites (including new stalled tests) and earlier heap/object/worker
proofs passed. Time16684 us and deadlines16800/17684/41684 stay unchanged.
Evidence: local/reports/gu-dither-corrected.log. Header checks pass with/without
service macros; no framework change, new tool or tracked game asset. The native
state-check failure above was corrected without changing generated game code.

Next: recompile the patch-division/default-state writers and inspect where the
game advances its stall. Commands written by the CPU must not become executed
GPU work until a tested stall-update/command-processing path permits it.

## Default writers and list-start return

`-GuDefaults` adds complete patch division0x08A0F334/0x2C, material color
0x08A0F360/0x28, specular0x08A0F388/0x2C and texture scale0x08A0F3B4/0x44:
250 AOT routines/217 wrappers. Each entry passes an independent full CPU/RAM/
VRAM prediction. Their five additional words follow the original four dither
words. The original list-start tail then writes three draw-buffer commands,
updates its context defaults, marks first-start setup complete and returns.
No host routine writes these commands on the game's behalf.

The caller's native vector load/store and scalar-zero store initialize the
worker object's first16 bytes. Complete final CPU (including FPR/VFPU), main
RAM and VRAM match at the next configuration body0x0891E7E4, RA0x0891EA5C,
SP0x09FABE70, worker0x109. Twelve commands occupy48 bytes; the queued GE list
still has zero executed words and its original stall. Time/deadlines and all
earlier proofs remain unchanged. Full prerequisite suites and native build/run
pass without compile/runtime failure. Evidence: local/reports/gu-defaults-first.log.
