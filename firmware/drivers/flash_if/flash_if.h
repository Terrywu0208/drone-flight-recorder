/* flash_if — the flash device boundary.
 *
 * One API, enforced NOR-flash semantics, two realities behind it:
 *  - In simulation (Renode) the F746 flash is plain memory, so this
 *    backend operates on the memory-mapped region and enforces the
 *    hardware rules in software: erased state is 0xFF, programming can
 *    only clear bits (AND semantics), erasure is per-sector.
 *  - On the host the same code runs against a bound RAM array, which is
 *    how the fault-injection tests exercise it.
 * A register-level STM32F7 backend (FLASH->KEYR/CR) is future hardware
 * work behind this same interface; nothing in the project depends on
 * register behaviour the simulator cannot show.
 *
 * Fault injection (the "second backend" layered on the first): a byte
 * budget can be armed so the next programming stops mid-write, the way
 * a power cut truncates a real program operation. Injection only fires
 * when a test arms it; production paths never arm it.
 */
#pragma once
#include <stdint.h>

#define FLASH_OK          0
#define FLASH_ERR_PARAM  -1   /* address/length outside the flash region */
#define FLASH_ERR_TORN   -2   /* program truncated by an injected power cut */

int flash_if_init(void);
int flash_if_read(uint32_t addr, void *buf, uint32_t len);
int flash_if_program(uint32_t addr, const void *buf, uint32_t len);
int flash_if_erase_range(uint32_t addr, uint32_t len);  /* whole sectors intersecting [addr, addr+len) */

/* Erase count of one sector (0..7), for wear reporting. */
uint32_t flash_if_sector_erase_count(uint32_t sector_index);

/* Arm a torn write: after `budget` more programmed bytes (counted across
 * calls), the in-flight program stops and returns FLASH_ERR_TORN.
 * budget < 0 disarms. One-shot: disarms itself after firing. */
void flash_if_fault_torn_after(int32_t budget);

#ifdef FLASH_IF_HOST
/* Host-only: bind the backend to a caller-owned array standing in for
 * the 1 MB flash region, reset to the erased state. */
void flash_if_host_bind(uint8_t *backing_1mb);
#endif
