#include "boot_config.h"
#include "flash_if.h"
#include "crc.h"
#include <string.h>

static const uint32_t k_page_addr[2] = { CONFIG_A_ADDR, CONFIG_B_ADDR };

static int page_valid(const boot_config_t *c)
{
    if (c->magic != CONFIG_MAGIC) return 0;
    return crc32_ieee((const uint8_t *)c, 16) == c->page_crc32;
}

int boot_config_load(boot_config_state_t *st)
{
    boot_config_t p[2];
    for (int i = 0; i < 2; i++)
        if (flash_if_read(k_page_addr[i], &p[i], sizeof p[i]) != 0) return -1;
    int v0 = page_valid(&p[0]), v1 = page_valid(&p[1]);
    if (v0 && v1) st->source = p[1].generation > p[0].generation ? 1 : 0;
    else if (v0) st->source = 0;
    else if (v1) st->source = 1;
    else st->source = -1;

    if (st->source >= 0) {
        st->page = p[st->source];
        st->generation = st->page.generation;
    } else {
        memset(&st->page, 0, sizeof st->page);
        st->page.magic = CONFIG_MAGIC;
        st->page.active_slot = 0;
        st->page.pending_slot = CONFIG_PENDING_NONE;
        st->generation = 0;
    }
    return 0;
}

int boot_config_save(boot_config_state_t *st, const boot_config_t *next)
{
    int target = st->source == 0 ? 1 : 0;   /* the other page (A if none) */
    boot_config_t out = *next;
    out.magic = CONFIG_MAGIC;
    out.generation = st->generation + 1;
    out.reserved = 0;
    out.page_crc32 = crc32_ieee((const uint8_t *)&out, 16);

    uint32_t addr = k_page_addr[target];
    int rc = flash_if_erase_range(addr, CONFIG_PAGE_SIZE);
    if (rc != 0) return rc;
    /* Body first (bytes 0..15), CRC word last: the CRC program is the
     * commit point. A cut before it leaves this page invalid and the
     * previous winner untouched. */
    rc = flash_if_program(addr, &out, 16);
    if (rc != 0) return rc;
    rc = flash_if_program(addr + 16, &out.page_crc32, 4);
    if (rc != 0) return rc;

    st->page = out;
    st->source = target;
    st->generation = out.generation;
    return 0;
}
