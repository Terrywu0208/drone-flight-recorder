# Fidelity spikes (M0, run early 2026-12-29)

Purpose: find out what the simulator can be trusted with **before** the design
hardens around it. Each spike ends in a pass/fail note with evidence. Entries
marked TBD are genuinely unmeasured.

## S1 — I2C bus + Renode version (the project's first technical risk) — CLOSED 2026-12-29

### Result

- **Pinned: Renode 1.16.1** (see `sim/renode.version`).
- **Target platform changed: STM32F407 → STM32F746** (`stm32f746.repl`,
  Cortex-M7). The F4 I2C controller model is unusable for this project
  (evidence below); the F7 controller model passes the full stress test.
- **Bus: i2c1**, BME280 registered as `bme280: I2C.BME280 @ i2c1 0x76`
  (address written exactly as 0x76 in the .repl).
- **Stress test PASS**: 1000 iterations × (1-byte chip-ID read from 0xD0 +
  8-byte burst read from 0xF7), **0 failures**, on Renode 1.16.1 /
  stm32f746 / STM32F7_I2C. Firmware: `sim/spikes/s1/s1_f7.c`; harness:
  `sim/spikes/s1/s1_f7.robot` (Robot) — note the console + UART-file-backend
  run completed in <75 s host time while the Robot terminal-tester run of the
  same test did not finish in 800 s in this sandbox; use the console harness
  for long stress runs, Robot for short assertions.

### Why the F4 platform failed (verified three ways)

1. **Source**: `BME280.cs` — after any `Read()`, the sensor model stays in
   `State.Reading`; in that state `Write()` bytes are *omitted*, and the only
   way back to `Idle` is `FinishTransmission()`, which the I2C controller
   must call when a STOP condition ends the transfer.
2. **Behaviour**: with the 1.16.1 `STM32F4_I2C` controller, the *first*
   transaction always works (chip ID reads 0x60); every later transaction
   returns bytes from wherever the sensor's auto-incrementing register
   pointer had marched to (observed stream: 0x00 …, then 0x69, 0x01 —
   calibration-area bytes). The sensor is poisoned for the rest of the run.
3. **Firmware sequences cannot fix it**: four variants were tried against the
   F4 model — repeated-start vs two-transactions-with-STOP, STOP set before
   vs after reading DR, and a full I2C peripheral reset (PE off + SWRST +
   re-init) between transactions. All four poison identically after
   iteration 1. Conclusion: **1.16.1's STM32F4_I2C never calls
   `FinishTransmission()`** (or an equivalent slave reset) on STOP, on
   repeated START, or on controller reset.

### Why not Renode 1.17.1

- Its `stm32f4.repl` switches **all three** I2C buses to `I2C.STM32F1_I2C`
  (verified in the shipped .repl files), the model with upstream issue
  #1132 (STOP after a 1-byte read ignored, ~9x slowdown). The "switch bus"
  workaround does not exist there.
- Independently, our bare-metal ELF (UART hello-world) produced **no UART
  output at all** on 1.17.1 while passing on 1.16.1 — a second, unexplained
  incompatibility. 1.17.1 is rejected without further investigation; the
  1.16.1 + F7 combination already satisfies the requirement.

### Platform overlay notes

- Stock `stm32f4.repl` / `stm32f746.repl` run
  `ApplySVD @https://dl.antmicro.com/...` at load time. In this sandbox the
  download times out after 5 retries (~75 s) and fails the load under
  Robot. Our overlay platform files (`sim/platforms/`) are byte-identical
  copies with **only the ApplySVD line removed** (SVD data only names
  registers in the debugger; zero functional effect).
- On the F746 platform, flash is plain `Memory.MappedMemory` — writes behave
  like RAM. All flash semantics (erase-before-write, program-only-clears-
  bits, torn writes) are therefore enforced by our `flash_if` simulation
  backend, exactly as the fault-injection design already assumed.

## S2 — Clock tree / SysTick / virtual time — CLOSED 2026-12-30

- `stm32f746.repl` sets `systickFrequency: 216000000`. Simulated builds must
  use `configCPU_CLOCK_HZ = 216000000` and must label every timing number as
  simulated at that clock.
- `emulation SetGlobalAdvanceImmediately true` confirmed working for
  headless runs.
- **TIM2 verified working on this platform** (dedicated probe,
  `sim/spikes/s2/`): sequence PSC → ARR → EGR.UG → CR1.CEN, then CNT
  advanced 0 → 389,610 over a busy loop while SysTick CVR fell by
  8,415,576 cycles — at the model's clocks (TIM2 timer clock 10 MHz per
  the .repl `frequency`, CPU 216 MHz) both spans are ≈39 ms, agreeing
  within 1%. Two model facts from the `Timers.STM32_Timer` source explain
  the earlier confusion: the counter only enables when ARR > 0
  (`Enabled = CEN && autoReloadValue > 0`), and the S1 observation of a
  stuck CNT was made on the F4 diagnostic platform, not this one.
- **Timestamp decision**: TIM2 is the firmware timebase. Use PSC=9 →
  1 MHz (1 µs/tick, 32-bit wrap ≈ 71.6 min); the logger extends wraps in
  software (M2). Record `timestamp_ms` derives from this counter. SysTick
  belongs to the RTOS tick from M2 on, not to timestamps.

## S3 — DMA circular mode probe (time-boxed 2h) — NOT YET RUN

`stm32f746.repl` instantiates dma1/dma2 as `DMA.STM32DMA`, but circular /
double-buffer / NDTR-reload / half-transfer interrupt timing are unverified.
Design rule (unchanged): the recorder baseline is interrupt + ring buffer and
does **not** depend on this spike. DMA is adopted only if S3 passes, and then
as a measured comparison. The functional probe is deferred to the M2 design
point, where its result would first be used.
Result: **TBD (deferred, design-independent)**

## Standing limitations (verified from Renode docs/source, 2026-12-28/29)

- BME280 model (`I2C.BME280`) exists upstream: chip ID 0x60, calibration and
  burst-read auto-increment are faithful; conversion timing and
  measuring/im_update status behaviour are **not** modelled; no RESD feeding —
  values are set via properties from Monitor/Python scripts.
- Flash writes are atomic; there is no torn-write or power-cut model and no
  file-backed flash persistence in stock Renode (snapshots only).
- Not cycle-accurate: virtual time is instruction-count based; no clock drift,
  no silicon errata, no brownout. ADC/DAC/SDIO are absent from the F4/F7 cpu
  platforms (read 0 + warning) — this design uses none of them.

## Standing limitation — BME280 model calibration registers are synthetic (found in M1, 2026-12-30)

The Renode BME280 model's calibration registers do not hold realistic
trims: dig_T1=32768, dig_T2=-32768, dig_P1=1, dig_P2=1, dig_P6=0,
dig_P9=0 (read live by the M1 driver). The model encodes its data
registers from the Temperature/Pressure/Humidity properties with its own
synthetic scheme, so a datasheet compensation round-trip reproduces
temperature exactly (25.0 fed → 25.00 °C) and humidity approximately
(50.0 → 50.15 %RH), but pressure degenerates (dig_P1=1 makes the
formula explode to the 110000 Pa clamp). **Consequence**: pressure
accuracy is verified on the host against the Bosch-oracle vectors only;
simulated pressure values in the Renode runs are path-exercise data, not
measurements, and must never be quoted as pressure readings. The driver
itself is proven correct by the host vectors (docs/measurements/m1-bme280.md).

## S3 — DMA circular probe: deferred to M4 (decided at the M2 design point, 2026-12-30)

The M2 architecture has no DMA consumer: the sensor is I2C-polled (the
bus is the bottleneck, not the CPU), the console is transmit-only, and
the sample path is one 20-byte struct per 20 ms. Probing DMA fidelity
now would measure a peripheral the design does not use. The first
plausible consumer is UART OTA reception in M4; the probe (does
`DMA.STM32DMA` move data for USART2 RX on this platform?) moves to the
M4 design point. The interrupt+ring baseline is unaffected either way.

## S3 — Resolution at the M4 design point (2026-12-30): decided, no probe

The M4 OTA receiver is the consumer S3 was deferred for. The probe
turns out to be unnecessary, for a reason the M4 work itself exposed:
the OTA wire protocol is line-paced and receiver-polled, and the
actual transport bottleneck in simulation is the test harness, not
the guest CPU — the Renode terminal tester loses bytes when a whole
line is written at once (the guest polls RX at 2 ms intervals), and
char-paced writes are the reliable path. A DMA circular buffer would
optimise a stage of the pipeline that is not the constraint, and its
effect could not be measured honestly in this environment (the loss
happens before the peripheral model, not inside it).

Decision: OTA RX stays polled (2 ms poll in ota_agent_task). DMA is
not adopted; the interrupt+ring baseline stands. This closes S3 as
*decided without a probe*, deliberately: the spike existed to answer
"would DMA help the real consumer?", and the consumer's measured
bottleneck answers it. If a future milestone moves OTA to a
hardware-paced transport, the probe question reopens.

## S4 — SPI NOR flash on the F746 platform (2027-01-01, B3): works, via the chip-select wiring

Question: does Renode 1.16.1 have a usable SPI NOR flash model for the
STM32F746, so the project can add an SPI protocol and an OTA staging
device?

What the tree offers: the F746 CPU description already carries
`spi1/2/3: SPI.STM32SPI`, and `SPI.Micron_MT25Q` (a thin subclass of
`SPI.GenericSpiFlash`) takes a `Memory.MappedMemory` as backing store.
First probe (register-level SPI1 master, software CS on PA4) read a
perfect JEDEC ID — 20 BB 14 — and then nothing else worked: status
reads returned 0x00, page program never landed, reads returned
0x00. The flash model's own log said why, once enabled:
"Trying to read beyond the length of the device ID table", dozens of
times — the model never left its first command's state.

Root cause, from the model sources (renode-infrastructure at the
v1.16.1 submodule commit): `GenericSpiFlash` is a byte-stream state
machine that returns to command-recognition only from
`FinishTransmission()`. The `STM32SPI` host model **never calls it**
— its data-register write goes straight to `Transmit()`. The one
input that finishes a transmission is the flash's chip-select GPIO
input (`OnGPIO(0, true)` → `FinishTransmission()`), and nothing
connects it unless the platform description wires it. An early
apparent success with SPE toggling at CS boundaries was a fluke of
the unwired state machine (bytes were being consumed as ID-table
reads that happened to look like status 0x00); it did not reproduce
through the production driver and is not the mechanism.

Fix (the intended construction, and what real board wiring means in
a platform description):

```
gpioPortA:
    4 -> spiFlash@0
```

PA4 — the same pin the firmware drives as software chip select —
now drives the model's chip-select input, so the model frames one
command per CS window exactly like the real chip. With the wiring,
the production driver stack (`bsp/spi.c` + `drivers/spi_nor`)
passes, in simulation: JEDEC probe (capacity 1 MiB from the ID),
subsector erase with correct block isolation, a 300-byte program
split across a 256-byte page boundary, and read-back verification.

Model fidelity notes (from the same source read): the status
register's write-in-progress bit is hard-wired to 0 (writes are
instantaneous; the write-enable latch bit is real and program/erase
are genuinely gated on it); fresh backing memory reads 0xFF; page
program applies AND semantics with in-page address wrap, which the
host fake reproduces so the driver's page splitting is tested on
both sides.

Decision: SPI NOR is adopted as the OTA staging device (B3):
transfers land in external flash first and reach an internal slot
only after CRC and signature verification pass. The flight log stays
on internal flash — its design was proven in M3 and gains nothing
from a move; staging is the role that serves the update axis.
