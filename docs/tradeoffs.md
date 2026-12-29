# Design tradeoffs

One entry per decision: what was chosen, what it cost, what would change the
decision. Filled in as decisions are actually made — no retroactive fiction.

## T1 — Target board in simulation: STM32F407 Discovery, not Nucleo-F446RE
Renode has no stock F446RE board (a custom `.repl` overlay is required), while
the F4 Discovery platform is stock and FreeRTOS-proven by community projects.
Cost: the simulated board is not the board a later hardware phase would most
likely buy; the Jan 19 gate must align any purchase with the simulation target
or accept a port. A 2h time-boxed F446 overlay remains a stretch item.
Resume wording says "STM32" only, which is true for both.

## T2 — Sampling baseline: interrupt + ring buffer, not DMA
DMA circular-mode fidelity in Renode is unverified (spike S3). The baseline
design must not stand on an unverified simulator behaviour, so DMA enters only
as a measured comparison if S3 passes. Cost: higher CPU load in the baseline;
that load is itself one of the measured numbers.

## T3 — Power-loss testing: two venues, two report lines
See `docs/fault-injection.md`. Cost: more test infrastructure (a whole
fault-injecting flash backend) and less quotable numbers. Benefit: every
number survives an interviewer's "how exactly did you simulate that?" —
which is the point of the project.

## T4 — Telemetry: framed records out, real MAVLink on the host side
A full C MAVLink encoder is the first item on the cut list. The Python monitor
speaks real MAVLink to PX4 SITL and parses real ULog files; the firmware emits
its own framed records in the trial phase. A minimal C MAVLink subset
(HEARTBEAT + a few messages) is stretch-only, after M4.
