# Fidelity spikes (M0, 2027-01-06 – 01-08)

Purpose: find out what the simulator can be trusted with **before** the design
hardens around it. Each spike ends in a pass/fail note with evidence. No results
are recorded here yet — entries marked TBD are genuinely unmeasured.

## S1 — I2C bus + Renode version (the project's first technical risk)

Known hazards to test:
- Renode 1.17/1.17.1 issue #1132: `stm32f4.repl` switched i2c1 to an F1-style
  model; after a 1-byte read, STOP is ignored and transactions run ~9x slow.
- Unverified external report: older STM32F4_I2C may not call
  `FinishTransmission()` on STOP, leaving BME280 stuck in its Reading state.

Test: 1000x repeated BME280 write→read transactions (incl. chip-ID 1-byte read
and 8-byte burst read from 0xF7) on each candidate (bus i2c1/i2c2/i2c3 × Renode
version), watching for stuck registers, "unknown slave" warnings, and
host/virtual time ratio.
Decision produced: pinned Renode version (`sim/renode.version`) + chosen bus.
Result: **TBD (M0)**

## S2 — Clock tree / SysTick / virtual time

Stock F4 Discovery platform drives SysTick at 72 MHz, not a real F407 clock
tree. Test: confirm the effective tick rate, set `configCPU_CLOCK_HZ` to match,
record the simulated clock tree here so every later timing number can cite it.
Also confirm behaviour of `emulation SetGlobalAdvanceImmediately true` for CI.
Result: **TBD (M0)**

## S3 — DMA circular mode probe (time-boxed 2h)

`stm32f4.repl` instantiates two DMA controllers, but circular / double-buffer /
NDTR-reload / half-transfer interrupt timing are unverified from source.
Test: minimal circular transfer with HT/TC interrupts; observe NDTR behaviour.
Design rule: the recorder baseline is interrupt-per-sample + ring buffer and
does **not** depend on this spike. DMA is adopted only if S3 passes, and then
as a measured comparison.
Result: **TBD (M0)**

## Standing limitations (verified from Renode docs/source, 2026-12-28)

- BME280 model (`I2C.BME280`) exists upstream: chip ID 0x60, calibration and
  burst-read auto-increment are faithful; conversion timing and
  measuring/im_update status behaviour are **not** modelled; no RESD feeding —
  values are set via properties from Monitor/Python scripts.
- Flash writes are atomic; there is no torn-write or power-cut model and no
  file-backed flash persistence in stock Renode (snapshots only).
- Not cycle-accurate: virtual time is instruction-count based; no clock drift,
  no silicon errata, no brownout. ADC/DAC/SDIO are absent from `stm32f4.repl`
  (read 0 + warning) — this design uses none of them.
