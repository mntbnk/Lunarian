# FFIV clock-request provenance — 2026-11-15

Follow-up: [indirect command dispatch](power-dispatch-review.md) proves a route
through the actual relocated table for command 0x80 in a controlled AOT probe.
Normal command/argument data and clock state remain unproven.

The executable imports three scePower services: callback registration 04B7766E,
SetClockFrequency630 469989AD and GetCpuClockFrequencyInt FDB5BFE9. The normal
runtime models callback registration only; this checkpoint adds no successful
clock getter/setter or assumed starting clock profile.

The [inspected reference, pinned 8a78c7b](https://github.com/hrydgard/ppsspp/blob/8a78c7ba9632f562e23b88b14b76848311a11c84/Core/HLE/scePower.cpp)
identifies the setter alias and integer CPU query. Its setter performs clock
validation/stepping and may wait for a transition; the requested bus value need
not directly describe the resulting bus clock. An immediate success storing
the requested tuple would not establish those semantics. No reference code
copied, and no hardware transition or timing capture was made here.

Hash-checked executable inspection finds this direct chain:

| Site | Target | Meaning |
| --- | --- | --- |
| 0880F848 | 088F0FC4 | Argument caller invokes clock wrapper |
| 088F0FD0 | 08A2F4E0 | Wrapper queries CPU MHz |
| 088F0FF0 | 08A2F4D8 | Wrapper submits clock tuple when CPU differs |

Caller 0880F838 first calls argument reader 089236E0 and passes its return value
to the clock wrapper. With the literal-context fixture it reads a little-endian
word through context+0x30, advances that cursor by four and increments the
argument index at +0x44. Alternate reference/table argument paths are present
but untested. The source of normal game parameter data remains unresolved.
No direct call to entry 0880F838 was found; indirect calls and runtime
reachability remain unestablished. This is not a constant boot clock request.

The wrapper requests PLL=target, CPU=target and, for nonnegative targets, bus=
floor(target/2), only if the queried CPU MHz differs. If CPU already matches,
it skips the setter; the outer argument caller then returns zero. That branch
does not query or prove PLL/bus, and a zero return here is not evidence of a
completed clock transition. Consequently a queried CPU value of 222 alone
cannot authorize the earlier timing model's full 222/222/111 profile.

Build-PowerClockProbe.ps1 reproduces the three direct-call maps, the zero-hit
argument-entry map, and private disassembly, then recompiles three guarded
units: argument caller 0x28 bytes, clock wrapper 0x44, argument reader 0x94.
All generated bodies use the existing scalar-memory guard. Game code and
disassembly stay private under local/power-clock-probe.

Seven isolated execution cases use explicit literal parameters and CPU-query
fixtures. Query fixtures change v0 only; no fixture is installed in normal boot.

- Requests 222 from CPU 333 and 333 from CPU 222 reach the real setter boundary
  with tuples 222/222/111 and 333/333/166 respectively. An odd target 221 forwards
  221/221/110. A zero target forwards 0/0/0 without pretending it is valid.
- Equal 222 or equal 333 CPU branches skip the setter and execute the actual
  nested epilogues and outer zero-return instruction.
- An unknown starting CPU stops at the query without fabricating a value.
- Every setter boundary captures and stops without changing clocks, returning
  success, or manufacturing a transition delay. Exact stopped CPU, full RAM
  changes limited to argument cursor/index and stack words, preserved ancillary
  CPU bits and saved-frame return behavior are checked.

Initial and final runs pass without warnings: local/reports/power-clock-first-run.log
and power-clock-probe.log. No failing behavior or successful setter was hidden.
The full build chain now includes the hash-checked inspection/probe. No runtime
sound/clock code changed, so sound timing and scheduler regressions were not
rerun. No old full corpus rebuild for this isolated work.

The existing normal native executable still refuses AVCODEC, expected exit 10,
preserving CPU/RAM, pending requests and held semaphore: power-clock-native.log.
Main corpus stays 190 routines; no clock/sound provider enabled in normal boot.
No title screen/frame/in-game audio or Windows output claimed. Game code remains
native AOT with host PSP service models and no interpreter/JIT fallback. Private
assets/generated game code stay ignored; nothing published.

Next: trace the actual argument context/data and establish starting clock and
transition behavior before connecting clock provenance to sound timing. The
opt-in 222 MHz timing profile remains an explicit probe assumption. A real
clock transition needs validation, stepped clock state and scheduler completion;
genuine codec/module services are still required for normal boot.
