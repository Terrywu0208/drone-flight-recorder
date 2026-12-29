# Design tradeoffs

One entry per decision: what was chosen, what it cost, what would change the
decision. Filled in as decisions are actually made — no retroactive fiction.

## T1 — Target board in simulation: STM32F746 (superseded twice, evidence-driven)
Originally STM32F407 Discovery (Renode has no stock F446RE board; the F4
Discovery platform is stock). Spike S1 (2026-12-29) then proved the F4 I2C
controller model cannot sustain repeated BME280 transactions at all
(`FinishTransmission` never called; sensor model poisons after transaction
#1 — see `docs/spikes.md`), so the target moved to **STM32F746**, whose
STM32F7_I2C passed the 1000x stress test on the pinned Renode 1.16.1.
Cost: Cortex-M7 target instead of the more common M4, and the F746 flash
sector map is uneven (handled in `docs/flash-layout.md`). Benefit beyond
"it works": if the Jan 19 gate buys a board, F7-class hardware
(Nucleo-F767ZI / STM32F746G-Discovery) stays aligned with the simulation.
Resume wording says "STM32" only, which remains true.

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
