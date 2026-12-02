# Original graphics defaults initializer completion

The `-GuTextureDefaults` native profile completes the original buffer/defaults
initializer at0891E7E4 through its real return to0891EA5C. It stops at the next
uncompiled original list-finish wrapper08A0F3F8, RA0891EA64. The corpus now has
276 AOT routines and217 import wrappers. Seventeen original bodies were added
after the preceding screen-offset checkpoint; no HLE result substitutes for
their code.

The checked sequence includes state2 enable using retained clipping coordinates,
viewport floating-point scale/center, near/far depth range, state4 disable,
scissor and state8 enable, blend settings, depth comparison and state1 enable,
shade mode, texture LOD bias/slope, two original context-field stores, texture
filter, front-face order and state5 enable. Each observed state uses the actual
game jump table. No other indices are claimed verified merely because the
dispatcher compiles.

The larger checker compares complete CPU (including raw FPR/VFPU bits), all
main RAM and all VRAM at26 original native entry boundaries and the final
return. It predicts original frame stores/restores, command encoding, context
fields and caller arguments. An ordered word-write journal reconstructs the
full expected RAM at every boundary. This replaces26 large RAM snapshots;
comparisons still cover every byte, and the reconstructed final image must
equal the separately maintained final prediction.

The actual near65535/far0 body computes floating midpoint32767.5 using its
retained depth offset. Current SDK source uses a different midpoint calculation;
we follow this binary's instructions. Viewport480x272 centered at2048/2048 emits
four verified float24 words. Texture bias-8 multiplied by16 reaches the original
clamp boundary-128; the original truncation/clamp path and raw FPR bits pass.
The subsequent slope uses the caller's exact1.6f bits3FCCCCCD. Both context-field
setters execute their original zero stores; their names remain field-based
until their older SDK layout has been identified.

The list now contains49 command words, current pointer48AFE404. The original
initializer has returned, but the GE list remains stalled before its first
command. GPU register/list records and VRAM remain unchanged. No rendering,
framebuffer presentation or GPU stall release is claimed. Virtual time is33367,
display109 runs, Main100 is ready, SoundMain waits on4000, loader102 waits
until41684, and the input sample is unread. PSP services remain host models;
all guest bodies here are statically compiled native code with no CPU
interpreter/JIT fallback.

Two naming corrections preserve the underlying verified effects:

- 08A0F7E4 emits screen offset4C/4D. The historical `-GuDepthRange` switch stays
  as an alias; use `-GuScreenOffset` for that earlier checkpoint. Actual near/far
  depth range is08A0F7B8/08A0FBE4.
- 08A0F848/08A0FE3C emits shade mode50. Front-face order is the later
  08A0F820/08A0FC8C path emitting9B. New CSV/debug labels use the corrected names.

Primary semantic references:
[PSPSDK screen offset](https://github.com/pspdev/pspsdk/blob/master/src/gu/sceGuOffset.c),
[near/far range](https://github.com/pspdev/pspsdk/blob/master/src/gu/sceGuDepthRange.c),
[shade model](https://github.com/pspdev/pspsdk/blob/master/src/gu/sceGuShadeModel.c),
[front face](https://github.com/pspdev/pspsdk/blob/master/src/gu/sceGuFrontFace.c).
These identify operations; their modern source is not a replacement for this
game's actual instructions or proof of hardware timing.

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -GuTextureDefaults -IsoPath '<own ISO path>'
```

Private checkpoint receipts under ignored `local/reports/` include
`gu-viewport-first.log`, `gu-near-far-first.log`, `gu-scissor-first.log`,
`gu-raster-first.log` and `gu-texture-first.log`. Each passed native exit10.
The final full-script receipt is recorded in the progress log.

Final complete `-GuTextureDefaults` build, all prerequisite suites and native
exit10 passed in `local/reports/gu-texture-defaults-full.log`. The native output
reports26 boundaries and pointer48AFE404 from the fresh276-routine corpus.

One quick compile failed because its copied private CSV retained the provisional
shade helper name `gu_front_face`, colliding with the newly added real front
face body. Corrected those private debug names, regenerated and recompiled;
the native run passed. The canonical script already had the corrected names
and rejects duplicate names/addresses before generating. No game instructions
or service result changed to resolve this compile error.

Next: inspect and recompile original finish08A0F3F8 and body08A0ED04, follow the
actual context-mode table, predict FINISH/END emission and inspect the real GE
service request. Do not unstall or retire a GPU list with a placeholder success.
The inspected mode table starts at08AB545C; mode0 targets08A0ED64. That branch
emits FINISH/END and calls original helper08A10028 (88bytes). A mode0/context
branch in that helper can call import08A2F690, sceGe_user NIDE0D68148, with list
ID and current pointer. This continuation has only been inspected; the helper,
mode branch and service state all need native verification
before any stall update is implemented. The decoded source stays in ignored
`local/reports/next-gu-finish-*.txt`.
