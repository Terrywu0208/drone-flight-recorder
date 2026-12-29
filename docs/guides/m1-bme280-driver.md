# M1 Guide — The BME280 Driver, In Plain English

## What this milestone built (one sentence)
Firmware that can talk to the BME280 sensor: ask who it is, read back its
factory calibration constants, and turn its raw ADC numbers into real
temperature, pressure, and humidity — all on the simulated STM32F746, with
Bosch's official driver as the reference answer key on the host side.

## The one concept to get first: the sensor does not output temperature
The BME280 outputs raw ADC counts (roughly 20-bit integers), not degrees.
Every chip measures slightly differently, so Bosch burns that individual
chip's correction constants (dig_T1 and friends, 18 of them) into a
read-only region of the chip. The driver's job is: read those constants
back, apply the integer formulas in section 4.2 of the datasheet, and
"translate" raw counts into physical values. Temperature compensation
also produces an intermediate value, t_fine, which the pressure and
humidity formulas both need — so the three channels must be computed
together, in that order.

## Suggested reading order (30–40 minutes)
1. `firmware/drivers/bme280/bme280.h` — start with the interface: the bus
   abstraction, the calibration struct, the reading struct. Understand
   what the driver needs and what it returns.
2. `bme280_init()` in `firmware/drivers/bme280/bme280.c` — chip-ID check
   plus reading and parsing the two calibration blocks. Watch for the
   H4/H5 12-bit packing that shares one byte — the easiest place in the
   datasheet to get wrong.
3. `compensate_temp` / `compensate_press` / `compensate_hum` in the same
   file — the three formulas. Read temperature first (shortest), then
   pressure (needs 64-bit intermediates), humidity last.
4. `tests/host/test_bme280.c` — how the fake bus fakes a register file,
   and how the vectors verify the driver.
5. `tests/data/README.md` — where the answer key (the vectors) came from
   and what tolerances apply.

## Key decisions (the ones an interviewer will probe)
- **Bus abstraction via function pointers.** The driver never touches I2C
  registers directly; it only calls a `write_read` function pointer. The
  same driver code therefore runs on the real I2C peripheral in firmware
  and on a fake register file in host tests — the tests exercise the
  actual driver, not a copy of it.
- **Integer formulas, no floating point.** Normal practice for MCU
  firmware (FPU cost, determinism). But integer math has two traps, and
  this project hit both and pinned them in tests: (1) unsigned
  subtraction underflows and wraps to a huge number — the first version
  of this driver computed 396.96 °C for a sub-zero ADC input before the
  vectors caught it; (2) C division truncates toward zero while shifts
  floor, a 1-LSB difference on negative intermediates — so the formulas
  follow Bosch's reference driver division form and match the reference
  bit-for-bit.
- **Clamp to the specified ranges.** Temperature −40..+85 °C, pressure
  300–1100 hPa, humidity 0–100 %. A result outside the range means the
  raw value or the calibration cannot be trusted; clamping at the
  boundary beats emitting garbage. Bosch's reference driver does the
  same.
- **Errors are return codes, never hangs.** A bus timeout or NACK returns
  `BME280_ERR_BUS`; a wrong chip ID returns `BME280_ERR_BAD_ID`. The
  health module (M2) will count these for fault detection.

## Honest limits (say these exactly if asked)
- Renode's BME280 model has synthetic calibration values (dig_P1=1 and
  the like), so inside the simulation temperature round-trips exactly
  (feed 25.0, read back 25.00), humidity approximately, and **pressure
  cannot be validated in simulation at all** — pressure correctness is
  proven by the host-side vectors against Bosch's official driver as
  oracle. Details in the standing limitation in `docs/spikes.md`.
- The driver reads in polling mode; forced-measurement mode and status
  bit polling are not implemented, because the simulated sensor returns
  values instantly. Real conversion-timing behaviour is out of scope for
  this milestone.

## Verify it yourself (5 minutes)
`make test-host` → 14/14. Then follow the Renode steps in
`docs/measurements/m1-bme280.md`, feed Temperature 25.0, and watch the
UART MEAS line print 2500.
