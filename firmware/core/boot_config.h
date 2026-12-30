/* boot_config — the ping-pong boot configuration store.
 *
 * Two flash pages (sectors 1 and 2). The valid page (magic + CRC32)
 * with the higher generation wins. An update erases the OTHER page
 * and programs the new contents there with generation+1, CRC word
 * last (the commit point — same discipline as flash_log): a power
 * cut during the update leaves the old page valid and the new page
 * failing its CRC, so the previous configuration survives untouched.
 * Shared by the bootloader (boot decisions), the application
 * (self-confirmation) and the OTA agent (pending-slot updates).
 */
#pragma once
#include <stdint.h>
#include "flash_layout.h"

/* An unconfirmed pending image gets this many boots to confirm
 * itself before the bootloader rolls back (PLAN.md M4). */
#define BOOT_TRIES_MAX 3

typedef struct {
    boot_config_t page;   /* winning page contents (defaults if none valid) */
    int source;           /* 0 = page A, 1 = page B, -1 = no valid page */
    uint32_t generation;  /* == page.generation when source >= 0, else 0 */
} boot_config_state_t;

/* Load the winning page; with no valid page, fills defaults
 * (active A, no pending, boot_count 0, generation 0). Always succeeds
 * unless the flash read itself fails. */
int boot_config_load(boot_config_state_t *st);

/* Persist `next` (its generation/crc fields are ignored) into the
 * other page with generation = st->generation + 1 and the CRC
 * programmed last. On success updates *st. Returns 0 or a flash_if
 * error (FLASH_ERR_TORN if an injected cut truncated the write — the
 * previous page is still the valid winner in that case). */
int boot_config_save(boot_config_state_t *st, const boot_config_t *next);
