# Investigation log

## 2026-11-13 — initial setup and feasibility

### Working and verified here

- Empty project inspected; initial tool inventory recorded in setup.md.
- Git initialized on main; owner-supplied local identity configured. No remote.
- Five public candidate source snapshots inspected. Selected core and separate
  PRX decryptor built using checksum-verified portable CMake/GCC.
- Owner's ISO listed and hashed; only metadata/main executable/movie PRXs extracted.
  Private directories and all downloaded sources/tools are ignored by Git.
- Main decrypted ELF identified, relocated and analyzed. Module metadata recovered
  after a loader patch; 217 imports across 24 libraries found.
- Upstream framework CTest suite passes (one executable containing many checks).
- Additional synthetic PRX tests pass: stripped module offset, high-bit offset,
  invalid/truncated bounds, and explicit rejection of compressed relocations.

### Failures and corrections

1. Sandboxed Git downloads failed with `getaddrinfo() thread failed to start`.
   Downloads succeeded using approved network access; no game data uploaded.
2. Python/py were app aliases and failed to execute. Current pipeline uses
   PowerShell/C++ and does not pretend Python is installed.
3. Initial standalone compiler call could not find `as`; a later direct CMake
   call could not find `cc1plus`. Build scripts now prepend the portable tool bin
   directory to process PATH. These were environment failures, not compiler bugs.
4. Upstream CTest initially failed renaming generated files in the sandbox's
   redirected temp directory (permission denied). A Windows rename workaround
   was tried, but failed too. Moving TEMP/TMP to `local/tmp` resolved it. The
   unnecessary rename code change was removed and tests passed again.
5. Initial main analysis reported no module and zero imports. Root cause: stripped
   section names. Patch uses bounded program-header module metadata; synthetic
   tests pass. Initial “no imports” report is invalid and has been superseded.
6. Movie module analysis initially reported zero relocations for psmf and failed
   reading libpsmfplayer's unrelocated imports. Both use PT_PSPREL2 streams the
   loader skips. Patch now rejects both explicitly; the analysis script removes
   stale success reports before attempts. No relocation implementation is faked.
7. Decryptor compilation emitted upstream `ec.c` array overread warnings in the
   ECDSA signing routines. This adapter performs decryption, not signing; no full
   upstream safety audit was performed. Warnings are retained in private logs.

### Evidence locations (ignored)

- `local/reports/game-inventory.json`: disc identity, module headers and hashes.
- `local/reports/iso-list.txt`: disc file inventory.
- `local/reports/main.json`, `main_imports.csv`, discovery CSVs: main analysis.
- `local/reports/framework-final-build.log`: passing build/tests.
- `local/reports/decryptor-build.log`: separate tool build warnings.
- `local/reports/game-analysis.log`: main analysis and explicit PRX failures.
- `local/decrypted/`: private decrypted executables; never stage or publish.

### Not achieved

No game code has been executed. No game AOT corpus or FFIV host has been built.
No window, collection menu, title screen, gameplay or save operation is verified.
The framework test result establishes tooling behavior only. No interpreter/JIT
has been used to run FFIV in this project.

### Next work, in order

1. Validate relocation and code/data boundaries, resolve missing NID names from
   reliable metadata, and inventory archives for additional executable code.
2. Choose the FFIV host integration with a per-import support/semantics ledger.
   Consider reusable host components from the inspected projects without bringing
   in game-specific patches or silently enabling interpreter fallback.
3. Resolve compressed PRX relocation requirements or provide real HLE movie-player
   behavior. Decide this from the actual boot path, not guessed dependencies.
4. Generate local AOT, compile a strict minimal host, and stop at the first genuine
   missing call/target. Record each execution failure and implement incrementally.
5. Prove cold-boot title/menu before gameplay, saves and enhancements.

Bootstrap is pinned/repeatable; no bit-identical binary claim. No publishing
approval has been requested because there is not yet a proposed GitHub upload.
