# Fault-Tolerant Flight Data Recorder with Fail-Safe OTA Bootloader

**STM32F746 / FreeRTOS — developed and tested entirely in simulation (Renode).**

## What is this, in plain words?

A drone that flies away from you may not come back. Two things must therefore never happen:

1. **Its flight data gets lost or silently corrupted** — the recording is the only way to know what happened.
2. **A firmware update bricks it** — there is no USB cable to a drone on a roof.

This project builds the black box for that drone: it reads a BME280 environmental
sensor over a hand-written I2C driver, logs timestamped records into flash memory
through a FreeRTOS pipeline, survives power cuts with a bounded, measured amount of
data loss, and updates its own firmware through a dual-slot bootloader that
automatically rolls back if the new image does not prove itself — so a bad update
can never brick it. Every claim is backed by a fault-injection test: sensor freeze,
bus errors, corrupted images, and power cut at defined points during logging and
during update.

Everything runs on a **simulated STM32F746 (Renode 1.16.1, pinned)** — no hardware, yet. (The original STM32F407 target was dropped after spike S1 proved Renode's F4 I2C controller model cannot sustain repeated sensor transactions; the full evidence is in `docs/spikes.md`.)
See the honesty box below for exactly what that does and does not prove.

## Architecture at a glance

```
 BME280 ──I2C──► sensor_task ──► ring buffer ──► logger_task ──► flash_log ──► internal flash
 (simulated)        │            (drops counted,      │          (append-only,   (circular,
                    │             never silent)       │           commit-last)   dedicated sectors)
              health_task ── watches for freeze / bus faults, logs fault records
                    │
 UART ── telemetry out · log dump out · OTA image in ──► ota_agent ──► inactive slot
 Bootloader: verifies slot header + CRC32 at every boot; an unconfirmed image
 gets 3 boots, then automatic rollback to the previous slot.
```

Modules (one responsibility each, details in `docs/modules/`):
`bsp` · `drivers/bme280` · `drivers/flash_if` · `core/ring_buffer` · `core/record` ·
`core/flash_log` · `core/health` · `boot/bootloader` · `boot/ota_agent` · `app` (FreeRTOS wiring)

## How to run the demo

Status: **M0 (environment + fidelity spikes) starts 2027-01-06.** The one-command
Renode demo (`.resc` script) lands at the end of M0 and will be documented here.
Planned flow: cross-build the ELF → `renode scripts/demo.resc` → watch the UART
console produce compensated temperature / pressure / humidity from the simulated
BME280.

## Suggested reading order

1. This README — the what and why.
2. `PLAN.md` — milestones, acceptance criteria, test strategy, risks.
3. `docs/architecture.md` — module boundaries, task architecture, flash layout.
4. `docs/spikes.md` — what the simulator can and cannot be trusted with (measured).
5. `docs/fault-injection.md` — every injected fault, where it is tested, expected behaviour.
6. `docs/measurements/` — the numbers, with the method that produced each one.
7. `docs/tradeoffs.md` — design decisions and what they cost.

## Honesty box — what "simulated" means here

- All results are **simulated** and are labelled as such everywhere, including the
  resume bullets this project feeds. Hardware validation is a future upgrade,
  decided at the 2027-01-19 gate; nothing here claims it has happened.
- Renode's flash writes are atomic: the emulator has **no torn-write / power-cut
  model**. Power-loss behaviour is therefore *additionally* tested against a
  fault-injecting flash backend we wrote ourselves (sector erase, program-only-
  clears-bits, torn writes at a chosen offset). Results from the two venues are
  reported on separate lines and never merged.
- Bus lockup / stuck-SDA cannot be modelled by stock Renode (no pin-level bus
  model), so driver timeout/recovery logic is covered by host unit tests and is
  labelled as host-tested.
- Renode is not cycle-accurate: timing numbers are Renode virtual time under the
  documented simulated clock tree (see `docs/spikes.md`), not hardware timing.

## Status

- 2026-12-28 — plan approved; repo created.
- M0/M1 — platform spikes (S1: F407 → F746 pivot, S2: TIM2 timebase)
  and the BME280 driver, verified against Bosch's official driver as
  a host oracle. Done.
- M2 — FreeRTOS pipeline: 50 Hz sampling, jitter p50 0 µs / p99 1 µs
  (simulated), sensor-freeze fault detection. Done.
- M3 — flash layer + persistent log: two-phase commit records,
  boot-scan recovery (123/123 records recovered across an in-simulator
  reset), torn-write host model. Done.
- M4 — dual-slot bootloader with persisted boot-count rollback and
  UART OTA: 50/50 host power-cut cases land on a valid image, zero
  bricks. Done.
- M5 — full fault suite + telemetry validation + final numbers: next.
- Trial gate (continue / buy hardware / schedule): 2027-01-19.

## Licence

MIT
