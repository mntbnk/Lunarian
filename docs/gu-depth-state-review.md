# Native depth buffer and graphics state setup

`-GuDepthBuffer` recompiles original depth-buffer writer08A0F5EC,84bytes
including its return delay slot. The actual caller supplies base00110000 and
stride512. It emits9F000200/9E110000, advances the current command pointer
48AFE37C to48AFE384, and replaces automatic depth address00088000 with00110000.
Full predicted CPU/main-RAM/VRAM match at native entry and the next original
state-disable call. The profile has256 AOT routines/217 import wrappers.
Complete build/prerequisites/native run pass in the ignored receipt
`local/reports/gu-depth-buffer-first.log`.

`-GuDisableState` adds original disable08A0F698 (92bytes) and its command
dispatcher08A0F9D8 (524bytes), including all return delay slots. The call requests
state6. Its actual game jump-table entry08AB549C contains08A0FAE4, selecting the
original case that emits20000000. Native code advances the list to48AFE388 and
clears bit00000040 of the actual GU flags. Original stack stores/restores,
dispatcher entry and complete final CPU/RAM/VRAM match. The next actual caller
requests depth-range0710/0778 at08A0F7E4. Private native receipt
`local/reports/gu-disable-state-first.log` passes258 bodies/217 wrappers.

This verifies the observed state6 route. The other state indices in the
generated dispatcher have not been independently verified. The framework
registers native entries throughout each supplied body, so the table's computed
target resumes statically compiled code. No CPU decoder, interpreter, JIT or
substitute state implementation was introduced. Generated sources and decoded
game data stay under ignored `local/`; the preexisting external framework patch
is untouched.

`-GuScreenOffset` adds original screen-offset writer08A0F7E4,60bytes. Actual caller
values0710/0778 yield4C007100/4D007780 and list pointer48AFE390. Full native
entry and final CPU/RAM/VRAM comparisons pass at state-enable helper08A0F640,
requested state2, RA0891E83C. The complete reproducible build, all prerequisite
suites and native checkpoint pass259 bodies/217 wrappers in
`local/reports/gu-depth-range-full.log`. The new list now contains20 words;
its command counter is not a rendered-frame or executed-GPU-command counter.

Naming correction: the preceding historical profile was called `-GuDepthRange`.
That switch remains an alias, but4C/4D are screen offsets; actual near/far range
is08A0F7B8/08A0FBE4. No checked instruction, command byte or memory effect changed.
See the [completed initializer review](gu-defaults-completion-review.md) for
primary semantic references and the later native sequence.

Next original enable08A0F640 is88bytes. Its state2 table entry08AB548C contains
08A0FA28, a different dispatcher branch from tested state6. The enable branch
reads the actual context coordinates/extent fields and emits multiple words.
Next work must predict those actual values and native frame/caller effects,
not replace them with zeroes or assume state6 proves every dispatcher branch.

These are command emission checks. The list remains stalled before its first
command, and the GPU register/list records and all VRAM remain unchanged.
No frame is rendered, and no framebuffer is published. Virtual time remains
33367, display109 runs while Main100 stays ready, SoundMain waits on4000,
loader102 waits until41684, and the input sample remains unread. Earlier native
profiles remain available without the new bodies.

```powershell
./scripts/Build-AvcodecLoadProbe.ps1 -GuDepthBuffer -IsoPath '<own ISO path>'
./scripts/Build-AvcodecLoadProbe.ps1 -GuDisableState -IsoPath '<own ISO path>'
./scripts/Build-AvcodecLoadProbe.ps1 -GuScreenOffset -IsoPath '<own ISO path>'
```

Exit10 means the profile's exact diagnostic boundary passed. It does not mean
playable-game compatibility. PSP hardware/services still need host support;
the guest routines above execute compiled native code.
