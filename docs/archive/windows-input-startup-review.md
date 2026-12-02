# Windows keyboard source and native startup read — 2026-11-22

## Reproduce

`scripts/Build-KeyboardInputProbe.ps1` runs the pure keyboard-state tests and
builds local/keyboard-input-probe/keyboard-input-probe.exe. Run that executable
to open the keyboard diagnostic; closing its window ends it. The default log
is keyboard-live.log beside the executable, under ignored local/. No game is
attached to this diagnostic. The window also times out after ten minutes.

Native profiles use `scripts/Build-AvcodecLoadProbe.ps1` with your own IsoPath:

- ControllerRead:211 routines, consumes the virtual startup record and stops at
  untranslated0x0880CC74.
- ControllerOptional:213 routines, executes two original object predicates and
  reaches0x08928AA0 in the observed state.
- ControllerRoute:215 routines, follows another predicate to0x08928ABC.

Each stronger switch implies its prerequisites. Output folders remain separate
and ignored;217 import wrappers and pinned input hashes remain checked. The
scripts accept the intentional native diagnostic exit10. The keyboard build
is a prerequisite, but these native profiles do not open its window or consume
its live/synthetic key events.

## Real Windows event source

Inspected Microsoft's [keyboard message model](https://learn.microsoft.com/en-us/windows/win32/inputdev/keyboard-input),
[focus-loss message](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-killfocus)
and [GetFocus scope](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getfocus).
WindowsKeyboardInput creates its own window and processes mapped key-down/up
messages on its owning thread. Public snapshots additionally require the real
foreground window and thread focus to match. Background or closed input returns
unavailable, not an invented successful neutral sample. Focus transitions reset
held state; keys held across a transition require a new key-down event. System
key-up also releases mapped state. Unknown keys are discarded, not logged.

Initial fixed bindings: arrows=D-pad, Z/X/A/S=Cross/Circle/Square/Triangle,
Q/E=L/R, Enter=Start, Backspace=Select, I/J/K/L=analog up/left/down/right.
Opposing analog keys center that axis. No global keyboard hook, global hotkey,
device driver or OS setting is installed. The existing compiler's Win32 headers,
User32 and GDI32 suffice; no dependency was downloaded.

Pure tests pass all mappings, chords, repeats/releases, analog extremes/opposites,
unknown keys, focus reset and close refusal. Automated UI acceptance exercised
the actual Windows message path in the focused standalone window: Cross produced
0x4000, Right+Cross0x4020, and J+K produced axes0/255. Release returned the displayed
level to neutral; closure produced unavailable and the window disappeared.
Evidence: local/keyboard-input-probe/keyboard-live.log. These injected test keys
were confined to the standalone diagnostic and never fed into the game.

The source currently models held levels; short taps between polling instants
can be missed. The separate last-key-down trace proves message receipt and is
diagnostic history, not a game sample. Live desktop-switch/held-key stress tests,
configurable bindings and physical gamepad support are not established.
The10ms diagnostic refresh loop is not the PSP virtual sampling clock. Its GDI
text window is not a PSP renderer.

First compilation exposed an ANSI resource macro passed to a wide cursor API;
used an explicit wide system resource and corrected a warning in the diagnostic
main. An initial hidden launch exposed no usable window; the GUI-subsystem
diagnostic was then launched normally and validated through Windows automation.
Logs: local/reports/keyboard-input-first.log and keyboard-input-final.log.

## Actual recompiled game continuation

The bounded native read profile installs only the available-buffer Read/Peek
service at the previously checked missing-read boundary. Its one neutral record
is explicit virtual-console initialization, not a captured/live keyboard sample.
Pinned [sceCtrl.cpp initialization](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/sceCtrl.cpp)
seeds released/centered history and one unread entry. No reference code copied
or linked. The record timestamp is0; byte8/9 are128; reserved bytes are zero by
project policy. The reference's HD-remaster right-stick extension differs from
that padding policy; it is not modeled here. The inspected game path consumes
buttons and the left analog bytes. Hardware parity remains unproved.

The guard verifies virtual time16684 precedes the first modeled live-sampling
deadline17502. Read returns the actual one available record for the game's
eight-record request. Post-import whole CPU/RAM checks verify precisely that
publication. Original0x0891DCFC then executes its button, analog and repeat
processing and restores its frame. Whole expected CPU/RAM checks include X's
negative-zero bits, Y's positive zero, the native valid-data byte, untouched
remaining sample space, FPR/VFPU state and saved thread contexts.

Added complete original predicates0x0880CC74/1C and0x08926828/1C, plus accessor
0x08926844/C and predicate0x08928AA0/1C. Sizes include return delay slots and stop
before separate functions. Three predicates execute on the observed route;
the accessor is compiled but its branch has not run yet. Read-only entry hooks
preserve the earlier native checkpoints inside the stronger profiles.

The first constructor-extension draft assumed optional objects were absent;
its precondition failed. Inspection showed system0, secondary0x08B14490, root0,
additional0x08B16C30. Followed those actual initialized-object branches without
changing guest fields or forcing a return. The supported switches were renamed
around that resulting scope. Failed draft evidence remains in
controller-finish-first.log, controller-finish-isolate.log and
controller-finish-predicates.log under local/reports.

The215-unit run now stops at0x08928ABC, RA0x0891E410, SP0x09FABE60, UID0x109.
Time remains16684; SoundMain16800, metadata17684 and DevModule41684 deadlines
are intact. The controller constructor has not published its global yet.
Successful logs: controller-startup-first.log, controller-optional-first.log,
controller-route-final.log and controller-startup-regression.log.
Seven controller suites, keyboard-state tests and existing utility/storage/
metadata/callback prerequisites pass. Full unchanged audio/scheduler suites were
not rerun for this increment; shared scheduler code was unchanged.

## Next work and boundaries

Inspect0x08928ABC and its manager updater before adding their complete bodies.
The real Windows source is tested, but live sample polling/window lifetime and
focus handling are not yet connected to the game's event loop. Subsequent empty
reads in these bounded profiles stop explicitly; they do not fabricate inputs.
Initialization mode, current sampling configuration and source ownership must
be unified before installing a sustained backend. Further wait cases should
be added when execution requires them. PSP memory/services/timing remain host
models. No interpreter/JIT fallback, framework patch, game assets in Git or
publication was added.
