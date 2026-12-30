/* ota_core — transport-independent firmware-update receiver.
 *
 * Receives an image BODY (the bytes the image header's CRC covers:
 * 96 pad bytes + firmware binary, exactly what pack_image.py puts
 * after the 32-byte header) into the inactive slot:
 *
 *   begin:  pick target = the non-active slot, erase it
 *           (WP_OTA_PRE_ERASE first)
 *   write:  program body chunks at increasing offsets; quartile
 *           checkpoints WP_OTA_PROGRAM_25/50/75 as they are crossed
 *   finish: WP_OTA_POST_PROGRAM, verify the CRC32 of what actually
 *           landed in flash, program the image header LAST (only a
 *           complete, CRC-verified body ever gets a header — a cut
 *           anywhere before this point leaves the slot invalid and
 *           the running firmware untouched), then set the slot
 *           pending in the boot config (WP_OTA_PRE_CONFIRM /
 *           WP_OTA_POST_CONFIRM around the config save).
 *
 * The next boot tries the pending image; the application confirms
 * it (boot_config promotion) or the bootloader rolls back after
 * BOOT_TRIES_MAX unconfirmed boots. Integrity is CRC32 only — no
 * cryptographic signature (docs/flash-layout.md).
 */
#pragma once
#include <stdint.h>

enum {
    OTA_OK = 0,
    OTA_ERR_PARAM = -1,   /* bad length / not begun / wrong state */
    OTA_ERR_FLASH = -2,   /* erase/program failed (incl. injected torn) */
    OTA_ERR_CRC = -3,     /* landed body does not match the declared CRC */
    OTA_ERR_SIZE = -4,    /* finish called before all bytes arrived */
    OTA_ERR_OVERFLOW = -5 /* write past the declared body length */
};

/* Progress checkpoint hook: (name, bytes_done, bytes_total). */
typedef void (*ota_marker_fn)(const char *name, uint32_t done, uint32_t total);
void ota_core_set_marker_hook(ota_marker_fn fn);

typedef struct {
    int target_slot;        /* 0 = A, 1 = B */
    uint32_t body_len;
    uint32_t body_crc32;
    uint32_t version;
    uint32_t build_id;
    uint32_t offset;        /* body bytes programmed so far */
    uint8_t quartiles;      /* bitmask of quartile markers emitted */
    int active;             /* between begin and finish/abort */
} ota_core_t;

int ota_core_begin(ota_core_t *o, uint32_t body_len, uint32_t body_crc32,
                   uint32_t version, uint32_t build_id);
int ota_core_write(ota_core_t *o, const uint8_t *data, uint32_t len);
int ota_core_finish(ota_core_t *o);
void ota_core_abort(ota_core_t *o);
