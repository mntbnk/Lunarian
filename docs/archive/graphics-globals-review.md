# Original graphics globals and resource initializer

The `-GraphicsResourceInit` profile contains295 AOT bodies/217 import wrappers,
adding seven inspected original bodies after the arena checkpoint:

| Routine | Address | Bytes |
| --- | --- | --- |
| Global graphics initialization | 08907D5C | 0x2B0 |
| Previous graphics-resource cleanup | 08907C88 | 0xD4 |
| Graphics globals reset | 08907C40 | 0x48 |
| Graphics resource destruction | 0891C370 | 0x4C |
| Resource initialization | 0890EF04 | 0xBC |
| Resource-list clearing | 0890EED8 | 0x2C |
| Linked resource destruction | 0892F690 | 0x4C |

The actual startup path has no prior allocations at08AC9804/97FC/97F4 and no
resource at08AC9CB4. Original cleanup takes those null-pointer branches, then
executes the real globals reset and resource-destructor null path. It does not
manufacture successful frees or skip nonempty objects. The reset clears9800,
9808, three words at08AFE290 and the current97E4 value;97E0 is updated from the
current value only if its existing unsigned high-water value is smaller.
All helper frames and saved registers return normally.

Original resource initialization then calls its list-clearing helper. Actual
08AC9B08 is null, so the compiled destruction routine reaches its real empty-list
return. The original code clears that head, prepares address08AC9A28, label
08A6B794 and flag0, and reaches missing pool constructor0890EA74/RA0890EF44.
No node is freed or allocated on this tested path. The global/resource
initializers have begun; their later bodies have not completed.

The new checker composes with the existing arena model. It independently
predicts the earlier arena's full CPU/RAM at08907D5C before accepting the next
stage. Each new helper entry, all stack stores, resets, high-water choice and
the final missing-code boundary have complete CPU/main-RAM predictions. VRAM
must remain unchanged. The original call order and absence of new HLE imports
are asserted. The arena heap still has its complete partition,3 new blocks and
correct accounting; its published pointer is preserved. Every saved worker
context and timer counter is unchanged, with Main100 ready, loader66684 and
input50868 still pending, SoundMain's semaphore contended and the latched buffer
04088000 intact. GPU registers and list records are unchanged.

The first292-body native run failed the checker because its import counter also
counted the previous arena stage's imports. The original cleanup itself uses no
HLE on the actual null path. Restricting this counter to calls after the observed
08907D5C entry fixes its scope; no guest instruction, result or service was
modified. Failure receipt `local/reports/graphics-global-first.log` remains
private. The295-body fast run `graphics-resource-init-first.log` passes all
original entry/final CPU/RAM/VRAM checks, including the292-body intermediate
boundary. There is no artificial stop in the new checker.

Reproduce with `scripts/Build-AvcodecLoadProbe.ps1 -GraphicsResourceInit -IsoPath
<your-ISO-path>`. Earlier `-GraphicsGlobal` stops at0890EF04. All generated game
code, private disassemblies and run receipts remain ignored under `local/`.
The complete latest build passes all prerequisite suites, fresh295-body/217-wrapper
generation/compilation and actual native diagnostic exit10:
`local/reports/graphics-resource-init-full.log`. This is a checked missing-code
boundary, not a completed resource initializer or displayed game image.

This verifies the observed first-initialization cleanup path. Nonempty cleanup,
virtual destructor targets, resource replacement and completion of either larger
initializer remain unverified. No new host service, rendering, pixel output or
interpreter/JIT fallback was added. Existing PSP services, GPU state and
diagnostic timing remain host models.

Next inspect/recompile0890EA74. Its inspected body starts a graphics-resource
pool using the reserved graphics-object+34 address, clears a64-byte static
descriptor and copies a label, before later helper calls and format/scaling
calculations. That prefix is source inspection only; it has not executed in
this profile. Private receipt: `graphics-resource-pool-construct-inspection.txt`.
When extending the checker into that constructor, hand shared helper observation
to the active stage after08907D5C: the pool reuses byte-fill/manager routines, and
the earlier arena's observer currently still recognizes those addresses.
