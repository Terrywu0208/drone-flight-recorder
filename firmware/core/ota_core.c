/* ota_core.c — see ota_core.h for the staged, signed flow. */
#include "ota_core.h"
#include "flash_if.h"
#include "boot_config.h"
#include "crc.h"
#include "sha256.h"
#include "image_auth.h"
#include "sig_pubkey.h"
#include <string.h>

static ota_marker_fn s_hook;
void ota_core_set_marker_hook(ota_marker_fn fn) { s_hook = fn; }

static ota_stage_t s_stage;
void ota_core_bind_stage(const ota_stage_t *stage) { s_stage = *stage; }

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
    if (s_stage.program == 0) return OTA_ERR_PARAM;   /* stage not bound */
    boot_config_state_t st;
    if (boot_config_load(&st) != 0) return OTA_ERR_FLASH;
    if (version < st.page.min_version) return OTA_ERR_DOWNGRADE;
    memset(o, 0, sizeof *o);
    o->target_slot = 1 - (st.page.active_slot ? 1 : 0);
    o->body_len = body_len;
    o->body_crc32 = body_crc32;
    o->version = version;
    o->build_id = build_id;
    o->min_version = st.page.min_version;
    mark("WP_OTA_PRE_ERASE", o);
    if (s_stage.erase(s_stage.ctx, 0, body_len) != 0) return OTA_ERR_FLASH;
    o->active = 1;
    return OTA_OK;
}

int ota_core_write(ota_core_t *o, const uint8_t *data, uint32_t len)
{
    if (!o->active) return OTA_ERR_PARAM;
    if (len > o->body_len - o->offset) return OTA_ERR_OVERFLOW;
    if (s_stage.program(s_stage.ctx, o->offset, data, len) != 0)
        return OTA_ERR_FLASH;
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

/* Stream the staged body once, computing the full-body CRC32 and the
 * authenticated region's CRC32 + SHA-256 in the same pass. The
 * signature is taken from the staged body itself (bytes 0..63) —
 * the same bytes the bootloader will later check in the slot, so
 * what is verified here is exactly what will be booted. */
static int verify_staged(ota_core_t *o)
{
    uint32_t crc_full = 0xFFFFFFFFu, crc_auth = 0xFFFFFFFFu;
    sha256_ctx_t sha;
    sha256_init(&sha);
    uint8_t sig[IMAGE_SIG_SIZE];
    uint8_t buf[256];
    for (uint32_t off = 0; off < o->body_len; ) {
        uint32_t chunk = o->body_len - off;
        if (chunk > sizeof buf) chunk = sizeof buf;
        if (s_stage.read(s_stage.ctx, off, buf, chunk) != 0) return OTA_ERR_FLASH;
        if (off == 0) memcpy(sig, buf, IMAGE_SIG_SIZE);
        crc_full = crc32_ieee_update(crc_full, buf, chunk);
        if (off + chunk > IMAGE_AUTH_OFFSET) {
            uint32_t skip = off < IMAGE_AUTH_OFFSET ? IMAGE_AUTH_OFFSET - off : 0;
            crc_auth = crc32_ieee_update(crc_auth, buf + skip, chunk - skip);
            sha256_update(&sha, buf + skip, chunk - skip);
        }
        off += chunk;
    }
    if ((crc_full ^ 0xFFFFFFFFu) != o->body_crc32) return OTA_ERR_CRC;
    uint8_t digest[32];
    sha256_final(&sha, digest);
    int rc = image_auth_verify_parts(o->version, o->body_len,
                                     crc_auth ^ 0xFFFFFFFFu, digest,
                                     sig, SIG_PUBKEY);
    return rc == IMAGE_AUTH_OK ? OTA_OK : OTA_ERR_SIG;
}

int ota_core_finish(ota_core_t *o)
{
    if (!o->active) return OTA_ERR_PARAM;
    if (o->offset != o->body_len) return OTA_ERR_SIZE;
    mark("WP_OTA_POST_PROGRAM", o);

    mark("WP_OTA_PRE_VERIFY", o);
    int vrc = verify_staged(o);
    if (vrc != OTA_OK) { o->active = 0; return vrc; }

    /* Verified: only now does internal flash change. */
    mark("WP_OTA_PRE_COPY", o);
    uint32_t base = slot_base(o->target_slot);
    if (flash_if_erase_range(base, slot_size(o->target_slot)) != 0)
        return OTA_ERR_FLASH;
    uint8_t buf[256];
    for (uint32_t off = 0; off < o->body_len; ) {
        uint32_t chunk = o->body_len - off;
        if (chunk > sizeof buf) chunk = sizeof buf;
        if (s_stage.read(s_stage.ctx, off, buf, chunk) != 0) return OTA_ERR_FLASH;
        if (flash_if_program(base + IMAGE_HEADER_SIZE + off, buf, chunk) != 0)
            return OTA_ERR_FLASH;
        off += chunk;
    }
    mark("WP_OTA_POST_COPY", o);

    /* Header last: the commit point of the image itself. */
    image_header_t h;
    memset(&h, 0, sizeof h);
    h.magic = IMAGE_MAGIC;
    h.version = o->version;
    h.image_length = o->body_len;
    h.image_crc32 = o->body_crc32;
    h.build_id = o->build_id;
    if (flash_if_program(base, &h, sizeof h) != 0)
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
    o->active = 0;   /* staging contents are ignored; no slot was touched */
}
