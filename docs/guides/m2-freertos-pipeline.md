# M2 Guide — The FreeRTOS Pipeline, In Plain English

## What this milestone built (one sentence)
The bare-metal sampling loop became a real-time system: four FreeRTOS
tasks sample the sensor at 50 Hz, frame the data into log records,
watch the sensor's health, and report statistics — with scheduling
jitter measured, and the first fault class (a frozen sensor) detected
and written into the log.

## The shape of it
- **sensor task** (highest priority, wakes every 20 ms): reads the
  BME280, feeds the health monitor, pushes a sample into a lock-free
  single-producer/single-consumer ring. If the ring is full the sample
  is dropped **and counted** — silent data loss is the one sin this
  project never commits.
- **logger task**: drains the ring, frames samples as records
  (sequence number, timestamp, CRC). For now the sink is a RAM ring;
  M3 swaps in the flash log behind the same boundary.
- **health task** (1 Hz): announces fault edges on the UART.
- **telemetry task** (1 Hz): prints the STATS line — throughput, drops,
  jitter percentiles, stack high-water marks, free heap.

## Two clocks, on purpose
Timestamps and jitter come from TIM2, a free-running 1 MHz hardware
timer (with a software-extended 64-bit range), **not** from the RTOS
tick. The tick is for scheduling; the timer is for truth. If the tick
rate ever changes, the measurements don't move. (Decision record:
spike S2 in `docs/spikes.md`.)

## Suggested reading order (45–60 minutes)
1. `firmware/app/main.c` — the whole pipeline is visible in one file:
   task bodies first, then `main()` for the wiring.
2. `firmware/app/FreeRTOSConfig.h` — every config choice is commented,
   including why asserts and stack-overflow checking are ON.
3. `firmware/bsp/timebase.c` — 30 lines: the timer, its wrap interrupt,
   and the race-free 64-bit read.
4. `firmware/core/health.c` — the stale-data detector; then
   `tests/host/test_health_jitter.c` for how it's proven.
5. `docs/measurements/m2-pipeline.md` — the numbers, including the
   honest note about the simulator's clock-domain phase offset.

## The two bugs (the interview stories of this milestone)
1. **The vector table was at the wrong address.** Cortex-M requires the
   interrupt vector table to be aligned to at least 128 bytes; ours sat
   at slot+32, right after the image header, and the hardware silently
   re-based it. Bare metal never noticed because it used no interrupts.
   FreeRTOS checks its handler installation at scheduler start and
   asserted immediately. Fix: the table now starts at slot+128, with
   zero padding (inside the CRC) between header and code.
2. **A pointer outlived its variable.** The sensor driver kept a
   pointer to a bus-configuration object that lived as a local variable
   in `main()`. That worked until the scheduler started — after which
   interrupt stack frames reused that memory, and the first sensor read
   inside a task jumped through a corrupted function pointer and
   faulted the whole system, deterministically, at tick 20. The
   bisection that found it: bus-only worked, math-only worked, both
   together died. Fix: the driver now copies the bus configuration by
   value. Lesson worth quoting: in embedded C, "who owns this, and how
   long does it live" is a design question, not a style question.

## Honest limits
- Jitter percentiles are simulator numbers: p50 0 µs / p99 1 µs period
  error in the TIM2 domain. The simulator's tick and timer clock
  domains carry a constant phase offset (~77 ms) that the period-error
  metric cancels by construction; the raw offset is documented in the
  measurements file, not hidden.
- The log sink is still RAM. Nothing survives a reset yet — that's M3.
- DMA was not probed (spike S3 deferred again, with the reason recorded
  in `docs/spikes.md`): this architecture has no DMA consumer — the
  sensor is I2C-polled and the console is transmit-only. The first
  plausible consumer is UART OTA in M4; the probe moves there.
