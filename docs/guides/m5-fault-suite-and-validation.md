# M5 study guide — proving it survives, and checking the rules on real data

M5 adds no features. It is the milestone that turns "we built it"
into "we broke it every way we could think of, and here is the
evidence" — plus one reality check of the project's core assumption
against real flight data.

## Reading order

1. `docs/fault-injection.md` — the whole table first; it is the
   map of what was proven where.
2. `tests/renode/faults.robot` — six in-simulator cases; read the
   docstrings, they carry the venue reasoning.
3. `firmware/bsp/i2c.c` (note_result / i2c_bus_recover) — the one
   piece of M5 firmware code.
4. `tools/telemetry_monitor/ulog_replay.py` — 150 lines; the
   firmware's health rules restated for offline logs.
5. `docs/measurements/m5-final-numbers.md` and
   `docs/measurements/m5-validation.md` — the closing numbers and
   the real-log check.

## The idea worth stealing: venue honesty

Every fault row names where it was injected — host model, Renode,
or code review — and the numbers are never merged across venues.
The bus-lockup row is the exemplar: the timeout bound is real code
with a live-tested sibling (NACK), the recovery pulses are reviewed
but un-simulatable, and the doc says exactly that. In an interview,
being able to say "here is what I could not test, and why, and what
I did instead" is worth more than one more green checkmark.

## What the real-log validation actually showed

- A healthy 13.7-minute quadrotor flight: zero stuck, zero gaps on
  baro and GPS — the rules do not fire on real sensor noise, which
  is the false-positive risk that would have killed the design.
- PX4's own bench sample: the baro field is constant for the whole
  log, and the tool says so. Detection is mechanical; judgement
  (bench log vs dead sensor) stays with the human. The firmware is
  built the same way: it logs a FAULT record, it does not act.

## The stall experiment, in one paragraph

TEST_STALL_LOGGER wedges the logger task on purpose. The ring
(≈100 samples) fills, and from then on the drop counter climbs at
exactly the sample rate (+50/s) while `records` stays 0: the system
loses data, but it loses it *loudly and measurably*. That is the
project's whole philosophy in one STATS line — the difference
between a recorder and a black box is that the black box can tell
you what it failed to record.

## Numbers to be able to quote

- 50.00 samples/s, 0 drops healthy; jitter p50 0 µs / p99 1 µs
  (period error, simulated).
- Power cut: ≤1 in-flight record lost (host model); 0 committed
  records lost in-sim; logging again ≤ ~1 s after reset.
- OTA: 50/50 cut points valid, 0 bricks; rollback after exactly 3
  unconfirmed boots.
- Log wear: ≈16.5 erase cycles per flight-hour on the log sector,
  ≈600 flight-hours to rated endurance — and why that is fine for
  this product and would not be for another (docs/tradeoffs.md).
