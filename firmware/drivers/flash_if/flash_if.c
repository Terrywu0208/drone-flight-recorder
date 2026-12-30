#include "flash_if.h"
#include "flash_layout.h"
#include <stddef.h>
#include <string.h>

/* Sector boundaries of the F746 1 MB map, as offsets from FLASH_BASE. */
static const uint32_t k_sector_off[9] = {
    0x00000, 0x08000, 0x10000, 0x18000, 0x20000,
    0x40000, 0x80000, 0xC0000, 0x100000
};

static uint32_t s_erase_count[8];
static int32_t s_torn_budget = -1;   /* <0: disarmed */

#ifdef FLASH_IF_HOST
static uint8_t *s_base;
void flash_if_host_bind(uint8_t *backing_1mb)
{
    s_base = backing_1mb;
    memset(s_base, 0xFF, 0x100000);
    memset(s_erase_count, 0, sizeof s_erase_count);
    s_torn_budget = -1;
}
#else
static uint8_t *const s_base = (uint8_t *)FLASH_BASE;
#endif

static int in_range(uint32_t addr, uint32_t len)
{
    uint32_t off = addr - FLASH_BASE;
    return addr >= FLASH_BASE && off <= 0x100000u && len <= 0x100000u - off;
}

int flash_if_init(void)
{
#ifdef FLASH_IF_HOST
    return s_base ? FLASH_OK : FLASH_ERR_PARAM;
#else
    return FLASH_OK;
#endif
}

int flash_if_read(uint32_t addr, void *buf, uint32_t len)
{
    if (!in_range(addr, len)) return FLASH_ERR_PARAM;
    memcpy(buf, s_base + (addr - FLASH_BASE), len);
    return FLASH_OK;
}

int flash_if_program(uint32_t addr, const void *buf, uint32_t len)
{
    if (!in_range(addr, len)) return FLASH_ERR_PARAM;
    uint8_t *dst = s_base + (addr - FLASH_BASE);
    const uint8_t *src = (const uint8_t *)buf;
    for (uint32_t i = 0; i < len; i++) {
        if (s_torn_budget == 0) {          /* power dies here */
            s_torn_budget = -1;            /* one-shot */
            return FLASH_ERR_TORN;
        }
        if (s_torn_budget > 0) s_torn_budget--;
        dst[i] &= src[i];                  /* NOR: programming only clears bits */
    }
    return FLASH_OK;
}

int flash_if_erase_range(uint32_t addr, uint32_t len)
{
    if (!in_range(addr, len) || len == 0) return FLASH_ERR_PARAM;
    uint32_t first = addr - FLASH_BASE, last = first + len - 1;
    for (int s = 0; s < 8; s++) {
        if (last >= k_sector_off[s] && first < k_sector_off[s + 1]) {
            memset(s_base + k_sector_off[s], 0xFF, k_sector_off[s + 1] - k_sector_off[s]);
            s_erase_count[s]++;
        }
    }
    return FLASH_OK;
}

uint32_t flash_if_sector_erase_count(uint32_t sector_index)
{
    return sector_index < 8 ? s_erase_count[sector_index] : 0;
}

void flash_if_fault_torn_after(int32_t budget)
{
    s_torn_budget = budget;
}
