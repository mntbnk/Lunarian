# Native storage path building and first metadata query — 2026-11-16

`scripts/Build-AvcodecLoadProbe.ps1 -StorageScan -IsoPath '<your ISO path>'`
now regenerates200 game routines/217 wrappers and executes the first metadata
request from the real initialized game state. Private outputs use
local/storage-scan-native. The script verifies known input hashes, runs utility,
capacity and callback tests, builds and checks the exact native stop.
The197-routine capacity-only profile remains available in its separate folder.

## Bodies inspected and added

| Body | Start | Complete size |
| --- | --- | --- |
| Device file scan | 0x088FE844 | 0x348 |
| Storage path builder | 0x08902310 | 0x8C |
| Original string copy | 0x089FFEA8 | 0x44 |

Each size includes the final return delay slot, followed by a separate function.
Original string_append0x089FFE18/0x5C is already in the canonical190-unit corpus;
it is reused. No generated body, game return value or branch is replaced by a
host implementation. The scan includes later async file/read/validation paths
whose services remain unimplemented; successful translation does not supply
those services. Unknown imports/functions still stop explicitly.

The actual scan clears device bytes0x109/0x10A and its16-byte signature area,
creates its stack frame and asks the original path builder for category4.
The builder copies its native prefix and appends the initialized game-specific
component, separator and first filename. The resulting native path is:

`ms0:/PSP/SAVEDATA/ULUS10560Install/PARAM.SFO`

This is an installation-metadata query, not evidence of saving or file reading.
The path was produced by recompiled game/string code. Observers independently
derive the expected string from the game's actual table/global/filename sources
and bound it to the reviewed256-byte stack buffer; they do not write the guest
path or alter its inputs.

The call reaches the actual sceIoGetstat wrapper with a0 pointing to that stack
path and a1 pointing to stack+0x108. No Getstat handler exists yet, so execution
stops with its metadata buffer untouched. Exact checkpoint: UID0x100,
PC0x08A2F990, RA0x088FE8D4, SP0x09FDF810.

## Checks and review

Read-only dispatch/chained-call observers validate complete CPU/RAM at scan
entry and count the native builder. The independently predicted final image
covers every register bit and all main RAM: device flag/signature clears,
scan/builder stack saves, local bytes/pointers and the final path including NUL.
Everything else, including the metadata output buffer, remains unchanged.

The actual host-backed capacity publication is still verified before this
continuation. The device mutex remains held and all saved thread contexts
remain unchanged. Virtual time16684, SoundMain due16800 and DevModule parked41684
are retained. No instruction-time accounting or timer shortcut added.

The first build failed because the manifest mistakenly added string_append a
second time. Removed that duplicate; added pre-generation checks rejecting
duplicate names and numerically identical addresses. The successful corpus
contains200 unique units. No game execution failure occurred in the corrected
run; exact path/CPU/RAM checks passed on its first native execution.

Evidence: local/reports/storage-scan-first.log contains the duplicate-definition
build failure; storage-scan-second.log records the corrected native success;
storage-scan-final.log records the final rebuild and checks. The earlier
capacity-only build is separately rebuilt and checked:
storage-scan-capacity-regression.log. Utility/capacity/callback regressions pass.
Full unchanged audio chain not rerun; no framework patch or dependency changed.

Next: map the actual ms0: path under the local storage root and implement truthful
file metadata/error results. A missing installation file must follow the game's
real missing-file branch, based on the host filesystem. Existing paths need the
correct guest metadata layout; do not supply unconditional absence or invent
installation contents. Later asynchronous IO, scan completion and saves remain
separate work.

PSP memory, strings' virtual addresses, device/kernel/timer behavior remain
modeled. Game CPU execution stays AOT with no interpreter/JIT fallback. No host
metadata lookup, file read/write or save implementation added this step. Game
inputs/generated code/logs/binaries and local storage remain ignored. Nothing
published.
