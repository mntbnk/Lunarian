# Feasibility assessment — 2026-11-13

## Verdict

Technically plausible, but **not a ready-to-build beginner port**. None of the
reviewed projects demonstrates FFIV: The Complete Collection compatibility.
Expect reverse engineering, compiler/debugging work, and substantial PSP service
integration. A reliable title-screen estimate is not possible yet.

Use **jessicanataliagta/PSPRecomp provisionally as the analysis/AOT baseline**.
It has a small, independently buildable C++20 core, explicit game profiles, and
stops on missing AOT code or firmware bindings. Its core builds and tests on this
PC with our loader patch. This is not a recommendation to copy its GTA runtime
wholesale, nor a claim that it supports FFIV. Reassess the host after reliable
code boundaries and the initial boot trace are available.

## Framework evidence

Actual source checkouts were inspected; hashes identify the reviewed snapshot.
Compatibility below is upstream-reported/documented evidence, not gameplay
independently reproduced here. Marketing descriptions and search summaries were
not accepted as proof of FFIV support.

| Candidate | Source snapshot | Evidence and limitations | Decision |
| --- | --- | --- | --- |
| [jessicanataliagta/PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp) | `f6e7d415c7f447b934cc3865a31eb725f353d659` | Read CMake, profile guide, ELF loader, analyzer, runtime and VCS host registrations. VCS has a Windows DX12 profile and build/run procedures; core alone has no PSP service implementations. Missing functions/imports stop execution. | Provisional tooling base; FFIV host required. |
| [sp00nznet/psprecomp](https://github.com/sp00nznet/psprecomp) | `5ca18fac1691a4a7b40ae683dabdf72a5703d2b8` | C11 toolchain, containers/decryption infrastructure, software GE renderer, experimental cooperative threading. `src/hle/hle.c` returns zero for unimplemented calls; module-manager placeholders exist. [WTF downstream](https://github.com/sp00nznet/wtf-psp-recomp) documents two microgames playing and specific other failures. README has inconsistent old “does not yet render” wording alongside newer in-game status. | Useful reference/alternate, but unknown-call success must be removed before trustworthy bring-up. |
| [wizardengineer/psprecomp](https://github.com/wizardengineer/psprecomp) | `d38e10b95226b089aaecf72917a7d72db1792e9b` | Rust + Ghidra pipeline, C++17 SDL2/OpenGL runtime. Docs show Patapon title screen on macOS and .hack//Link loading screen; gameplay remains unverified. Platform doc explicitly calls Windows unsupported pending work. `psp_dispatch.cpp` returns a no-op on misses unless strict mode is enabled. | Poor first Windows foundation. |
| [Tzeentchnet/psp-recomp](https://github.com/Tzeentchnet/psp-recomp) | `b56ff30ef5997b9f168209df8c33156e82402e7b` | Read Makefile, module loader, dispatcher and interpreter bridge. Windows D3D12, media and savedata work used by Killzone/Metal Gear Acid integrations. Makefile links interpreter code; runtime modules use interpreter fallback until AOT versions are supplied. GPL/PPSSPP and decoder notices apply. | Potential richer host reference, but hybrid execution must be disclosed and eliminated/disabled for a strict AOT milestone. |
| [TeamGDB/Yakumo](https://github.com/TeamGDB/Yakumo) | `0a506b81af44f4c70a3a197e81795891f5567968` | PSPRecomp derivative; read runtime/interpreter, CMake and compatibility matrix. MHP3rd HD profile reports Windows menus/village and save/reload tests; other Windows features remain unchecked. It targets the PS3 HD edition's PSP code, not FFIV. `src/interpreter.cpp` enables fallback by default unless `PSPRECOMP_NO_INTERPRETER` is present, despite the introduction's wording. | Stronger demonstrated game integration, but game-specific and hybrid by default. Not a drop-in strict FFIV runtime. |

Other projects exist; this is a focused comparison, not an exhaustive audit.
Only the selected core and standalone decryptor were compiled locally.
No other game's commercial data was downloaded or used for compatibility tests.

## What the owner's dump shows

Read locally: USA ULUS10560, application/disc version 1.00, minimum firmware string
6.37, ISO size 880,771,072 bytes. Private full hashes and inventory are in
`local/reports/game-inventory.json`. No firmware updater was executed or extracted.

- `SYSDIR/BOOT.BIN`: 3,752,069 bytes, entirely zero. It contains no runnable ELF.
- `SYSDIR/EBOOT.BIN`: encrypted `~PSP`, module `MYTHREAD-MAIN`, tag `0xD91613F0`.
  Decryption produces a 3,752,069-byte ELF32 little-endian Allegrex PRX (type 0xFFA0).
- Main entry at assumed load base `0x08804000`: `0x089FE9B0`. That base is a
  tooling convention, not yet a validated FFIV runtime memory layout.
- Main has 83,940 Type-A relocation records; analyzer reports none invalid or
  unsupported. That does not independently verify their semantic correctness.
- Two `~SCE`/`~PSP` movie modules: `psmf.prx` and `libpsmfplayer.prx`, tag
  `0x457B06F0`. Both decrypt and gzip-decompress to ELF. Both use compressed
  `PT_PSPREL2` (`0x700000A1`) relocations; the selected loader cannot apply them.
- Disc includes PAC0/PAC1 archives, an install archive, and PSMF movies. Archives
  have not been unpacked/scanned for embedded code or overlays. External PRXs
  alone do not prove that every executable component has been found.

The upstream loader only locates named module-info sections. This stripped ELF
has no usable section names, so it initially reported **zero imports**. Our patch
uses the first program header's module-info file offset, with file-backed segment
bounds checking, then reads relocated metadata. The file-offset convention was
cross-checked against [PPSSPP's loader](https://github.com/hrydgard/ppsspp/blob/master/Core/ELF/ElfReader.cpp)
as behavioral reference; no PPSSPP implementation was copied into this patch.
Synthetic tests exercise normal/high-bit offsets and out-of-bounds rejection.

Main imports: **217 across 24 libraries**. The analyzer also reports 26,320 seeds,
575,106 unique instruction labels and 62,932 unsupported instruction occurrences
across overlapping analyses. These are **not verified function/coverage counts**:
the executable-marked segment includes data, and broad discovery can decode data
as instructions. Do not conclude that those occurrences are all genuine missing
CPU instructions. Correct ranges and compare a real boot trace first.

## PSP requirements and current gaps

The reusable core supplies decoding/emission, guest registers and memory,
ELF/Type-A relocation handling, dispatch and HLE registration. It does **not**
register the following game services. The initial gaps below are being addressed
incrementally; the current narrow bindings are listed in the service ledger.

| Required area (observed main imports) | Imports | Current assessment |
| --- | ---: | --- |
| ThreadManForUser | 33 | Needs scheduling, waits, synchronization and callbacks. VCS contains relevant code, whose behavior needs review before reuse. |
| IoFileMgrForUser | 21 | Needs disc/archive paths, synchronous/asynchronous I/O and completion semantics. |
| Kernel_Library, SysMemUserForUser, UtilsForUser | 21 | Memory allocation, low-level runtime/locking and cache semantics. |
| ModuleMgrForUser | 7 | Module load/start/stop behavior; compressed relocation support missing if executing bundled PRXs. HLE replacement is an alternative only if real service behavior is implemented. |
| sceGe_user + sceDisplay | 16 | Needs GE command processing, renderer, framebuffer and vblank timing. A Windows window alone is not a PSP graphics implementation. |
| sceCtrl | 5 | PSP input sampling mapped to PC input; binding UX comes later. |
| sceSasCore + sceAtrac3plus + sceAudio | 48 | Synthesis, streamed decoding, audio buffers/timing and output. |
| scePsmfPlayer + sceMpeg | 15 | Movie lifecycle and decoding. VCS has no literal scePsmfPlayer registrations in the inspected host file. Do not replace movies with success/no-op calls. |
| sceUtility | 24 | Module helpers, system dialogs and save-related behavior require per-NID review. There is no verified FFIV save implementation. |
| UMD, power, suspend, RTC, interrupts, impose, PSID, stdio, exit | 27 | Remaining platform services; some can be modeled simply, but only according to observed/documented behavior. |

The counts sum to 217. A lexical comparison found matching literal VCS host
registrations for 118/217 imports. This is only a reuse lead: it excludes dynamic
registration, includes possibly incomplete handlers, and does not prove support
or compatibility. The FFIV diagnostic host now supplies two version-state
setters, thread creation and bootstrap-only start/handoff. General scheduling
is still missing; aligned user-partition allocation and valid block-head queries
now also work in the diagnostic probe. See [the service ledger](services.md).

## Static recompilation still needs a PSP runtime

The aim is to translate Allegrex game CPU instructions to Windows machine code
ahead of time. PSP addresses/registers, VFPU semantics and memory layout remain
modeled. PSP graphics commands must be processed and translated to a PC renderer;
kernel threads, timers, files, audio, movie and savedata services still require
high-level emulation/reimplementation. Native CPU code does not remove those
dependencies, nor guarantee higher performance.

No interpreter or JIT is present in the inspected selected core execution path.
The narrow entry probe now executes through the first missing service without
fallback; this is not a “zero fallback” gameplay result. If the host later uses Yakumo or the
Tzeentchnet runtime, disable fallback and instrument every miss before claiming
an AOT-only milestone. Keep interpreter comparison runs separately labeled.

The standalone decryption build uses John-K/pspdecrypt components as a separate
process, never linked into the runtime. Preserve its GPL and per-file notices;
framework MIT terms do not cover all external tools. This is not a complete
license/provenance audit for future distribution.

## Milestones and acceptance evidence

1. **Tooling/inventory (current):** pinned tools, clean rebuild, framework tests,
   own-dump identity, main imports, explicit module-analysis failures.
2. **Trustworthy translation:** validate main code/data boundaries, relocation
   results and indirect targets; investigate archives/overlays; generate local
   AOT with reproducible commands and hashes; compile a minimal strict host.
3. **Boot trace:** run recompiled code, stop on the first missing import/address,
   record registers/PC and compare with an emulator used only as a reference.
   Implement each required service honestly and add focused regression checks.
4. **Title screen:** cold launch to actual game-rendered title/menu, navigate
   inputs, repeat from a clean process, retain private frame/trace evidence,
   assert no interpreter/JIT fallback and report unsupported calls. Decide
   explicitly whether collection menu, FFIV title and After Years title have each
   been reached; they are different checkpoints.
5. **Basic gameplay and saves:** new game, field and battle, audio, scene changes,
   real save, quit/restart/load and overwrite, including error paths.
6. **Enhancements:** controller/binding UI, correct pixel scaling, fast forward
   with audio/timer handling, structured asset/mod loading. Widescreen requires
   checking authored 2D layouts, camera assumptions and additional visible content;
   stretching the image is not widescreen support.

No title-screen, gameplay, performance, save compatibility or enhancement claim
is currently justified. Do not add success-returning placeholders to manufacture
a screenshot or suppress a failure.
