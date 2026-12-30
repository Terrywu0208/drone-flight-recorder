# M2 measurements — FreeRTOS pipeline (2026-12-30, simulated)

Scenario (Renode console, `emulation RunFor` time control): boot the full
chain, vary the BME280 Temperature/Humidity properties every 3 s of
virtual time for 9 s, then leave them frozen for 12 s.

## Pipeline throughput (STATS lines, 1 Hz)
- samples: exactly 50 per second, every second (50 Hz target met)
- records: samples + fault records, 1:1 while healthy; drops: **0**
- stack high-water marks (words free of allocated): sensor 460/512,
  logger 448/512, health 357/384, telemetry 485/512; heap free stable
  at 89,104 bytes — no leak trend over the run

## Scheduling jitter (TIM2 timebase domain)
Period error of the sensor task (wake-to-wake vs 20,000 µs):
**p50 = 0 µs, p99 = 1 µs** (simulated). The max (76,659 µs) is a single
first-sample artefact: the RTOS tick and TIM2 sit in different clock
domains in the simulator and start with a constant phase offset
(~77 ms); the period-error metric cancels it, which is why the
instrumentation measures period error rather than phase against an
absolute schedule. Both numbers are reported; neither is hidden.

## Fault #1: sensor freeze (stale data)
- While properties kept changing (9 s): no fault.
- After freezing: at 250 identical raw reads (5.0 s at 50 Hz) the health
  module latched the fault: UART `HEALTH FAULT sensor_stale episodes=1`,
  and exactly one FAULT record (type 0xF0, code 1) entered the log
  (records went 250 samples -> 251 records at that second).
- Detector logic is also host-tested (threshold, latch, clear-on-change,
  NO_DATA path): `tests/host/test_health_jitter.c`.

## Two real bugs this milestone caught (both would bite on hardware)
1. **VTOR alignment**: the application vector table sat at slot+32;
   Cortex-M VTOR requires >=128-byte alignment and silently re-bases.
   Bare metal never noticed (no interrupts); the FreeRTOS
   handler-installation assert did. Fixed: vector table at slot+128,
   96 zero pad bytes inside the CRC-covered body.
2. **Dangling bus pointer**: the BME280 device struct kept a pointer to
   a bus object that was a local variable in main(). After the
   scheduler started, exception frames on the main stack overwrote it;
   the first in-task sensor read jumped through a garbage function
   pointer (UsageFault INVSTATE, system dead at tick 20, deterministic).
   Fixed: the driver stores the bus **by value**. Full story in the M2
   guide.
