# Third-Party Notices & Licenses

**Lunarian** source code in this repository (`runner/`, `launcher/`, `scripts/`, `patches/`) is
licensed under the **MIT License** (see [LICENSE](LICENSE)).

Building and running the project uses or links the following third-party open-source components,
each governed by its own license. No copyrighted game code, game assets, firmware dumps, or keys
are included in this repository or in any packaged release.

---

## Linked / Compiled Components

### 1. PSPRecomp (`external/framework-1`)
- **Upstream:** https://github.com/jessicanataliagta/PSPRecomp
- **Pinned commit:** `f6e7d415c7f447b934cc3865a31eb725f353d659` (with `patches/framework-fixes.patch`)
- **License:** MIT License
- **Usage:** Static MIPS/Allegrex AOT recompiler (`psp_recomp.exe`) and core runtime library
  (`libpsprecomp_core.a`). Portions of `runner/src/platform/display_window.*` and
  `runner/src/platform/audio_output.*` are adapted from its MIT-licensed `profiles/vcs/host/` code.

### 2. Yakumo (design & MIT host utilities)
- **Upstream:** https://github.com/TeamGDB/Yakumo
- **License:** MIT License
- **Usage:** Portions of `runner/src/kernel/` (`kernel.*`, `iso_image.*`), `runner/src/hle/`
  (`hle_common.hpp`, `hle_threadman.cpp`, `hle_sysmem.cpp`, `hle_io.cpp`, `hle_utility.cpp`,
  `utility_store.hpp`), `runner/src/gpu/texture_decode.*`, and `runner/src/movie/psmf_demuxer.*`
  are adapted from Yakumo's MIT-licensed `profiles/mhp3rd/host/` implementation.

### 3. `at3_standalone` — FFmpeg Standalone ATRAC3 / ATRAC3+ Decoder
- **Origin:** Extracted from FFmpeg (Copyright (c) 2006–2013 Maxim Poliakovski, Benjamin Larsson,
  and the FFmpeg contributors) via PPSSPP (`ext/at3_standalone`), standalone CMake packaging from
  https://github.com/Tzeentchnet/psp-recomp (`third_party/at3_standalone`, commit
  `b56ff30ef5997b9f168209df8c33156e82402e7b`).
- **License:** **GNU Lesser General Public License v2.1 or later (LGPL-2.1-or-later)**
- **Usage:** Statically linked (`libat3_standalone.a`) into `lunarian_runtime.exe` for decoding PSP
  ATRAC3 / ATRAC3+ background music and PSMF movie audio.
- **Compliance:** Full source code for `at3_standalone` (including `COPYING.LGPLv2.1`) is fetched
  by `scripts/Bootstrap.ps1`, and `scripts/Package-Release.ps1` distributes relinkable static
  libraries + build scripts so end users can rebuild or relink against modified versions of
  `at3_standalone` in compliance with LGPL-2.1 §4 / §6.

---

## Standalone External Tools (Separate Executables)

### 4. pspdecrypt (`decrypt-prx.exe`)
- **Upstream:** https://github.com/John-K/pspdecrypt
- **Pinned commit:** `c156627db7634d395c380c0a9589130f603307fc`
- **License:** **GNU General Public License v3.0 or later (GPL-3.0-or-later)**
- **Usage:** Compiled into a separate standalone CLI tool (`decrypt-prx.exe`) invoked as a child
  process during one-time local setup to decrypt the user's own `EBOOT.BIN`. It is never linked
  into `lunarian_runtime.exe` or `Lunarian.exe`.

### 5. w64devkit (MinGW-w64 / GCC Toolchain)
- **Upstream:** https://github.com/skeeto/w64devkit (v2.5.0)
- **License:** Unlicense (build kit); GCC / MinGW-w64 runtime governed by GPL-3.0 with the GCC
  Runtime Library Exception and MinGW-w64 permissive licenses.
- **Usage:** Portable Windows C/C++ compiler toolchain used to compile the runner and locally
  generated AOT units.

### 6. CMake
- **Upstream:** https://cmake.org (v3.31.6)
- **License:** BSD-3-Clause
- **Usage:** Build configuration tool.

### 7. Windows Platform APIs
- **Components:** Win32 (`user32`, `gdi32`, `comdlg32`, `shell32`), WinMM (`winmm`), XInput
  (`xinput1_4.dll` / `xinput9_1_0.dll` via `LoadLibrary`), Windows Imaging Component (`windowscodecs`
  for decoding user-supplied `PIC1.PNG`), and Windows Media Foundation (`mfplat`, `ole32` for H.264
  FMV decoding). All are built-in Windows OS components; no third-party DLLs are redistributed.
