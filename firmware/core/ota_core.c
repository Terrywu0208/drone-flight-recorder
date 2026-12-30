#include "ota_core.h"
#include "flash_layout.h"
#include "flash_if.h"
#include "boot_config.h"
#include "crc.h"
#include <string.h>

static ota_marker_fn s_hook;
void ota_core_set_marker_hook(ota_marker_fn fn) { s_hook = fn; }

static void mark(const char *name, const ota_core_t *o)
{
    if (s_hook) s_hook(name, o->offset, o->body_len);
}

static uint32_t slot_base(int slot) { return slot == 0 ? SLOT_A_ADDR : SLOT_B_ADDR; }
static uint32_t slot_size(int slot) { return slot == 0 ? SLOT_A_SIZE : SLOT_B_SIZE; }

int ota_core_begin(ota_core_t *o, uint32_t body_len, uint32_t body_crc32,
                   uint32_t version, uint32_t build_id)
{
    if (body_len == 0 || body_len > IMAGE_MAX_SIZE - IMAGE_HEADER_SIZE)
        return OTA_ERR_PARAM;
    boot_config_state_t st;
    if (boot_config_load(&st) != 0) return OTA_ERR_FLASH;
    memset(o, 0, sizeof *o);
    o->target_slot = 1 - (st.page.active_slot ? 1 : 0);
    o->body_len = body_len;
    o->body_crc32 = body_crc32;
    o->version = version;
    o->build_id = build_id;
    mark("WP_OTA_PRE_ERASE", o);
    if (flash_if_erase_range(slot_base(o->target_slot), slot_size(o->target_slot)) != 0)
        return OTA_ERR_FLASH;
    o->active = 1;
    return OTA_OK;
}

int ota_core_write(ota_core_t *o, const uint8_t *data, uint32_t len)
{
    if (!o->active) return OTA_ERR_PARAM;
    if (len > o->body_len - o->offset) return OTA_ERR_OVERFLOW;
    uint32_t addr = slot_base(o->target_slot) + IMAGE_HEADER_SIZE + o->offset;
    if (flash_if_program(addr, data, len) != 0) return OTA_ERR_FLASH;
    o->offset += len;
    static const char *const qname[3] = {
        "WP_OTA_PROGRAM_25", "WP_OTA_PROGRAM_50", "WP_OTA_PROGRAM_75"
    };
    for (int q = 0; q < 3; q++) {
        uint32_t threshold = o->body_len * (uint32_t)(q + 1) / 4;
        if (o->offset >= threshold && !(o->quartiles & (uint8_t)(1u << q))) {
            o->quartiles |= (uint8_t)(1u << q);
            mark(qname[q], o);
        }
    }
    return OTA_OK;
}

int ota_core_finish(ota_core_t *o)
{
    if (!o->active) return OTA_ERR_PARAM;
    if (o->offset != o->body_len) return OTA_ERR_SIZE;
    mark("WP_OTA_POST_PROGRAM", o);

    /* Verify what actually landed, not what was sent. */
    uint32_t crc = 0xFFFFFFFFu;
    uint8_t buf[256];
    uint32_t base = slot_base(o->target_slot) + IMAGE_HEADER_SIZE;
    for (uint32_t off = 0; off < o->body_len; ) {
        uint32_t chunk = o->body_len - off;
        if (chunk > sizeof buf) chunk = sizeof buf;
        if (flash_if_read(base + off, buf, chunk) != 0) return OTA_ERR_FLASH;
        crc = crc32_ieee_update(crc, buf, chunk);
        off += chunk;
    }
    crc ^= 0xFFFFFFFFu;
    if (crc != o->body_crc32) { o->active = 0; return OTA_ERR_CRC; }

    /* Header last: the commit point of the image itself. */
    image_header_t h;
    memset(&h, 0, sizeof h);
    h.magic = IMAGE_MAGIC;
    h.version = o->version;
    h.image_length = o->body_len;
    h.image_crc32 = o->body_crc32;
    h.build_id = o->build_id;
    if (flash_if_program(slot_base(o->target_slot), &h, sizeof h) != 0)
        return OTA_ERR_FLASH;

    mark("WP_OTA_PRE_CONFIRM", o);
    boot_config_state_t st;
    if (boot_config_load(&st) != 0) return OTA_ERR_FLASH;
    boot_config_t n = st.page;
    n.pending_slot = (uint8_t)o->target_slot;
    n.boot_count = 0;
    n.flags = 0;
    if (boot_config_save(&st, &n) != 0) return OTA_ERR_FLASH;
    mark("WP_OTA_POST_CONFIRM", o);
    o->active = 0;
    return OTA_OK;
}

void ota_core_abort(ota_core_t *o)
{
    o->active = 0;   /* slot contents stay invalid: no header was written */
}
