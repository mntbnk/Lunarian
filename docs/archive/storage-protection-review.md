# Virtual card write protection and original storage release

The new service implements only devctl02425824 for `ms0:` and `fatms0:`. It
reports an explicitly configured virtual card switch:0 writable,1 protected.
The setting defaults to unset, preserving older diagnostic profiles' refusal.
The native `-StorageProtection` scenario sets it to writable at the previously
verified request boundary. This describes an emulated PSP card's physical
switch, not Windows folder permissions or verified save support. No host files
are written by this operation, and unsupported filesystem writes remain absent.

Checked input is null/zero, output is exactly four aligned bytes in backed main
RAM, device strings are checked including terminators, and overlapping device
name/output buffers are refused. An absent card is refused before publication.
FAT readiness does not change the card's switch. Wrong names/ranges/ABI and an
unset policy leave CPU/RAM/VRAM and service records untouched. Both switch
values, both device names, cached aliases, RAM end, FAT independence and13
atomic refusals pass standalone tests. The only successful CPU change is v0=0;
the only guest-memory change is the four-byte configured switch result.

Native checks compare full CPU/main-RAM/VRAM at query publication, original
sync-unlock entry, lightweight-mutex HLE entry and actual workarea release.
The original game reads the returned switch, sets its device protection field,
and calls its real unlock wrapper and method. The existing HLE validates the
workarea/owner and releases the lock; original code then decrements its object
lock count and restores the processor's saved registers. Complete predicted
CPU/RAM/VRAM also pass at next getter088F0CD8, RA088F0F20, SP09FDFA00.

Virtual time stays18684. SoundMain remains blocked on COModule4000, display109
waits until33367, and loader102 waits until41684. The neutral input record is
unread, and the GE list remains stalled. This is compiled native guest code
with host PSP services; no CPU interpreter/JIT fallback is used. No renderer,
asset or publication is added. The corpus remains254 AOT bodies/217 wrappers.

The pinned VCS host and linked primary references in
[the preceding review](main-storage-return-review.md) identify this command as
the card write-protection query. Its bounded implementation makes the virtual
policy explicit instead of adopting an unexplained constant result.

```powershell
./scripts/Test-WriteProtection.ps1
./scripts/Build-AvcodecLoadProbe.ps1 -StorageProtection -IsoPath '<own ISO path>'
```

Private initial native evidence: `local/reports/storage-protection-native-first.log`
and `storage-protection-exact-return.log`. These runs passed exit10. The full
script receipt is tracked in the investigation log when its run completes.

The full `-StorageProtection` build/prerequisites/native run passed, receipt
`local/reports/storage-protection-full.log`. Later profiles add the real loop
getter and idle-vblank handoff described in [the next review](idle-vblank-review.md).
