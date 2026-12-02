# Lunarian

Native Windows (x64) static recompilation of **Final Fantasy IV: The Complete Collection** for PSP (USA `ULUS-10560` v1.00).

Lunarian translates the game's MIPS/Allegrex executable into native C++ ahead of time—no emulator, interpreter, or JIT—and runs it against a lightweight Windows host layer (software PSP GE renderer, ATRAC3/ATRAC3+ & SAS audio over WinMM, Media Foundation H.264 FMV decoding, and host-backed `ms0:` saves).

> **Legal Notice:** This repository and any release packages contain **no** copyrighted game files, ISOs, firmware dumps, decryption keys, or recompiled game executables. You must supply your own legally dumped USA (`ULUS-10560`) PSP ISO. All extraction, decryption, and static recompilation happen locally on your own machine.

## Current Status

Playable on Windows x64 (`Lunarian.exe` + locally compiled `lunarian_runtime.exe`), verified through:
- Opening FMV (`FF4TA_DEMO.pmf`), Collection Select menu, and Title Screen
- 3D Red Wings overworld, Baron Castle, Mist Cave, Mist Dragon boss transition, Kaipo, Underground Waterway, and World Map
- Scripted & random ATB battles, magic/summon effects, ATRAC3+ BGM, SAS sound effects, and full Save/Load round-trips
- `-Interlude-` and `THE AFTER YEARS` boots (all three games share `main.elf`)

All settings default to **100% authentic PSP behavior** with zero gameplay modifications unless you opt into the built-in enhancements.

## Quick Start (Players)

1. Download and extract a Windows release zip (`Lunarian-v*-win64.zip`).
2. If you do not already have MinGW-w64 `g++` on your `PATH`, right-click `toolchain\Setup-Toolchain.ps1` and choose **Run with PowerShell** (downloads the verified portable `w64devkit` compiler into `toolchain\w64devkit`).
3. Double-click **`Lunarian.exe`**.
4. Click **Select ISO & Play** and choose your own `ULUS-10560` `.iso` file.
   - Lunarian verifies the ISO, loads `PSP_GAME/PIC1.PNG` directly from your ISO as its backdrop, runs the one-time local decryption, static recompilation, and link step to build your local `lunarian_runtime.exe`, and starts the game.
   - Every launch after that opens the game immediately.

## Quick Start (Developers)

Prerequisites on Windows: PowerShell 7, Git, and 7-Zip on `PATH`.

```powershell
# 1. Fetch pinned portable toolchain (CMake + w64devkit) and upstream dependencies
.\scripts\Bootstrap.ps1

# 2. Build the static recompiler, PRX decryptor, and launcher
.\scripts\Build-Framework.ps1
.\scripts\Build-Decryptor.ps1
.\scripts\Build-Launcher.ps1 -Jobs 6

# 3. Extract & decrypt main.elf from your own ULUS-10560 ISO
.\scripts\Inspect-Game.ps1 -IsoPath '<path-to-your-ff4.iso>'
.\scripts\Analyze-Game.ps1

# 4. Generate AOT units, build lunarian_runtime.exe, and run all runtime unit tests
.\scripts\Build-Runner.ps1 -Jobs 6

# Optional: launch the GUI launcher or run the runtime directly from the CLI
.\build\launcher\Lunarian.exe
.\build\runner\lunarian_runtime.exe --iso '<path-to-your-ff4.iso>' --window --pace

# Optional: assemble a clean, game-free Windows release zip in local\release\
.\scripts\Package-Release.ps1 -Jobs 6
```

## Features

- **Native Win32 Launcher (`Lunarian.exe`)**: One-click ISO validation, one-time local build with live progress bar, settings editor, and saves folder shortcut. Supports mouse, keyboard, and XInput controllers.
- **In-Game System Overlay (`R3` / `F10`)**: Translucent PSP-inspired menu rendered on the host buffer (works in both windowed and fullscreen, pauses emulation & audio cleanly while open). Shares `<ms0>/lunarian.ini` with the launcher and Win32 menu bar.
- **Display & Audio**: `1×–4×` integer scaling, aspect-preserving borderless fullscreen (`F11` / `Alt+Enter`), `Nearest` or `Linear` filtering, live FPS display, master volume & mute, and `F12` screenshots.
- **Optional Pixel Remaster-Style Enhancements** (all off / `1×` by default):
  - **Fast-Forward** (`Off` / `2×` / `4×` / `Uncapped`, toggleable with `F3`)
  - **Random Encounters** (`On` / `Off` — suppresses field random encounters across FF4, `-Interlude-`, and `THE AFTER YEARS` while keeping scripted and boss battles active)
  - **EXP & Gil Multipliers** (`0×` / `0.5×` / `1×` / `2×` / `4×`, safely clamped against overflow)

## Controls

| Action | Keyboard | XInput Controller |
| --- | --- | --- |
| D-Pad / Move | Arrow keys or `W`/`A`/`S`/`D` | D-Pad / Left Stick |
| Cross (`×`, Confirm) | `Z`, `Enter`, or `Space` | `A` |
| Circle (`○`, Cancel) | `X` or `Backspace` | `B` |
| Square (`□`) | `C` | `X` |
| Triangle (`△`, Menu) | `V` | `Y` |
| `L` / `R` Trigger | `Q` / `E` | `LB` / `RB` |
| `Start` / `Select` | `P` or `Shift` / `Tab` | `Start` / `Back` |
| **System Overlay Menu** | `F10` | **`R3`** (Right Stick Click) |
| **Toggle Fullscreen** | `F11` or `Alt+Enter` | Via `R3` Overlay |
| **Toggle Fast-Forward** | `F3` | Via `R3` Overlay |
| **Mute / Volume ±10%** | `F1` / `-` / `+` | Via `R3` Overlay |
| **Pause / Screenshot** | `F2` / `F12` | Via `R3` Overlay |
| Close Overlay / Exit Fullscreen / Quit | `Esc` | `B` / `R3` (closes overlay) |

### Useful Runtime CLI Flags

Run `lunarian_runtime.exe --help` for the full list. Common options:

- `--iso <path>` / `--ms0 <dir>` / `--elf <path>`: Override disc image, Memory Stick save directory, or decrypted ELF.
- `--window` / `--scale <1..4>` / `--filter <nearest|linear>` / `--volume <0..100>` / `--pace`: Windowed playback options (override `lunarian.ini` for the session).
- `--no-encounters` / `--exp-mult <0|0.5|1|2|4>` / `--gil-mult <0|0.5|1|2|4>`: Enable gameplay enhancements from the command line.
- `--max-frames <N>` / `--dump-frame <dir>` / `--inject-input <spec>` / `--profile <start:end>`: Headless testing and profiling flags.

## Project Layout

- `launcher/` — Standalone Win32 launcher (`Lunarian.exe`).
- `runner/` — Standalone PSP runtime host (`lunarian_runtime.exe`: cooperative kernel, HLE services, software GE rasterizer, SAS/ATRAC audio, PSMF movie player, overlay menu, gameplay boosts).
- `scripts/` — Bootstrap, build, test, and release packaging scripts.
- `patches/` — Reviewed patch set applied to the pinned `PSPRecomp` framework.
- `docs/` — Setup & architecture notes (historical bring-up checkpoint logs are archived under `docs/archive/`).

## Acknowledgements & AI Disclosure

This project was developed with substantial **AI assistance** across reverse engineering, C++ host/renderer/launcher implementation, testing, and documentation. All builds, tests, and gameplay verification were run and validated directly on Windows against the target `ULUS-10560` image.

Lunarian builds on the work of several open-source projects:
- **[PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp)** (MIT) — static MIPS/Allegrex AOT recompiler and core runtime.
- **[Yakumo](https://github.com/TeamGDB/Yakumo)** (MIT) — host kernel, ISO reader, texture decoder, and HLE design references.
- **FFmpeg / `at3_standalone`** (LGPL-2.1-or-later, via PPSSPP / `Tzeentchnet/psp-recomp`) — standalone ATRAC3 / ATRAC3+ audio decoding.
- **[pspdecrypt](https://github.com/John-K/pspdecrypt)** (GPL-3.0-or-later) — standalone PRX decryption tool used during one-time local setup.
- **[w64devkit](https://github.com/skeeto/w64devkit)** and **[CMake](https://cmake.org)** — portable Windows build toolchain.

## License

Original source code in this repository is licensed under the **MIT License** — see [LICENSE](LICENSE). Full third-party license terms and compliance details are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
