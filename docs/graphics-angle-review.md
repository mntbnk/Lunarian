# Original angle-library return and projection inputs

The `-GraphicsAngleLibrary` profile selects314 AOT bodies/217 import wrappers.
It adds the original atan2 wrapper08A08BBC (0x164 bytes), core08A0966C (0x394)
and binary32 NaN classifier08A0C320 (0x20), including their delay slots. No
host atan2 or classifier replaces them.

The actual call has Y=10, X=positive zero. The core follows its sign/zero path
and returns its embedded binary32 pi/2 constant3FC90FDB without division or a
call to the general atan polynomial. The wrapper retains original library
mode1 from08AB4758, calls its real classifier for0 then10, receives0 twice,
restores its saved registers and returns the angle. The original viewing-angle
helper negates it, storesBFC90FDB at object+150, follows its in-range path and
returns to0891B8DC. No host code sets an angle in guest state.

The caller then initializes its original two static records, re-orthogonalizes
the existing diagonal view, multiplies its stored transform by that view and
writes the result to object+1B0. Its scale quad is copied to object+1E0. Its
40-degree field of view produces a20-degree tangent argument in radians,
binary32 bits3EB2B8C3, through the original ordered float multiplications.
The current natural boundary is08A08B28, RA0891BACC. Tangent, the remaining
projection matrix and the constructor's eventual return are not executed.
Global08AC9CB4 remains null and the640-byte object remains unpublished.

`GraphicsAngleChecks` composes with the earlier object observer. Its expectations
are constructed from the preceding independent CPU/RAM prediction before the
native run. Full CPU/RAM checks cover wrapper/core entry and both classifier
arguments in their actual order. Exact final CPU/FPU/VFPU/control state and
complete RAM/VRAM must match, including the wrapper/core saved frames and the
caller stores. The transform prediction uses ordinary matrix multiplication,
accounting for the instruction's transposed source register view. It does not
execute an opcode stream or call generated VFPU helpers to build expectations.

All earlier heap/ownership assertions remain: used+640, free-656, one additional
block, released manager mutex, unchanged prior arena/configuration state and no
premature publication. Existing saved-context, virtual time50050, ready Main100,
input50868, loader66684, latched framebuffer04088000 and GPU checks still apply.
No service binding, pixel drawing or presentation was added.

## Separate library checks

`scripts/Test-AngleLibrary.ps1` checks the local executable hash and generates
only these three original bodies under ignored `local/angle-library-tests`.
Its C++ fixture runs the actual generated core for14 signed-axis, signed-zero
and infinity-quadrant cases. It verifies exact embedded result constants,
stack/return/HI/LO/FCSR and callee-saved registers, exact stack-frame writes,
and preservation of other RAM, VRAM and VFPU state. In particular, original
pi-high40490FDA is retained rather than replaced with host atan2 rounding.
Ten classifier patterns cover positive/negative zero, finite values, a
subnormal, both infinities, signed quiet NaNs and a signaling NaN. Exact full
CPU/RAM/VRAM checks preserve NaN payload bits. All24 cases pass.

The fixture's sole host function is its explicit test-only return destination;
it stops after a natural guest return and replaces no library/game function.
The game probe still has no CPU interpreter or JIT fallback. PSP memory,
scheduling/services and hardware state remain host models, and generated VFPU
operations continue to use their native semantic helpers. Host floating-point
generality/hardware-bit-exactness limits from the previous review remain.
These tests do not establish the core's arbitrary finite-argument atan path:
its additional helpers are still unselected. Wrapper error paths are also
outside the observed native case.

## Failures and reproduction

The313-body core checkpoint passed first in
`local/reports/graphics-angle-core-first.log`. The first314-body extended run
failed its final CPU/RAM prediction (`graphics-angle-return-first.log`). A
diagnostic rerun (`graphics-angle-return-diagnostic.log`) exposed mistakes in
the independent model:42200000 means40 degrees, A2 had been reassigned to the
scale record, some constant stores precede the next MTC1, and VMMUL selects a
transposed source view. Original instructions and generated register selection
were inspected to correct those predictions. No guest arithmetic, data,
execution path or assertion strength was changed to force agreement.

The corrected full CPU/RAM/VRAM native checkpoint passes in
`graphics-angle-return-corrected.log`, and the standalone24 cases pass in
`angle-library-tests-first.log`. The first failing receipts remain private and
ignored alongside the passing ones. No compiler failure occurred.

Reproduce the library checks with `scripts/Test-AngleLibrary.ps1`; reproduce
the complete continuation with `scripts/Build-AvcodecLoadProbe.ps1
-GraphicsAngleLibrary -IsoPath <your-ISO-path>`. The latter runs all prerequisite
suites, the new library checks, fresh generation/compilation and the actual
native continuation. All prerequisite suites,24 library cases, fresh314-body/
217-wrapper generation and compilation, and the actual native continuation pass
in `local/reports/graphics-angle-library-full.log` with expected exit10.
Diagnostic exit10 means the checked next missing routine, not gameplay success.

Next:08A08B28's inspected tangent wrapper is0x94 bytes. The observed argument is
below pi/4, so its original path would call08A0BA24 directly with A0=1 and
FPR13=0, without argument reduction. Neither tangent body has been selected or
executed. Do not replace their return with host math to bypass the dependency.
