# Virtual PSP preferences and native continuation — 2026-11-16

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -SystemPreferences -IsoPath
'<your ISO path>'`. This retains the 210-routine/217-wrapper corpus, uses a
separate ignored output folder and checks the previous missing-preference
checkpoint before binding the new services. Focused tests:
`scripts/Test-SystemPreferences.ps1`.

## Evidence and scope

Inspected PSPSDK's [impose declarations](https://pspdev.github.io/pspsdk/pspimpose_8h.html)
and [system-language constants](https://pspdev.github.io/pspsdk/psputility__sysparam_8h_source.html).
The impose header explicitly leaves parameter values unspecified. Pinned
PPSSPP [sceImpose.cpp](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceImpose.cpp)
supplies the NIDs and observed immediate read/write-state behavior; its
[sceUtility.h](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceUtility.h)
defines the button constants. No reference implementation was copied or linked.
This is reference-based modeling, not hardware validation.

SystemPreferencesServices owns configurable virtual-console state. Its explicit
project default is language1 (English), button1 (Cross). These values are project
policy, not a query of an actual PSP or Windows locale. Constructor arguments
select other profiles; there is no user settings screen yet. GetLanguageMode
(24FD7BCF) writes the retained values to two separate aligned RAM words and
returns zero. SetLanguageMode (36AA6E91) retains its supplied values and returns
zero. Languages0..11 and buttons0..1 are supported by the model; this does not
establish that the game supports every language.

Invalid, unaligned, overlapping (including RAM-alias overlap), VRAM and out-of-
range output buffers stop before writes. Unsupported setting values stop before
state changes. These are explicit unimplemented edge cases; no guessed PSP
error codes or success values are supplied. Valid cached/uncached RAM aliases
work. Both handlers keep their state alive after the service facade is destroyed.
No firmware persistence, overlays, host setting changes or input samples exist.

## Native result

The game's helper0x0891E2C0 actually reads the two settings, initializes object
fields58/5C/60, and echoes them to SetLanguageMode. Read-only post-import checks
verify the exact CPU and RAM after each call. Original code returns success to
update0x0891E348, sets byte64 and follows its unconditional branch to0x0891E390.
The first update therefore skips language callback0x0880CD00; the object global
is still zero. No host-side edits or branch bypasses supply this behavior.

The next real call stops at untranslated0x0891DCFC: RA0x0891E39C,
SP0x09FABE60, UID0x109. Whole predicted RAM and CPU (including floating-point
and VFPU state), saved thread contexts and the unpublished object are checked.
Virtual time stays16684; SoundMain16800, metadata17684 and DevModule41684
deadlines remain intact. No interpreter or JIT fallback was added. PSP memory,
scheduling and services still use the existing host models.

## Validation and next work

Service tests cover all supported initial profiles, changed-value round trips,
RAM aliases, atomic refusals, invalid initial profiles and captured-state lifetime.
Warning-enabled compilation and full CPU/RAM assertions pass. First native run
passes. A review moved the expected saved-register read before execution, then
the final source was rebuilt and checked again. Logs are under local/reports:
system-preferences-first.log, system-preferences-native-first.log and
system-preferences-native-final.log. Existing utility, capacity, metadata,
callback and controller-configuration checks also pass in this build. The
unchanged full audio suite was not rerun.

Next: inspect the complete0x0891DCFC input-update function and its actual poll
requirements before translating it. Configuration success does not establish
controller sampling or PC device support. No new dependencies, framework patch,
game files in Git or publication.
