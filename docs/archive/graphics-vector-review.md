# Original graphics vectors and viewing angle

The `-GraphicsVectorSetup` profile selects311 AOT bodies/217 import wrappers.
It adds two original bodies, including their final delay slots:

| Routine | Address | Bytes |
| --- | --- | --- |
| Vector/view/projection setup | 0891B744 | 0x4FC |
| Viewing-angle helper | 0891B654 | 0xF0 |

Only the prefix of the larger routine executes so far. It receives the original
640-byte object and maskFFFFFFFF from the defaults constructor. Its actual eye
is (0,0,-10), target (0,0,0), and up (0,1,0). Original vector subtraction and
normalization store (0,0,1,0) at object+70. The code constructs its view basis,
homogeneous translation and a second basis using the pre-existing vector at
08AF9540. No diagnostic writes guest state to supply these inputs.

`scripts/graphics-vector-checks.hpp` predicts these calculations independently
before execution. It uses explicit physical lane assignments and finite-vector
arithmetic, never the generated code's VFPU execution helpers. The view columns
at object+90 are (-1,0,0,0), (0,1,0,0), (0,0,-1,0), (0,0,-10,1).
The second basis at object+110 is predicted from the preceding independent RAM
image, not read back as its expectation. Every touched stack word, scalar/FPU
register, VFPU lane, prefix and condition register is included. Signed zeros
from eye negation and overwritten overlapping scalar/vector lanes are retained.

Original0891B654 then scales the direction by ten, removes its Y component and
checks squared horizontal length100 against1. That takes the original call to
08A08BBC with FPR12=10 and FPR13=0, RA0891B6C0. Source inspection identifies
an atan2-style library wrapper calling08A0966C, with sign/quadrant/zero handling
in that core. Neither library body is selected yet: the native checkpoint stops
at08A08BBC, without returning an invented angle. Projection setup and the
constructor's eventual return remain unexecuted. Global08AC9CB4 remains null.

The observer checks full CPU/RAM at both new routine entries and full CPU/RAM/
VRAM at the missing-library boundary. Previous allocator ownership, complete
heap partition and used+640/free-656/block+1 accounting remain required. Every
saved thread context, ready Main100, virtual time50050, loader deadline66684,
input deadline50868, current framebuffer04088000 and prior GPU state remains
checked. There are no new service bindings, pixels or host presentation.

Generated vector/matrix statements use fixed native operations and semantic
helpers over a modeled PSP register file. Selected game instructions remain AOT;
there is no instruction-stream interpreter or JIT fallback. Existing host PSP
memory, synchronization, display/GPU state and timing models are still present.
The [primary PPSSPP VFPU implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/MIPS/InterpreterVFPU.cpp)
was consulted for source-prefix consumption and vector arithmetic context;
its interpreter is not integrated into this project.

These checks establish the observed default finite-vector path only. Framework
reciprocal square roots currently use host floating-point operations. Passing
this path does not establish hardware-bit-exact reciprocal-square-root results
for arbitrary vectors, NaNs, denormals, every prefix, or other matrix inputs.
No framework arithmetic change was needed or made in this batch.

The310-body first native run passes in
`local/reports/graphics-vector-setup-first.log`; after adding the angle helper,
the311-body first native run also passes in `graphics-view-angle-first.log`.
Both reach their natural missing-code boundaries with expected diagnostic
exit10, without a compile or state-check failure.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsVectorSetup
-IsoPath <your-ISO-path>`. The full profile regenerates the corpus, rebuilds it,
runs prerequisite suites and executes the real native continuation. Its receipt
is `local/reports/graphics-vector-setup-full.log`: all prerequisite suites,
fresh311-body/217-wrapper generation and compilation, and actual native
continuation pass with expected diagnostic exit10. Generated game code, the
private disassemblies and all receipts remain ignored under `local/`.

Next inspect/recompile08A08BBC and its actual required math-library path. Do
not substitute host atan2 or precompute its return in the guest to bypass it.
