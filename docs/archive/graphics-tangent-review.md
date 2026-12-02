# Original tangent and perspective matrix

The `-GraphicsTangent` profile selects316 AOT bodies/217 import wrappers. It adds
original tangent wrapper08A08B28 (0x94 bytes) and core08A0BA24 (0x260), including
their delay slots. The actual input is binary32 bits3EB2B8C3: the20-degree half
field of view in radians. It takes the original small-range path with A0=1,
FPR13=0, and needs no argument reduction or reciprocal-tangent helper.

The original core evaluates its actual13-coefficient polynomial from08AB4EB4.
Its wrapper/core return normally. Original graphics code computes the symmetric
frustum bounds using near6.5, far4000, the stored scale1 and aspect480/272, then
constructs its perspective matrix at object+D0 and combines it with the view.
The combined matrix is stored in the original caller's stack scratch area.

The current natural boundary is original08A17FF8: A0=stack+32, A1=object+1F0,
RA0891BC24. That body is not selected. Its privately inspected prefix copies
a non-null64-byte matrix into static storage, then follows another original
helper path. Its execution and the constructor return remain unverified.
Global08AC9CB4 is still null; the object is not prematurely published.

`GraphicsTangentChecks` is composed with the preceding angle checks. Before
execution it independently predicts both tangent entries, saved frames,
polynomial intermediate registers, scalar frustum calculations, overlapping
vector/scalar lanes, perspective matrix and combined view. The polynomial
prediction preserves each binary32 rounding step and reads coefficients from
the preceding independent RAM image. It does not call host tan or read native
output as an expectation. The perspective/view prediction uses ordinary matrix
multiplication. Full final CPU/FPU/VFPU/control/RAM/VRAM must match.

Previous heap partition/used+640/free-656/block+1, mutex ownership, saved-thread
contexts, time50050, ready Main100, input50868, loader66684, current framebuffer
04088000 and GPU state checks remain required. No drawing, framebuffer
presentation or new PSP service implementation was added.

## Framework gap and fix

The first316-body run passed its complete predicted state at an explicit
unsupported-instruction boundary: D0428080 at0891BB88. Both that quad instruction
and the next pair instructionD0420181 are VBFY1. They previously decoded as the
generic unsupported `vfpu4`; continuing required an actual lowering fix.

The framework patch now decodes pair/quad VBFY1 and emits a fixed-argument C++
semantic helper. The helper snapshots inputs before writing overlapping
destinations, applies forced odd-lane S negation and neighboring-lane T swizzle
while retaining other prefix controls, applies destination masks/saturation,
and consumes prefixes. Reference semantics were inspected in the
[primary PPSSPP VFPU implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/MIPS/InterpreterVFPU.cpp)
(`Int_Vbfy`). No interpreter code is integrated. Scalar/triple VBFY1 and VBFY2
remain explicitly unsupported at decode/lowering; none silently become no-ops.

Framework regression cases cover pair/quad decode and unsupported forms,
in-place and transposed overlapping views, preserved pair tail lanes, S swizzle
and forced negation, retained T negation/constants, destination masking and
saturation, prefix/CC state, and signed zero. All framework tests and the
existing stripped-PRX metadata regression pass. The rebuilt generator emits
native operations for both original instruction words.

The durable change is in `patches/framework-fixes.patch`, against the same
framework pin f6e7d415c7f447b934cc3865a31eb725f353d659. Its pre-existing elf32.cpp
fix is byte-for-byte unchanged. The strict Build-Framework patch comparison,
complete build/tests, and reverse-apply check pass. No external checkout commit
or publication was made.

## Separate tests and reproduction

`scripts/Test-TangentProjection.ps1` verifies the local ELF hash, regenerates
the two tangent bodies plus the actual two-instruction butterfly fragment and
builds an isolated native fixture. Eighteen signed inputs in the small range,
including both zeros and the actual game input, return within two float ULP of
a double-precision host tangent oracle. The oracle is test-only. Exact saved
frames, natural returns, preserved callee registers/controls/RAM/VRAM/VFPU also
pass. The original quad/pair fragment separately passes full CPU/RAM/VRAM
comparison, stopping naturally at its next unselected instruction.

This establishes the observed tangent/perspective path and listed finite
prefix cases. It is not hardware-bit-exact certification for arbitrary NaNs,
subnormals, all prefixes or large-angle reduction. Host floating-point and
existing PSP service/hardware/timing models remain. All selected game code is
AOT with native semantic helpers, with no CPU interpreter/JIT fallback and no
host tangent substitution in the game.

Receipts remain ignored: `local/reports/graphics-tangent-first.log` records the
checked pre-fix instruction gap; `framework-butterfly-build.log` records the
framework tests; `tangent-projection-tests-first.log` records the isolated
tests; `graphics-butterfly-first.log` records the first passing full-state
native continuation through projection setup. No compiler/state-test failure
occurred in these runs.

Reproduce by applying the reviewed framework patch to the pinned checkout and
running `scripts/Build-Framework.ps1`, then
`scripts/Build-AvcodecLoadProbe.ps1 -GraphicsTangent -IsoPath <your-ISO-path>`.
The latter includes earlier suites,24 angle cases, the tangent/butterfly tests,
fresh316-body generation/compilation and the real native continuation. Its
receipt is `local/reports/graphics-tangent-full.log`: all prerequisite suites,
24 angle cases,18 tangent inputs, the AOT butterfly fixture, fresh316-body/
217-wrapper generation and compilation, and actual native continuation pass.
Expected exit10 denotes
the checked next missing routine, not gameplay. Generated code/assets stay
under ignored `local/`. Next inspect/recompile08A17FF8 and its actual callees.
