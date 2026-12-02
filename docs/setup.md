# Developer Setup

This guide covers building **Lunarian** (`Lunarian.exe`, `lunarian_runtime.exe`, and the
Windows release archive) from a fresh clone on Windows x64.

## Prerequisites

- **Windows 10 / 11 (x64)**
- **PowerShell 7** (`pwsh`)
- **Git** and **7-Zip** (`7z`) on `PATH`
- Your own legally dumped **Final Fantasy IV: The Complete Collection (USA, `ULUS-10560`)** PSP ISO

No Visual Studio installation, Python, or PSP SDK is required. `Bootstrap.ps1` downloads pinned,
SHA-256-verified copies of portable **CMake 3.31.6** and **w64devkit 2.5.0 (MinGW-w64 GCC 15.2)**
into the ignored `tools/` directory.

## Step-by-Step Build

```powershell
# 1. Download portable toolchain and fetch pinned external dependencies
#    (PSPRecomp + framework patch, pspdecrypt, at3_standalone)
.\scripts\Bootstrap.ps1

# 2. Build the static recompiler framework and run its regression suite
.\scripts\Build-Framework.ps1

# 3. Build the standalone PRX decryptor
.\scripts\Build-Decryptor.ps1

# 4. Build the Win32 launcher and run launcher unit tests
.\scripts\Build-Launcher.ps1 -Jobs 6

# 5. Extract & decrypt main.elf from your own ULUS-10560 ISO (stored under ignored local/)
.\scripts\Inspect-Game.ps1 -IsoPath '<path-to-your-ff4.iso>'
.\scripts\Analyze-Game.ps1

# 6. Generate all 188 AOT C++ units, build lunarian_runtime.exe, and run all runtime tests
.\scripts\Build-Runner.ps1 -Jobs 6
```

## Optional Release Optimization & Packaging

- **Maximum optimization** (`-O2` generated units):
  ```powershell
  .\scripts\Build-Runner.ps1 -Jobs 6 -ReleaseOpt
  ```
- **Package a clean Windows release zip** under `local\release\` (contains only launcher, tools,
  prebuilt host runtime static libraries, licenses, and toolchain setup script; verifies zero game
  files or generated game code are included):
  ```powershell
  .\scripts\Package-Release.ps1 -Version 1.0.0 -Jobs 6
  ```

## Directory Hygiene

- `local/`, `build/`, `external/`, and `tools/` are `.gitignore`d and must never be committed.
- All game ISOs, decrypted ELFs, generated C++ translation units, saves, screenshots, and release
  zips live exclusively under `local/`.
- Historical bring-up checkpoint notes are archived in [archive/](archive/).
