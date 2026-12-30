/* TIM2 free-running microsecond timebase.
 *
 * TIM2 runs at 1 MHz (10 MHz model timer clock / (PSC+1) = 10/10),
 * 32-bit counter, wraps every ~71.6 minutes; an update interrupt
 * extends it to 64 bits in software. This is the timestamp source for
 * flight records and jitter instrumentation. SysTick belongs to the
 * RTOS and is never used for timestamps (decision record: docs/spikes.md
 * spike S2). */
#ifndef BSP_TIMEBASE_H
#define BSP_TIMEBASE_H

#include <stdint.h>

void timebase_init(void);
uint64_t timebase_now_us(void);
static inline uint32_t timebase_now_ms(void) { return (uint32_t)(timebase_now_us() / 1000u); }

#endif
