# Dump-backed medium query — 2026-11-14

`scripts/Build-MediaProbe.ps1 -IsoPath '<your ISO path>'` rebuilds/runs the
preceding Disc/startup chain, then builds a native Windows media experiment with
the same 153 AOT game routines. The path is passed through a temporary process
environment value, restored afterward; it is not embedded in source or Git.
No game assets, extracted files or generated game code are committed.

The new LockedIso opens the actual image using GENERIC_READ and FILE_SHARE_READ,
keeps that handle open throughout the medium experiment and never requests
write/delete access. A one-megabyte buffer streams the entire image through
Windows CNG SHA-256 using that same handle. This avoids the pinned framework's
whole-file-in-memory hashing helper for the 880771072-byte dump. The native
probe requires that exact size and the previously reviewed full SHA-256
87280dda6ea5901babc6025d208254117d03d4f69f1ccfd847531f1fde8f0e3f.

Primary-volume checks additionally require the reviewed raw-ISO profile:
2048-byte sectors, a version-1 CD001 primary descriptor at sector 16, matching
both-endian volume length/block-size/root fields, a directory root record and
an in-bounds root extent. This is a small validation subset, not a complete
ISO9660 parser or guest filesystem. The actual dump reports 430064 blocks and
a 2048-byte root at block 22. Identity comes from the pinned whole-image hash;
the descriptor checks alone cannot identify this game.

Reference review:

- [Windows CreateFileW](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew):
  read-only sharing and handle lifetime deny ordinary conflicting writes and
  delete/rename access while allowing other readers.
- [Windows BCryptCreateHash](https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptcreatehash):
  streaming hash state with managed object memory, released by RAII.
- [ECMA-119, fifth edition](https://ecma-international.org/wp-content/uploads/ECMA-119_5th_edition_december_2024.pdf),
  primary-volume table/record fields: checked descriptor layout and endian pairs.
- [PPSSPP sceUmdCheckMedium](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceUmd.cpp):
  presence query distinguishes inserted from absent; it does not activate media.

No implementation source was copied/linked. Windows CNG is linked only in the
separate media binary/tests using the existing toolchain's bcrypt import library.
The preceding non-media binaries retain their dependency/build setup.

The new service returns 1 from a validated, held image; a null backend explicitly
models an empty drive only in unit tests. Failed configuration, open, size,
identity or volume validation stops execution instead of returning false or
pretending a disc is inserted. Native medium queries recheck the held file size;
I/O failures stop without inventing a result. No hot swap or media ejection is
implemented. A bounded query counter stops before result mutation at capacity.

The --umd-medium execution mode first verifies the earlier exact missing-medium
checkpoint, then opens/verifies the real dump and re-enters the actual import
wrapper. The query returns 1. The game takes its real inserted-disc branch and
requests sceUmdActivate(1, "disc0:"). That service remains unbound:
PC 0x08A2F528, RA 0x08902258, SP 0x09FCB6A0, current UID 0x103.
The complete CPU is checked against those actual return/branch/argument effects.
No synthetic readiness, activation success or drive status is supplied.

Checks preserve the four paused full stacks/contexts, ready queue, seven switches,
four waits, zero virtual time/expiry, callback state, zero Main readiness and
101-block/57872-byte startup heap. The UMD registry object now has the harness
lifetime so its bound callback handler remains valid across this additional step.

Media tests use an ignored synthetic volume-header fixture, independent SHA-256
comparison and actual Windows sharing checks. They cover writer/delete refusal,
other-reader access, released handles after validation failure, missing input,
wrong hash/size, invalid descriptor/endian/root extent, backed/explicit-empty
query results, full CPU/NaN/memory preservation and query-capacity refusal.
Activation remains genuinely unbound in those tests and in native execution.

The host has read the ISO for identity/descriptor verification. Recompiled game
code has not read asset files or mounted disc0:. PSP UMD activation/timing,
notifications, drive waits and filesystem APIs still need implementation. There
is no display output, audio, title screen, gameplay, saves or interpreter/JIT
fallback. Next: model the actual activation and its notification/timing contract,
then supply dump-backed filesystem operations as the game requests them.
