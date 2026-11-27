# Original resource-pool constructor and dimension calculations

`-GraphicsPoolDimensions` contains300 AOT bodies/217 import wrappers. Five more
original bodies were inspected and selected with their return delay slots:

| Routine | Address | Bytes |
| --- | --- | --- |
| Graphics resource-pool constructor | 0890EA74 | 0x1BC |
| Width getter | 0890DAAC | 0xC |
| Dimension rounding helper | 0890DAB8 | 0x80 |
| Height getter | 0890DB38 | 0xC |
| Integer population count | 088F8D5C | 0x74 |

The actual constructor gets pool08AC9A28, label08A6B794 and default-address flag0.
Original code selects reserved VRAM04154000 from graphics-object+34, initializes
its fields, clears a64-byte static descriptor at08AF39E0 using the existing AOT
byte-fill function, and copies the real label with the existing original string
copy. The checker reads label bytes from its private prediction image and keeps
their contents out of Git. It requires that the actual label fit the32-byte field.
Both descriptor dimensions are set to256. No allocation is made in this path.

Original width/height getters each return256. The original rounding helper calls
the newly recompiled population count and executes its real shift/test loop;
the observed one-set-bit inputs return256. Native floating-point operations
produce exact reciprocal scales1/256, bits3B800000, in both fields. The checker
also predicts the256.0 intermediate and every other FPU/VFPU/control register.
This verifies the actual default256 case, not all rounding inputs or other formats.

Original stores create ten command-template words in main RAM at pool+50:
C2000000,C3000000,CB000000,A8040100,A0154000,B8000808,CB000000,C6000101,
C7000101,0B000000. These are retained game-side templates, not submitted GE
commands. No GPU register, live list or VRAM pixel changes. The actual constructor
restores all saved registers and returns at0890EF44. Its caller then prepares
allocator/free hook addresses0890D75C/0890D824 and reaches missing setter
08A100E8/RA0890EF60. Registration and callback execution have not occurred here.
Inspection of those targets confirms original manager allocation/free wrappers;
the SDK setter's signed immediate defaults refer to089FF4E0/089FF504.

The new checker composes with the prior full arena/global/resource predictions.
At the observed globals entry, shared-helper observation is handed to the active
stage. This prevents the new64-byte clear from being mistaken for the earlier
65536-byte record clear without weakening either check. Exact entry CPU/RAM is
checked at the constructor, clear, copy, both getters, both rounding calls, both
population-count calls and constructor return. Complete final CPU/main RAM/VRAM
must match the independent source-derived prediction, including the caller's
hook arguments. The earlier arena heap, allocation flags, every saved thread
context and timer counter remain checked. Input50868, loader66684, ready Main100,
latched framebuffer04088000, GPU state and SoundMain contention are preserved.

Fast296-body `local/reports/graphics-pool-first.log` passed its first checked run
at the dimension-helper boundary. The initial300-body checker compilation failed
because a local const dimensions word shadowed the new bool member. Renaming
the local word fixed that C++ naming error; no game instructions or prediction
values changed. Recorded compiler-output notes are private in
`graphics-pool-dimensions-compile-first-notes.txt`; the corrected compilation and
`graphics-pool-dimensions-corrected.log` native run passed. No native-state
mismatch was hidden or patched.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsPoolDimensions -IsoPath
<your-ISO-path>`. The earlier `-GraphicsPool` boundary remains available.
The full latest profile passes every prerequisite suite, fresh300-body/217-wrapper
generation/compilation and actual native diagnostic exit10:
`local/reports/graphics-pool-dimensions-full.log`. This identifies the verified
missing-code boundary, not a playable game or rendered image.
Existing PSP service/hardware state and diagnostic zero-charge execution timing
remain host models. CPU instructions stay AOT; no interpreter, JIT, new HLE,
rendering or presentation was added. The larger resource/global initializers
remain unfinished at the next real missing routine.

Next recompile/test original08A100E8 and the following hook/configuration helpers.
Their pointer stores must not be confused with invoking their targets. The
inspected wrappers08A10248/08A10284 also call08A10170 and08A101F0; preserve their
real dependencies, allocator state and current scheduling deadlines when advancing.
