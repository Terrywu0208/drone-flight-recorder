# Vendored: FreeRTOS Kernel V11.1.0

- Source: https://github.com/FreeRTOS/FreeRTOS-Kernel (tag V11.1.0),
  fetched 2026-12-30. License: MIT (see LICENSE.md in this directory).
- Subset vendored (only what this project builds):
  kernel core (tasks.c, queue.c, list.c), the GCC ARM_CM7 r0p1 port
  (STM32F746 is a Cortex-M7 r0p1), heap_4 allocator, public headers.
- Not vendored: timers/event groups/stream buffers (configUSE_TIMERS=0,
  unused), other ports, tests and examples.
- Local modifications: none. Configuration lives in
  `firmware/app/FreeRTOSConfig.h`, outside this directory, so the
  vendored tree can be diffed against upstream as-is.
