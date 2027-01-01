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
 UART ── telemetry out · log dump out · OTA image in ──► ota_agent ──► SPI NOR staging
                                                                          │ (CRC + Ed25519
                                                                          ▼  verified)
 Bootloader: verifies slot header + CRC32 + Ed25519 signature    target slot
 at every boot; an unconfirmed image gets 3 boots, then automatic
 rollback to the previous slot.
```

Modules (one responsibility each, details in `docs/modules/`):
`bsp` (incl. `spi`) · `drivers/bme280` · `drivers/flash_if` · `drivers/spi_nor` ·
`core/ring_buffer` · `core/record` · `core/flash_log` · `core/health` ·
`core/sha256` · `core/image_auth` · `boot/bootloader` · `boot/ota_agent` · `app` (FreeRTOS wiring)

## How to run the demo

```sh
make ci            # host tests, cross-build, Renode suites, scripted verifications
make sim-install   # one-time: install the platform overlays into your Renode tree
renode --console --disable-xwt
#   (monitor) include @sim/scripts/load.resc   — boots bootloader -> app end to end
#   (monitor) start                            — watch the UART marker stream:
#   BOOT_START, BOOT_CONFIG, BOOT_JUMP, APP_START, SENSOR_PROBE_OK,
#   LOG_READY, RTOS_START, SAMPLE_LOOP_START, then 1 Hz STATS lines.
make faults        # the fault-injection suite on its own
make test-image    # build a synthetic flash-log image and decode it with log_dump
```

## Measurements (simulated — Renode virtual time)

- **Sampling:** 50.00 samples/s sustained, 0 drops in healthy runs;
  task period jitter p50 = 0 µs / p99 = 1 µs.
- **Power cut during logging:** at most the one in-flight record is
  lost (host torn-write model); 0 committed records lost across
  in-simulator resets; logging resumes within the same boot (≤ ~1 s).
- **Power cut during OTA:** 50/50 defined cut points end on a valid
  image, 0 bricks (host matrix) + in-simulator confirm/rollback
  scenarios pass.
- Method notes and per-venue splits: `docs/measurements/` (start
  with `m5-final-numbers.md`). Telemetry rules validated against
  real PX4 flight logs: `docs/measurements/m5-validation.md`.

## Fault-injection results

Every fault in the PLAN 4.2 list was injected and the behaviour
verified — sensor freeze, NACK, torn writes, corrupt images, task
stall, power cuts in logging and in OTA. The full table with venues
and evidence: `docs/fault-injection.md`. Headline: loss is always
bounded and counted; no fault produces a hang, a corrupt record, or
a bricked device.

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
  model). The driver's waits are bounded polls (a timeout is an error, never a
  hang — the NACK path is exercised live in simulation), and the 9-pulse bus
  recovery is implemented and code-reviewed but, honestly, not simulated:
  no pin-level model exists to simulate it against. See
  `docs/fault-injection.md`.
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
- M5 — full fault suite (`make faults`), telemetry rules validated
  against real PX4 flight logs, final numbers measured and recorded.
  Done — the simulation phase is complete.
- B3 (2027-01-01) — expansion closing the two review gaps: an SPI
  NOR flash joined the design as the OTA staging device (driver
  written from the datasheet command set, JEDEC-probed in
  simulation), and OTA is now signed — Ed25519 verification in the
  bootloader and the installer, anti-rollback version floor,
  forged/downgrade images rejected in host tests and in simulation.
  Numbers: `docs/measurements/b3-signed-ota.md`. Note the signing
  key in this repo is a public test fixture (see the honesty box in
  docs/tradeoffs.md).
- CI (2027-01-01): `.github/workflows/ci.yml` is live. Its first two
  cloud runs failed at the Renode install step — the official .deb
  needs `dotnet-runtime-8.0`, which is not in the runner image's
  default apt sources; the workflow now registers the Microsoft
  package repository before installing the .deb, and the runner is
  pinned to `ubuntu-24.04` because the floating `ubuntu-latest`
  image (26.04) dropped that runtime again (the docs copy,
  `docs/ci-workflow-proposal.yml`, is kept byte-identical to the
  live file). The failures were infrastructure, not the firmware or
  the suites; run results are tracked in
  `docs/measurements/b3-signed-ota.md`.
- Trial gate (continue / buy hardware / schedule): 2027-01-19.

## Licence

MIT
