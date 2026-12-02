# FFIV PSP native Windows static recompilation

Status, 2026-12-02: **playable standalone Windows AOT runner (`ff4_recomp.exe`) verified through opening FMV, Collection & Title menus, 3D Red Wings overworld, scripted & random ATB battles, Baron Castle exploration, Mist Dragon boss glass-shatter transition, World Map, full Save/Load round-trip, `-Interlude-` / `THE AFTER YEARS` boots, a modern PSP-themed `R3`/`F10` in-window overlay menu, `F11` fullscreen, and Pixel Remaster-style optional Boosts (No Random Encounters, `0×–4×` EXP & Gil multipliers)** (targeting USA `ULUS10560` v1.00, 100% static AOT recompilation with zero interpreter/JIT fallback and zero external runtime DLLs).

> All earlier bounded boot-probe scripts (`scripts/boot-probe.cpp`, `scripts/Build-BootProbe.ps1`, `scripts/Build-AvcodecLoadProbe.ps1`, `scripts/Test-*.ps1`) remain preserved and passing as historical regression baselines below.

## Building and running the standalone runner (`ff4_recomp.exe`)

Prerequisites: PowerShell 7, Git, 7-Zip on `PATH`, and your own legally dumped `Final Fantasy IV - The Complete Collection (USA) (En,Ja,Fr).iso`.

```powershell
# 1. Bootstrap pinned portable toolchain & framework, decrypt main.elf (one-time)
.\scripts\Bootstrap.ps1
.\scripts\Build-Framework.ps1
.\scripts\Build-Decryptor.ps1
.\scripts\Inspect-Game.ps1 -IsoPath 'D:\your-own-copy.iso'
.\scripts\Analyze-Game.ps1

# 2. Generate all 188 AOT units, build standalone runner, and run runner unit tests
.\scripts\Build-Runner.ps1 -Jobs 6

# Optional: maximum optimization (-O3 -march=native -flto)
.\scripts\Build-Runner.ps1 -Jobs 6 -ReleaseOpt

# 3. Play in a paced native Win32 window with WinMM audio (default 2x = 960x544)
.\build\runner\ff4_recomp.exe --iso 'D:\your-own-copy.iso' --window --scale 2 --pace
```

### Runner CLI options

| Flag | Description |
| --- | --- |
| `--elf <path>` | Decrypted FF4 `main.elf` (default: `local/decrypted/main.elf`) |
| `--iso <path>` | Read-only PSP ISO image mounted as `disc0:` |
| `--ms0 <path>` | Writable Memory Stick directory for saves (default: `local/runner-ms0`) |
| `--window` | Open native Win32 display window with Options menu bar, WinMM audio, and live input (headless by default) |
| `--scale <N>` | Window integer scale factor `1..4` (default: `2` → `960x544`) |
| `--filter <mode>` | Window scaling filter: `nearest` (sharp) or `linear` (smooth; default: `nearest`) |
| `--volume <0..100>` | Master host audio volume percent (default: `100`) |
| `--no-encounters` | Disable random encounters (scripted/boss battles remain active; default: authentic PSP enabled) |
| `--exp-mult <0\|0.5\|1\|2\|4>` | Post-battle EXP multiplier (default: `1`) |
| `--gil-mult <0\|0.5\|1\|2\|4>` | Post-battle Gil multiplier (default: `1`) |
| `--pace` | Pace VBlanks to real-time PSP `60000/1001 Hz` (enabled automatically with `--window`) |
| `--max-frames <N>` | Stop cleanly after presenting `N` display frames (`0` = unlimited) |
| `--dump-frame <dir>` | Write PNG frame captures into `<dir>` |
| `--dump-every <N>` | Dump every `N`th presented frame (plus first non-black frame; default: `1`) |
| `--dump-overlay-preview <png>` | Write a headless PNG preview of the `R3` overlay rendered over a live game frame |
| `--inject-input <spec>` | Deterministic input injection: `<v:b:d>` or repeating `<v:b:d:period:end>` |
| `--profile <start:end>` | Print per-frame CPU / GE / texture / present timing breakdown over `[start, end]` |
| `--trace-hle` / `--trace-kernel` / `--trace-io` | Diagnostic HLE / kernel / I/O traces |

### Controls (`--window` mode)

| PSP Input | Keyboard | XInput Gamepad |
| --- | --- | --- |
| D-Pad | Arrow keys or `W`/`A`/`S`/`D` | D-Pad / Left Stick |
| Cross (`×`, Confirm) | `Z`, `Enter`, or `Space` | `A` |
| Circle (`○`, Cancel) | `X` or `Backspace` | `B` |
| Square (`□`) | `C` | `X` |
| Triangle (`△`, Menu) | `V` | `Y` |
| `L` / `R` Trigger | `Q` / `E` | `LB` / `RB` |
| `Start` / `Select` | `P` or `Shift` / `Tab` | `Start` / `Back` |
| System Overlay Menu | `F10` | `R3` (Right Stick Click) |
| Toggle Fullscreen | `F11` or `Alt+Enter` | Via `R3` Overlay (`Display → Fullscreen`) |
| Close overlay / Exit fullscreen / Quit | `Esc` | `B` / `R3` (closes overlay) |

### Modern PSP-themed `R3` overlay menu, Win32 Options bar & hotkeys (`--window` mode)

In `--window` mode, `ff4_recomp.exe` provides both a **modern PSP / FF4-inspired translucent in-window overlay menu** (`R3` on controller or `F10` on keyboard, working identically in windowed and fullscreen) and a synchronized native Win32 menu bar (`Display`, `Audio`, `Boosts`, `Emulation` — automatically hidden in fullscreen). All defaults are **100% authentic PSP** (zero guest RAM/register mutations when boosts are at their defaults). Persistent `[Display]`, `[Audio]`, and `[Boosts]` preferences are saved to `<ms0>/ff4_recomp.ini` (CLI flags override INI for that session; headless runs never read or write `ff4_recomp.ini`).

- **Overlay navigation**: `LB`/`RB` (or `Q`/`E`) switches between **`Display`**, **`Audio`**, **`Boosts`**, and **`System`** tabs; D-Pad / Left Stick / Arrow keys move and adjust toggles/sliders; `A` / `Enter` selects; `B` / `R3` / `F10` / `Esc` closes & resumes cleanly (pausing emulation and WinMM audio while open and eating all controller/keyboard input so nothing leaks into FF4).

| Menu / Action | Hotkey / Controller | Notes |
| --- | --- | --- |
| **System Overlay Menu** | `F10` / `R3` | Frosted midnight-blue PSP overlay with `Display`, `Audio`, `Boosts`, and `System` tabs |
| **Display → Fullscreen** | `F11` / `Alt+Enter` | Borderless fullscreen with 16:9 (`480:272`) aspect-preserving letterboxing; `Esc` exits fullscreen |
| **Display → Scale 1× / 2× / 3× / 4×** | Overlay / Menu | Resizable window with aspect-preserving letterboxing |
| **Display → Filter (Nearest / Linear)** | Overlay / Menu / `--filter` | Sharp `COLORONCOLOR` or smooth `HALFTONE` scaling |
| **Display → Show FPS** | Overlay / Menu | Live FPS & `ms/f` readout in the window title bar |
| **Audio → Mute** | `F1` / Overlay | Live host mute (zero guest impact) |
| **Audio → Master Volume (0%–100%)** | `-` / `+` / Overlay / `--volume` | Visual 10-segment bar in 10% steps |
| **Boosts → Fast-Forward (Off / 2× / 4× / Uncapped)** | `F3` / Overlay | Session-only host fast-forward; cleanly flushes/mutes WinMM audio and resumes at `1×` with zero latency buildup |
| **Boosts → Random Encounters (On / Off)** | Overlay / Menu / `--no-encounters` | Suppresses field random encounters only across FF4, `-Interlude-`, and `THE AFTER YEARS` (scripted/boss battles always trigger normally) |
| **Boosts → EXP Multiplier (`0×` / `0.5×` / `1×` / `2×` / `4×`)** | Overlay / Menu / `--exp-mult` | Scales post-battle EXP across all 3 games (clamped safely to `9,999,999`) |
| **Boosts → Gil Multiplier (`0×` / `0.5×` / `1×` / `2×` / `4×`)** | Overlay / Menu / `--gil-mult` | Scales post-battle Gil across all 3 games (clamped safely to `9,999,999`) |
| **System → Pause / Resume** | `F2` | Freezes guest clock & pauses WinMM audio cleanly |
| **System → Save Screenshot** | `F12` / Overlay | Saves clean native `480×272` PNG (without overlay) into `local/screenshots/` |
| **System → Capture GE Trace (60f)** | `F9` / Overlay | Captures the next 60 frames (`frame_00.png`..`frame_59.png`) + per-frame timing & compact GE command/register trace (`ge_trace.txt`) into `local/ge-capture/` |
| **System → Reset to Authentic PSP Defaults** | Overlay / Menu | Restores authentic PSP defaults (`On` / `1×` / `1×`, `100%` audio, `2×` Nearest) |

### Verified milestones (Phases A–I)

- **Phase A — Full AOT & Cooperative Kernel**: All 188 AOT units (`150,611` registered functions, `208` HLE imports), cooperative PSP scheduler with microsecond event clock, read-only ISO9660 `disc0:`, writable `ms0:`, and Allegrex VFPU4 RNG (`vrnds`/`vrndi`/`vrndf1`/`vrndf2`) + `madd`/`maddu`/`msub`/`msubu` 64-bit `hi:lo` carry/borrow fixes in `patches/framework-fixes.patch`.
- **Phase B — PSP GE Software Rasterizer & Win32 Presentation**: Direct-VRAM software rasterizer (`runner/src/gpu/`) supporting 2D/3D primitives, `GU_SPRITES` mirroring, CLUT4/8/16/32 textures, `CLEARMODE`, `CALL`/`RET`/`ORIGIN`/`BASE`, stall updates, `TRXKICK`, bicubic `BEZIER` (`0x05`) and cubic `SPLINE` (`0x06`) patch tessellation, headless PNG capture, and optional Win32 `DisplayWindow`.
- **Phase C — Audio Stack**: `sceAudio`, `sceSasCore` (32-voice PCM mixer, ADSR envelopes, VAG decoder), statically linked `at3_standalone` ATRAC3/ATRAC3+ decoding, and low-latency WinMM host audio output (`--window`) with silent headless pacing.
- **Phase D — `sceUtility` Dialogs & Savedata**: Full PSP dialog state machine (`MsgDialog`, `Savedata` modes 0–22 backed by `--ms0/PSP/SAVEDATA/`, `Osk`, `GamedataInstall`, `Screenshot`).
- **Phase E — Opening FMV (`scePsmfPlayer` + H.264 + ATRAC3+)**: Hardware-accelerated Windows Media Foundation H.264 (`h264_mf.c`, dynamic `LoadLibrary`) + PSMF demuxing + ATRAC3+ movie audio, advancing cleanly through `FF4TA_DEMO.pmf`, Collection menu, Title Screen, and Red Wings 3D overworld.
- **Phase F — Deep Gameplay, Performance, Save/Load & Collection Verification**:
  - **20.3× renderer/runtime speedup** via raw-VRAM early-Z rasterization, content-validated decoded texture caching (`98%+` hit rate), persistent present buffer, `timeBeginPeriod(1)` hybrid sleep+spin-wait 59.94 Hz pacing, low-latency WinMM streaming, and AOT production fastpaths.
  - **Gameplay & Battles**: Verified Baron Castle movement, Guard NPC dialogue, Pause/Equipment menus, Rosa & Cid cutscenes, Cecil's Bedchamber night scene, Kain joining, World Map overworld, scripted airship battles (`Floating Eye ×3` + `Red Fang` via `BEZIER`, `Zu` + `Blue Fang` via `SPLINE`), and playable World Map random ATB battle (`Goblin ×3` → `42 EXP earned.`, `35 Gil`, battle ATRAC3+ BGM & SAS SFX).
  - **Save & Load Round-Trip**: Verified saving `Data 01` on the World Map (`ULUS10560FFIV/PLAYDATA.4` + `ULUS10560System/PLAYDATA.ALL`) and loading it back in a fresh `ff4_recomp.exe` process directly onto the World Map.
  - **Complete Collection Coverage**: Verified **`-Interlude-`** and **`THE AFTER YEARS`** both boot directly through `main.elf` (zero additional PRX overlays) into their respective title screens and in-game prologues.
- **Phase G — GE Rendering Accuracy & Battle-Transition Polish**: Fixed `THROUGH`-mode culling (Cecil's Bedchamber night overlay), implemented PSP stencil test/ops (`0x24`/`0xDC`/`0xDD`, fixing overlapping battle menu bleed), crack-free 16.4 fixed-point rasterization, bilinear texture filtering, PSP 4×4 dithering, zero-copy linear `RGBA8888` VRAM RTT sampling, and separable Bezier tessellation.
- **Phase H (Part 1) — External Win32 Options Menu, Fast-Forward & Live `F9` GE Capture**: Added pure-Win32 `Display`/`Audio`/`Emulation` menu bar, aspect-preserving letterboxing, `Alt+Enter` borderless fullscreen, `--filter`/`--volume` flags, `<ms0>/ff4_recomp.ini` persistence (`--window` only), glitch-free fast-forward audio reset (`F3`), `F12` screenshots, and `F9` 60-frame live GE trace + PNG capture (`local/ge-capture/`).
- **Phase H (Part 2) — Mist Dragon Boss Glass-Shatter GPU & Mist Cave Audio Fixes**: Fixed boss glass-shatter rendering & lag (PSP hardware diffuse/specular lighting, `0x25 ANTIALIASENABLE` bounds fix eliminating Z-buffer/feedback bleed on shard edges, stencil `zpass=REPLACE` fast path, `on_texflush` union, and Mist Cave replace/additive blend fast paths) plus Mist Cave audio crackle fixes (authentic PS1/PSP SPU LFSR noise generator, pitch-sweep 2-sample lookahead continuity, and WinMM prebuffer/DAC headroom).
- **Phase I — Modern PSP-Themed `R3` Overlay Menu, `F11` Fullscreen & Pixel Remaster Boosts**: Added `F11` fullscreen toggle, frosted midnight-blue `R3`/`F10` in-window overlay menu (`Display`/`Audio`/`Boosts`/`System` tabs, synchronized with the Win32 menu bar and `<ms0>/ff4_recomp.ini`), and zero-mutation-by-default Pixel Remaster boosts across FF4, `-Interlude-`, and `THE AFTER YEARS` (headlessly verified: `--no-encounters` suppressed 57 Overworld step rolls with 0 battles; `--exp-mult 4 --gil-mult 4` scaled Sand Worm battle rewards `82 → 328 EXP` / `41 → 164 EXP earned` per party member and `22 → 88 Gil`).

### Measured headless performance (`--profile`, unpaced Release build)

| Scene | Frame Range | Total (`ms/f`) | Effective FPS | Breakdown (`AOT+HLE` / `GE_raster` / `GE_tex` / `present`) |
| --- | --- | ---: | ---: | --- |
| 3D Red Wings Overworld | `2050..2550` | `5.19 ms/f` | `192.5 FPS` | `0.38` / `4.33` / `0.15` / `0.33 ms/f` |
| Airship Battle (`BEZIER` spell) | `6200..6700` | `8.50 ms/f` | `117.6 FPS` | `0.30` / `7.77` / `0.13` / `0.30 ms/f` |
| Baron Castle (2D tilemaps/sprites) | `12000..13000` | `5.40 ms/f` | `185.1 FPS` | `0.21` / `4.77` / `0.11` / `0.31 ms/f` |
| World Map ATB Battle (`Goblin ×3`) | `4020..5020` | `2.56 ms/f` | `390.1 FPS` | `0.18` / `1.97` / `0.12` / `0.29 ms/f` |

All scenes run 2×–6.5× faster than the `16.68 ms` real-time 59.94 Hz PSP frame budget.

---

## Historical bounded boot-probe baseline (2026-11-28)

The section below documents the frozen incremental 321-routine boot-probe investigation that preceded the standalone runner (`runner/`). Those probes remain runnable via `scripts/Build-BootProbe.ps1`, `scripts/Build-AvcodecLoadProbe.ps1`, and `scripts/Test-*.ps1`.

The 321-routine main-continuation probe executes startup, memory management,
worker scheduling and the UMD callback, then starts the bounded 0x300 module load.
DevModule waits while the main thread processes pending flags and starts the
memory-stick device request. After reading real local-volume capacity it builds
the installation-metadata path and performs a real, timed metadata lookup.
While that caller waits, another native worker sets its flag, initializes math
registers, allocates an object and configures PSP sampling. Its next update
reads explicit virtual English/Cross preferences, stores them and writes them
back through the setting service, then consumes its explicit virtual startup
input record. Original input calculations and object predicates execute,
followed by the sound manager getter, its empty-list update and the secondary
sound-state getter. The larger sound-state update starts and its original
selection helper returns on the actual empty-root path. Record reconciliation
constructs its temporary list through the original allocator, executes the
empty-container traversal, resets its cursor and releases the temporary sentinel
through native cleanup/free code. The original heap partition is restored.
The zero-cursor iterator returns normally, a third empty-container pass runs,
and the existing collection's update acquires its modeled PSP lightweight mutex.
Its initialized empty containers complete their pruning passes, and the original
unlock releases the mutex. The native controller initializer returns and
publishes its object. The next initializer allocates and constructs its 160-byte
object, publishes it and enters the first GE initialization branch. A tested
address query returns the framework's backed PSP video-memory address. Original
code resets five GU context records, creates a retained kernel event flag through
the host service, stores its ID and registers a retained GE callback descriptor.
A bounded GE frontend processes the first 212-word state-only list, including
matrix writes and its FINISH/END pair. Bounded ListSync and DrawSync pass; the
game retires that list, sets its GU marker and starts a new command buffer.
Original default and buffer writers emit 15 commands while the new GPU list
remains stalled. The worker configures LCD mode and waits for its next vblank;
the earlier SoundMain timer resumes and reaches a contended module semaphore.
The idle semaphore wait is queued and parked without granting a token. An
explicit neutral sample is delivered before Main resumes its timed metadata
lookup and checks the second installation file. The explicit writable virtual
card query and native storage unlock complete. Main polls seven actual worker
states, waits for vblank, and the coincident timer handoff selects the display
worker. Its original mode/display-buffer returns complete, followed by depth
buffer setup, screen offset, state enables/disables, viewport/depth/scissor,
blend, shade, texture and front-face defaults. The original initializer returns
with49 command words emitted. Original list finish adds FINISH/END; the bounded
frontend processes51 state/terminal words and queues its retained finish event.
The original finish callback executes in a checked diagnostic IRQ context;
the interrupted worker is restored and native finish returns204 bytes to its
caller. Original GU synchronization retires the completed list, and the game
installs its user callback pointers. Original display enable requests a deferred
RGBA8888 framebuffer at04088000 with stride512. The bounded display service
retains that request for virtual time50050. The worker sets its display flag,
waits for vblank and hands control to Main at33367; no buffer has latched yet.
Main's next original loop updates its counter, checks storage and seven worker
states, then waits for50050. An explicit neutral input event is delivered at34185
before DevModule's41684 timer resumes its saved continuation at0891D848.
That original code requests SASCORE301. A bounded load-state contract retains
the module and stages its loader until66684. The pending framebuffer then
latches at50050 before the two vblank waiters are released, selecting the
display worker at0891EAB4. This changes display metadata; no image is presented.
The worker's original arena initialization now allocates its owner, descriptor
and4096 bookkeeping records, initializes the remaining VRAM range and publishes
the arena. Configuration restores its frame and reaches the next graphics
initializer08907D5C, with input and loader deadlines preserved.
That initializer now executes the original empty-resource cleanup and globals
reset, then starts resource initialization and follows its null-list destruction
path. The next dependency is pool constructor0890EA74; CPU/RAM/VRAM, the arena
heap and all pending scheduling state remain checked.
The original pool constructor now completes: it uses reserved VRAM04154000,
initializes its static descriptor and label, computes256x256 dimensions and
exact1/256 scales, and writes ten command-template words to RAM. No commands are
submitted. Its caller next requests allocator-hook setter08A100E8.
Original SDK setters now retain the game's two allocator/free pairs. Their real
configuration wrappers write16/64-byte-alignment records and apply conditional
inheritance. The resource initializer restores its frame and returns into
graphics initializer0891C270.
That original initializer now allocates640 bytes with a real manager lock pair.
Its constructor executes the shared base/ID initialization, scalar defaults and
two VFPU identity matrices. Original0891B744 now normalizes its direction and
stores viewing matrices; its original angle library and helper now return,
store -pi/2 and build a further transformed matrix. Original tangent and both
butterfly vector operations now build the perspective matrix and combined view,
using the reviewed pair/quad VBFY1 framework fix. Original matrix/parameter
storage and its pointer setter now return, completing the concrete constructor.
The parent publishes the object, resets its view and completes orthographic
setup. Its caller allocates and aligns393280 bytes under the original manager
lock, starts context4 under one interrupt pair and writes three original buffer
words. Its cursor setter and draw-buffer configuration now append three more
words. The repeated LCD-mode request stages a wait until66734 and a pending
handoff to ready Main100 at50050; neither the switch nor mode completion has
executed in this checkpoint.
Drawing,
framebuffer presentation and hardware GPU timing remain absent.
The bundled VCS GE/DX12/software renderer is a reuse candidate, with FFIV
integration unverified. This is the tested neutral-input startup path. See the
[display-mode wait and scheduler review](docs/display-mode-review.md),
[draw/display buffer review](docs/gu-buffer-review.md),
[command-buffer start and dither review](docs/gu-list-start-review.md),
[DrawSync and GU return review](docs/ge-draw-sync-review.md),
[GE state-list review](docs/ge-state-list-review.md),
[GE callback-registration review](docs/ge-callback-review.md),
[GU reset and event-flag review](docs/gu-state-reset-review.md),
[GE startup/backend assessment](docs/ge-startup-review.md),
[next-object construction review](docs/next-object-review.md),
[collection pruning and completion review](docs/sound-collection-prune-review.md),
[collection update and locking review](docs/sound-collection-update-review.md),
[record iteration review](docs/sound-record-iteration-review.md),
[native cleanup review](docs/sound-list-cleanup-review.md),
[sound container continuation review](docs/sound-container-review.md),
[temporary-list allocation review](docs/sound-temporary-list-review.md),
[sound-state startup review](docs/sound-state-startup-review.md) and
[sound manager continuation review](docs/sound-manager-update-review.md). Earlier
checkpoint profiles remain reproducible. There is no complete FFIV executable
or renderer. See the [Windows input and native startup review](docs/windows-input-startup-review.md).
The [sample buffer and clock](docs/controller-samples-review.md), bounded idle
sample delivery and [available-buffer reads](docs/controller-delivery-review.md)
and a [bounded controller wait/wake path](docs/controller-wait-review.md) are
tested separately, including [end-of-vblank timing and ordinary timer ties](docs/controller-timer-review.md).
[Joint reader/timer arbitration](docs/controller-joint-review.md) also passes
isolated tests, as do [last-thread reads](docs/controller-idle-read-review.md).
A real Windows keyboard diagnostic is now tested separately. Live key sampling
is not yet attached to the game's event loop; the native probe uses only its
declared initialization record and a declared neutral test sample. The native
scan and storage unlock complete; next is committing the staged Main handoff
while preserving input50868 and loader66684.
Nonempty user callback delivery and rendering remain dependencies. See the
[storage protection review](docs/storage-protection-review.md),
[idle vblank review](docs/idle-vblank-review.md) and
[main storage continuation review](docs/main-storage-return-review.md).
The [depth and state setup review](docs/gu-depth-state-review.md) covers the
latest original command writers and their exact native checkpoints.
The [completed defaults initializer review](docs/gu-defaults-completion-review.md)
covers the longer verified return and corrects historical screen-offset naming.
The [list-finish and interrupt review](docs/gu-finish-interrupt-review.md) covers
actual state-only processing, original callback execution and their limits.
The [GU synchronization and framebuffer review](docs/gu-sync-framebuffer-review.md)
covers completed-list retirement, callback pointer stores, the deferred display
request and the original worker's vblank handoff. Reproduce with
`scripts/Build-AvcodecLoadProbe.ps1 -DisplayFramebuffer -IsoPath <your-ISO-path>`.
The [Main loop and vblank input review](docs/main-vblank-input-review.md) covers
the later continuation and ordering checks. Its latest profile is
`scripts/Build-AvcodecLoadProbe.ps1 -MainVblankInput -IsoPath <your-ISO-path>`.
The [DevModule, SASCORE load and framebuffer latch review](docs/devmodule-sas-latch-review.md)
covers the latest service and event checks. Reproduce them with
`scripts/Build-AvcodecLoadProbe.ps1 -FramebufferLatch -IsoPath <your-ISO-path>`.
The [graphics arena review](docs/graphics-arena-review.md) records the latest
five original bodies, full CPU/RAM/VRAM predictions and corrected checkpoint
failure. Its profile is
`scripts/Build-AvcodecLoadProbe.ps1 -GraphicsArenaRange -IsoPath <your-ISO-path>`.
The [graphics globals and resource review](docs/graphics-globals-review.md)
covers the latest seven bodies and actual empty-resource path. Reproduce with
`scripts/Build-AvcodecLoadProbe.ps1 -GraphicsResourceInit -IsoPath <your-ISO-path>`.
The [graphics pool and dimensions review](docs/graphics-pool-review.md) covers
the completed constructor, native calculations and command templates. Its profile
is `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsPoolDimensions -IsoPath <your-ISO-path>`.
The [graphics allocator review](docs/graphics-allocator-review.md) covers actual
hook stores, configuration and the resource-initializer return. Reproduce with
`scripts/Build-AvcodecLoadProbe.ps1 -GraphicsAllocatorConfig -IsoPath <your-ISO-path>`.
The [graphics object and defaults review](docs/graphics-object-review.md) covers
the640-byte allocation, real mutex checks, common base and matrix stores. Its
profile is `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsObjectDefaults -IsoPath <your-ISO-path>`.
The [graphics vectors review](docs/graphics-vector-review.md) covers native
normalization, viewing matrices and the angle-helper inputs. Its
profile is `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsVectorSetup -IsoPath <your-ISO-path>`.
The [angle-library and projection-input review](docs/graphics-angle-review.md)
covers the original angle return, transformed matrix and24 separate library checks.
Its profile is `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsAngleLibrary -IsoPath <your-ISO-path>`.
The [tangent and perspective review](docs/graphics-tangent-review.md) covers the
original tangent return, VBFY1 framework fix and perspective/view matrices.
Its profile is `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsTangent -IsoPath <your-ISO-path>`.
The [matrix storage and constructor-return review](docs/graphics-matrix-storage-review.md)
covers actual matrix/parameter stores, the uninvoked future handler, concrete
constructor return and original object publication, plus five isolated cases.
Its profile is `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsMatrixStore -IsoPath <your-ISO-path>`.
The [orthographic and command-buffer review](docs/graphics-orthographic-review.md)
covers the native initializer return, allocation/ownership, context4 and header
stores, with nine matrix/cursor cases. Its profile is
`scripts/Build-AvcodecLoadProbe.ps1 -GraphicsOrthographic -IsoPath <your-ISO-path>`.
The [buffer resume and ready-peer display review](docs/graphics-buffer-resume-review.md)
covers original cursor/draw/display calls and the stateful display wait while
Main is ready. Its profile is
`scripts/Build-AvcodecLoadProbe.ps1 -DisplayModePeerWait -IsoPath <your-ISO-path>`.
The [Main handoff and SASCORE return review](docs/main-mode-sas-return-review.md)
covers Main's third original loop, the next explicit neutral sample and the
actual loader return at66684. The loader's original index2 request stops at the
missing ATRAC3PLUS302 load-time contract, while Main/display remain parked66734.
Its profile is
`scripts/Build-AvcodecLoadProbe.ps1 -SascoreReturn -IsoPath <your-ISO-path>`;
`-MainAfterModeWait` retains the earlier Main-vblank checkpoint.
The [ATRAC module load review](docs/atrac-module-load-review.md) covers the
32KiB shared reservation, version/context initialization and delayed loader
result. Earlier display/Main timers release at66734, and the actual display
owner completes its pending mode request while Main remains ready.
Its profile is
`scripts/Build-AvcodecLoadProbe.ps1 -AtracModuleLoad -IsoPath <your-ISO-path>`.
This contract enables no decoder API or audio playback.
The [resumed framebuffer request review](docs/display-mode-buffer-request-review.md)
covers the original enabled-display branch and real deferred framebuffer call
at66734, queued for83417. The latest profile deliberately pauses after that API
effect, before the native graphics epilogue. Run the prerequisite DevModule
probe first (which generates `local/dev-resume-probe/functions.csv`), then the
resumed framebuffer probe:
`scripts/Build-DevResumeProbe.ps1 -IsoPath <your-ISO-path>`
`scripts/Build-AvcodecLoadProbe.ps1 -DisplayModeBufferRequest -IsoPath <your-ISO-path>`
Standalone core/audio unit suites live in `scripts/Test-*.ps1` (for example
`Test-SasPcmMixer.ps1`, `Test-SasCoreServices.ps1`, `Test-SasRenderJob.ps1`,
`Test-VagDecoder.ps1`, `Test-AtracIdleDecode.ps1`, `Test-Output2Idle.ps1`,
`Test-Output2TimedIdle.ps1`, `Test-DisplayFramebuffer.ps1`, `Test-GeStateList.ps1`).

This project targets Final Fantasy IV: The Complete Collection for PSP, initially
USA ULUS10560 v1.00. No game files, extracted assets, generated game code, keys,
save files or captures belong in Git. Put private work under `local/`; the original
dump can remain outside this repository. Downloads belong under ignored `external/`
and `tools/`. Do not use `git add -f` for these directories.

Read [the assessment](docs/feasibility.md), [setup instructions](docs/setup.md),
and [the investigation log](docs/progress.md).

## Reproduce the current tooling milestone

From PowerShell 7 in the project directory, with Git and 7-Zip on PATH:

```powershell
.\scripts\Bootstrap.ps1
.\scripts\Build-Framework.ps1
.\scripts\Build-Decryptor.ps1
.\scripts\Inspect-Game.ps1 -IsoPath 'D:\your-own-copy.iso'
.\scripts\Analyze-Game.ps1
```

The final command currently **fails explicitly for both bundled movie modules**:
their compressed PSP relocations are unsupported. The main executable's report
and 217 imports are written successfully to `local/reports/`. This failure is a
recorded limitation, not an installation error to suppress.

Dependencies are pinned in `dependencies.json`; our loader changes are in
`patches/framework-fixes.patch`. The build checks the framework revision and exact
patch before compiling. Archives have SHA-256 checks. This reproduces the tooling
configuration; bit-identical Windows binaries have not been demonstrated.

No GitHub repository or remote has been created. Publishing requires the owner's
approval and a review of exactly which files would be uploaded.

## First recompiled execution probe

After the tooling build and main-executable analysis:

```powershell
.\scripts\Build-BootProbe.ps1
```

This generates only the reviewed startup routines and import wrappers under ignored
`local/boot-probe/`, compiles them, and checks the first stopped state. The probe
executable intentionally returns 10 for the expected missing service; the script
accepts that diagnostic result. It also tests a second probe with two stateful
version services, which reaches thread creation. Neither result is a successful
game boot. A third probe creates the dormant thread and stops at StartThread;
A fourth probe starts user_main after the root returns and stops at its first
heap request. See [the service ledger](docs/services.md).

A fifth mode establishes the requested heap using memory shared with stack and
ELF reservations, then stops at untranslated startup code. It verifies the heap
values the game recorded and runs allocator collision/failure tests.

That mode now also reaches the startup callback table. A conservative recognizer
translates straight-line initializers; those with control flow require review.
Explicitly reviewed ranges now cover the remaining initializers and their used
helpers. All 39 callback entries are observed, and execution stops at a formatting
path after startup initialization. The translated text path now passes narrow
output tests and reaches the missing stdout service. No callback is bypassed.

A sixth mode binds a real diagnostic stdout sink, captures the game's first
write, and continues to the next untranslated game initialization routine.
Output bytes remain under ignored local/reports/game-stdout.log.

A seventh mode translates the game's allocator initialization and models its
interrupt lock state. It reaches lightweight-mutex creation and checks actual
recompiled allocations; interrupt delivery and general scheduling are still absent.

An eighth mode (`--mutex`) implements lightweight-mutex creation and uncontended
recursive lock/unlock with shared guest-memory state. The recompiled memory check
completes one lock/unlock pair and reaches untranslated routine `0x088F68C4`.
Post-checkpoint tests execute the game's wrappers through nested lock/unlock and
verify its own recursion counter, owner and preserved registers. Contention,
waiters, timeouts, callbacks and deletion remain unsupported; no title screen yet.

That eighth mode now also executes the next startup object construction path,
including the game's manager allocator, node pools and second mutex (90 routines
total). It stops at untranslated `0x088F8A58`. Checks validate object links and
the full used/free block partition; synthetic recompiled allocations exercise
front/back splits while preserving existing startup objects. Freeing, general
allocation failure paths and the next subsystem remain unverified.

The buffer setup and part of the following device constructor now run as well
(93 routines). The eighth mode stops at callback creation. A ninth mode
(`--callbacks`) records the callback's owner, entry and argument, then stops at
the missing `sceIoDevctl` service. Callback registration is tested; execution,
notifications, storage devices and completion of that constructor are not yet
implemented. No callback is silently skipped or reported as executed.

A tenth mode (`--memstick`) models the observed device callback-registration
request with an explicit virtual inserted/FAT-ready profile. It queues one
notification and completes the device constructor, then stops at untranslated
`0x088F0D0C`. Checks verify the completed links, third mutex and retained pending
notification. This profile has no filesystem or save support. Callback delivery,
card transitions and other device requests remain unimplemented.

An eleventh mode (`--system-callbacks`) records the exit callback and a power
callback slot with an explicit virtual AC/battery profile, queuing initial power
status. The recompiled startup path then reaches the game's thread-group
launcher (96 routines total). It stops on a worker's attributes `0`, which the
current bootstrap-only thread model rejects. Both device/power signals remain
pending; no callback delivery, shutdown or suspend support is implied.

A twelfth mode (`--workers`) accepts the observed attributes `0` and prepares
zero-argument workers with separate stacks. The background worker becomes ready;
the higher-priority device worker remains dormant at an explicit priority-handoff
stop. Neither has executed. A ready queue and consumed bootstrap activation are
tested; actual preemption, blocking and general scheduling remain unimplemented.

A thirteenth mode (`--handoff`) now performs the StartThread priority switch
after native frames unwind and executes the recompiled device worker. It stops
at missing `sceKernelCreateSema`. The paused parent's full stack/context and
pending notifications are verified intact. Corpus: 100 routines. General waits,
wakeups, callback delivery and returning execution to the parent remain unfinished.

A fourteenth mode (`--semaphores`) implements the observed FIFO binary semaphore
and bounded wait/wakeup scheduling. The device worker acquires/releases it, then
sleeps through SleepThreadCB; the parent resumes and starts more workers. The
sound thread now constructs its state, two mutexes, buffer and 32 slot objects.
Execution now enters subworker construction and stops at missing
`sceKernelCreateMutex`, before any sound subworker starts.
The object graph and volume values are checked; no audio service or output is supported.
Contention/wakeup are tested separately; the native semaphore is uncontended.
Callback delivery, WakeupThread, timeouts, idle/timing and general waits are absent.

A fifteenth mode (`--kernel-mutexes`) adds real uncontended regular kernel-mutex
creation, ownership, recursion and release (125 routines). Sound startup uses
one mutex and finishes its first subworker object. It creates the Bgm0 thread,
then stops because four-byte StartThread arguments are unsupported. That thread
is dormant and has not executed. Mutex contention, timeouts and callback locks
stop explicitly; audio and the title screen remain unimplemented.

A sixteenth mode (`--thread-args`) copies valid positive-length thread arguments
into each child's stack, with the PSP alignment and entry-frame layout. The game
now prepares Bgm0/Bgm1 with separate index arguments and commits their IDs. Both
are ready but have not executed. Sound-main now completes its four initialization
calls and executes the first processing state (144 routines). It marks device
slot 0 pending and stops at missing `sceKernelWakeupThread`, holding the request's
semaphore token. The device is still asleep. No processing iteration or audio
output has completed. Earlier modes retain their previous strict stops.

A seventeenth mode (`--wakeups`) makes sleeping threads ready and retains wake
credits for live ready threads. The game accepts all three device requests,
releases its semaphore and advances sound state to 2. The device is ready with
two credits but has not resumed. Execution stops at missing
`sceKernelDelayThreadCB(100)`; timing, audio and the title screen remain unimplemented.

An eighteenth mode (`--timed-waits`) records a virtual delay deadline, blocks
sound-main and resumes the device at its saved continuation. The device stops
at missing `sceDisplayWaitVblankStartCB`. Deadline expiry is tested separately;
the game-run virtual clock remains zero. This diagnostic clock has no automatic
CPU-time or idle advancement and supports one outstanding delay. Audio, rendering
and the title screen remain unimplemented.

A nineteenth mode (`--vblank-waits`) allows simultaneous virtual delay/vblank
deadlines. The device blocks on its next modeled vblank and `user_main` resumes,
commits the sound-main ID, then stops at an unsupported VFPU thread-creation flag.
Virtual time is still zero: no deadline expired, vblank occurred or frame rendered.
VFPU thread setup is the next review step; this is still startup, before a title screen.

A twentieth mode (`--vfpu-threads`) admits the observed VFPU creation flag and
initializes independent vector/control state. A separate generated-code fixture
tests a limited VFPU subset and strict unsupported-opcode stopping. The game
creates MyThread-Main as ready, then stops at missing `sceKernelGetThreadExitStatus`.
That main thread has not executed. See [VFPU review](docs/vfpu-review.md) for scope;
this does not establish full VFPU, audio, rendering or title-screen compatibility.

A twenty-first mode (`--exit-status`) answers thread-exit-status queries from
known modeled states. Startup queries all seven launched workers, then stops
at a callback-enabled vblank wait because user_main has pending notifications.
Callback delivery remains unimplemented; notifications are preserved. The main
game thread is still ready and unexecuted, with no audio or rendered output.

`scripts/Build-CallbackProbe.ps1` adds a separate 149-routine experiment after
rechecking all 21 earlier modes. Both actual pending memory-stick/power callback
bodies return and change the expected game state; the interrupted CPU and
protected stacks are preserved. This probe stops before vblank continuation or
Main execution. See [callback review](docs/callback-review.md) for limits.

`scripts/Build-CallbackWaitProbe.ps1` tests the next step in a separate
150-routine corpus: both callbacks return, user_main blocks for vblank and the
actual Main prologue executes. It stops at unsupported
`sceKernelChangeCurrentThreadAttr`; no timer has expired and there is no rendered
output. See [callback wait review](docs/callback-wait-review.md) for exact scope.

`scripts/Build-MainAttributeProbe.ps1` adds a 151-routine probe. Main's request
to retain its existing VFPU flag succeeds, its FPU-control setup runs, and the
real readiness check returns false. Main blocks for vblank; the scheduler selects
Disc and stops at its untranslated entry. See
[thread attribute review](docs/thread-attribute-review.md). No readiness flag is
forced, timer expired or game output produced.

`scripts/Build-DiscProbe.ps1` adds a 153-routine corpus. Disc's actual initializer
creates its own callback, and a separate mode registers it with a checked UMD
callback registry. The next stop is unsupported `sceUmdCheckMedium`; no disc
presence/readability or filesystem access is claimed. See
[Disc startup review](docs/disc-start-review.md).

`scripts/Build-MediaProbe.ps1 -IsoPath '<your ISO path>'` verifies and holds the
reviewed dump read-only, then answers the real medium query from that backing
image. The game reaches unsupported `sceUmdActivate(1, "disc0:")`; activation,
readiness and guest filesystem reads remain absent. See
[medium review](docs/umd-medium-review.md) for checks and limits.

The media build also tests `--umd-activate`: it accepts the verified-image
activation request, queues its reviewed protocol notification and records pending
completion. The next stop is unsupported `sceUmdWaitDriveStat(0x20)`.
Activation has not completed and disc0: is not readable/mounted. See
[activation review](docs/umd-activation-review.md).

The media build also runs `--umd-drive-wait`: Disc genuinely blocks on its
pending readable-state wait and preserves its callback notification. The eighth
switch selects Decode, stopping at its untranslated entry. Five paused thread
stacks/contexts remain checked; no activation completion or time advancement
occurs. See [drive-wait review](docs/umd-drive-wait-review.md).

`scripts/Build-DecodeProbe.ps1 -IsoPath '<your ISO path>'` adds a separate
156-routine corpus. Actual Decode startup constructs an object and eight-record
pool, then stops at untranslated routine 0x0892FF50. Heap accounting, every
previous allocation's payload and all five paused stacks/contexts are checked.
No decoding work or game output is established. See
[Decode startup review](docs/decode-start-review.md).

`scripts/Build-DecodeRegistrationProbe.ps1 -IsoPath '<your ISO path>'` adds a
157-routine corpus. Actual registration creates a shared root, links Decode's
object and returns through its initializer. The next stop is untranslated
readiness helper 0x088FB8D8. Links, heap accounting, old payloads and paused
contexts remain checked. See [registration review](docs/decode-registration-review.md).

`scripts/Build-DecodeIdleProbe.ps1 -IsoPath '<your ISO path>'` adds a 160-routine
corpus. The real Decode readiness/getter and empty-list work path reach sleep;
the ninth switch selects Data and stops at its untranslated entry. Six paused
stacks/contexts remain checked. No records have been decoded. See
[Decode idle review](docs/decode-idle-review.md).

`scripts/Build-DataProbe.ps1 -IsoPath '<your ISO path>'` adds a 163-routine
corpus. Data constructs its mutex, two base records and 64-record pool, then
writes the pointer used by Main's first readiness check. Initialization stops
at untranslated helper 0x088F8F80; Main has not resumed. Existing payloads and
six paused contexts remain checked. See [Data startup review](docs/data-start-review.md).

`scripts/Build-DataPoolsProbe.ps1 -IsoPath '<your ISO path>'` adds a 165-routine
corpus. The auxiliary pools are constructed and Data's initializer returns;
actual readiness/getter code reaches untranslated processing entry 0x088FB1F0.
Pool/heap invariants, prior payloads and six paused contexts remain checked.
No Data processing or asset access is established. See
[Data pools review](docs/data-pools-review.md).

`scripts/Build-DataIdleProbe.ps1 -IsoPath '<your ISO path>'` adds a 166-routine
corpus. Data's real empty-list path locks/unlocks its mutex and sleeps. The
tenth switch selects Bgm0, stopping at its untranslated entry. Seven paused
contexts remain checked; no asset reads or audio are established. See
[Data idle review](docs/data-idle-review.md).

`scripts/Build-BgmStartProbe.ps1 -IsoPath '<your ISO path>'` adds a 168-routine
corpus. Bgm0's actual entry reads its copied channel argument and looks up its
existing worker object, then stops before untranslated processing at 0x0892A78C.
Full CPU/frame, unchanged heap and seven paused contexts remain checked.
No audio has run. See [Bgm0 startup review](docs/bgm-start-review.md).

`scripts/Build-BgmProcessProbe.ps1 -IsoPath '<your ISO path>'` adds a 169-routine
corpus. Bgm0's empty-work processing performs two mutex lock/unlock pairs and
selects idle handler 0x08929E1C through the real table, stopping before it runs.
Full CPU/stack, unchanged heap and seven paused contexts remain checked.
See [Bgm0 processing review](docs/bgm-process-review.md).

`scripts/Build-BgmIdleProbe.ps1 -IsoPath '<your ISO path>'` adds a 170-routine
corpus. Bgm0's real idle handler releases its mutex and sleeps. The eleventh
switch selects Bgm1, pausing before its already translated entry executes.
Eight paused stacks/contexts remain checked; no audio has run. See
[Bgm0 idle review](docs/bgm-idle-review.md).

`scripts/Build-Bgm1Probe.ps1 -IsoPath '<your ISO path>'` uses the same 170-routine
corpus to execute Bgm1's actual channel-one startup and sleep. The twelfth switch
reaches untranslated Background entry 0x08932B1C. Nine blocked stacks/contexts,
both workers' mutex state and unchanged heap remain checked. No audio has run.
See [Bgm1 review](docs/bgm1-review.md).

`scripts/Build-BackgroundStartProbe.ps1 -IsoPath '<your ISO path>'` adds a
174-routine corpus. Background constructs its real root, eight-slot queue pool
and mutex, then stops before untranslated processing at 0x08931CD8. Six new
allocations add 288 used bytes; nine blocked stacks/deadlines remain checked.
See [Background startup review](docs/background-start-review.md).

`scripts/Build-BackgroundIdleProbe.ps1 -IsoPath '<your ISO path>'` adds a
178-routine corpus. Background's real empty-queue path releases its mutex and
requests sleep, then stops at the unsupported last-runnable-thread scheduler
case. Background has not slept; nine earlier blocked contexts/deadlines remain
checked, and time has not advanced. See [Background idle review](docs/background-idle-review.md).

`scripts/Build-IdleResumeProbe.ps1 -IsoPath '<your ISO path>'` uses the same
178-routine corpus and tests opt-in last-thread sleep. Background now sleeps;
the earliest existing SoundMain delay expires at 210 us, and its recompiled
continuation reaches untranslated state-two routine 0x0892C46C. Nine blocked
contexts, unchanged heap and later media/vblank events remain checked. See
[Idle resume review](docs/idle-resume-review.md).

`scripts/Build-SoundState2Probe.ps1 -IsoPath '<your ISO path>'` adds a 180-routine
corpus. SoundMain's real state-two code checks three still-pending device
requests, retains state two and requests another delay. Execution stops at
unsupported last-runnable timed-wait scheduling; no request is marked complete
and no second delay commits. See [Sound state-two review](docs/sound-state2-review.md).

`scripts/Build-IdleDelayProbe.ps1 -IsoPath '<your ISO path>'` uses the same
180-routine corpus and tests last-runnable timed waits. Actual SoundMain code
resumes eighteen more times through state-two polling, reaching time 3990 us.
The next delay at 4200 is held because the unhandled UMD event at 4000 comes
first. No request or media completion is fabricated. See [Idle delay review](docs/idle-delay-review.md).

`scripts/Build-UmdEventProbe.ps1 -IsoPath '<your ISO path>'` uses the same
180-routine corpus. Real read-only ISO lookup/metadata reads back the UMD event
at 4000 us; Disc wakes and executes its continuation, stopping at the missing
sceUmdReplaceProhibit import. Its queued callback remains pending. Guest file
IO and the title screen are still unavailable. See [UMD event review](docs/umd-event-review.md).

`scripts/Build-UmdProhibitProbe.ps1 -IsoPath '<your ISO path>'` adds a 182-routine
corpus and tested replacement-prohibition policy. The actual readiness getter
still returns false; Disc proceeds through its real object initializer and
allocates 272 bytes, stopping before untranslated constructor 0x088FBCDC.
The object is not published or usable yet. See [UMD prohibition review](docs/umd-prohibit-review.md).

`scripts/Build-DiscCtorProbe.ps1 -IsoPath '<your ISO path>'` adds a 183-routine
corpus. The actual Disc constructor initializes its prefix, mutex and first
record, then stops at untranslated aligned-buffer allocator 0x08930D4C with a
192 KiB request. No buffer or usable Disc object is supplied. See
[Disc constructor review](docs/disc-ctor-review.md).

`scripts/Build-DiscBufferProbe.ps1 -IsoPath '<your ISO path>'` adds a 184-routine
corpus. Recompiled game code allocates both 192 KiB Disc buffers, stores their
aligned pointers in two initialized records and links those records to the
still-unpublished object. It stops at untranslated helper 0x088FBBE8. No guest
file operation or title screen is available yet. See
[Disc buffer review](docs/disc-buffer-review.md).

`scripts/Build-DiscFinishProbe.ps1 -IsoPath '<your ISO path>'` adds a 185-routine
corpus. The real Disc constructor finishes, restores its caller's registers and
stack, and its initializer publishes the object pointer. Both buffers and the
final fields remain checked. Execution stops at untranslated object-existence
check 0x088FC08C; file operations and the title screen remain unavailable. See
[Disc completion review](docs/disc-finish-review.md).

`scripts/Build-DiscProcessProbe.ps1 -IsoPath '<your ISO path>'` adds a 188-routine
corpus. Disc executes its existence check, accessor and virtual processing
routine's empty-state path, then reaches callback-enabled sleep. Execution
stops because delivery of the pending UMD callback from that wait remains
unimplemented. The callback is preserved; no sleep, asset read or title-screen
success is fabricated. See [Disc processing review](docs/disc-process-review.md).

`scripts/Build-UmdCallbackSleepProbe.ps1 -IsoPath '<your ISO path>'` adds a
189-routine corpus. The real UMD callback executes, updates the game's media
flags, and restores Disc's context. A bounded host continuation re-enters its
sleep service; Disc stays asleep while SoundMain polls through its real timers
to the first vblank at 16684 us. DevModule's context is selected before further
execution. General callback waits, guest asset IO and the
title screen remain incomplete. See [UMD callback sleep review](docs/umd-callback-sleep-review.md).

`scripts/Build-DevResumeProbe.ps1 -IsoPath '<your ISO path>'` adds a 190-routine
corpus and resumes DevModule's first pending request. The game's module-ID
mapper selects AVCODEC (0x300), then execution stops at the missing utility
module loader. The semaphore stays held and the requests stay pending. No
audio-module load is faked. See [DevModule resume review](docs/dev-resume-review.md)
and the [audio backend assessment](docs/audio-backend-assessment.md).

`scripts/Build-ModuleContractProbe.ps1 -IsoPath '<your ISO path>'` tests a
stateful utility-module contract and a memory-only ATRAC3+ decoder using a
private disc-menu sample from your ISO. Real nonzero PCM decoding passes.
The game host still refuses unavailable AVCODEC; no PSP module is reported
loaded before its backend contract is ready. See
[module and decoder review](docs/module-contract-review.md).

`scripts/Test-SasPcmMixer.ps1` tests the new stateful PCM mixing stage: 32
voices, explicit envelope gains, looping/pause, clipping, stereo input and raw
dry/effect planes. It rejects unsupported effects and bad buffers before
advancing voices. It does not register PSP SAS APIs or make a module available;
the game still stops at AVCODEC. See [SAS PCM review](docs/sas-pcm-review.md).
