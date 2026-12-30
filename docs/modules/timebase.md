# Module: bsp/timebase (TIM2)

- **Responsibility**: the project's one timestamp source. TIM2 at
  1 MHz (10 MHz model timer clock, PSC=9 — simulated value), 32-bit
  counter extended to 64 bits by the update interrupt.
- **Interface**: `timebase_init()`, `timebase_now_us()` (race-free
  across wraps: re-reads the high word), `timebase_now_ms()`.
- **Invariants**: never the RTOS tick (SysTick belongs to the kernel);
  the wrap interrupt calls no RTOS API and runs at the lowest NVIC
  priority. Wrap period ~71.6 minutes at 1 MHz.
- **Decision record**: `docs/spikes.md`, spike S2 (TIM2 proven counting
  on the F746 platform; SysTick rejected as a timestamp source).
