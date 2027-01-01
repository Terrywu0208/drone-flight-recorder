/* ota_core — transport-independent firmware-update receiver (B3:
 * staged and signed; M4's direct-to-slot flow is superseded).
 *
 * The received image BODY (the bytes the image header's CRC covers:
 * signature(64) + pad(32) + firmware binary, exactly what
 * pack_image.py puts after the 32-byte header) lands in the SPI NOR
 * staging area first — never directly in a boot slot:
 *
 *   begin:  pick target = the non-active slot; refuse versions below
 *           the anti-rollback floor; erase the staging area
 *           (WP_OTA_PRE_ERASE first)
 *   write:  program body chunks into staging; quartile checkpoints
 *           WP_OTA_PROGRAM_25/50/75 as they are crossed
 *   finish: WP_OTA_POST_PROGRAM -> verify the staged body: CRC32 of
 *           the whole body against the declared value, then the
 *           Ed25519 signature over the authenticated region
 *           (WP_OTA_PRE_VERIFY) -> copy staging into the target slot
 *           (WP_OTA_PRE_COPY / WP_OTA_POST_COPY) -> program the image
 *           header LAST (only a complete, verified body ever gets a
 *           header) -> set the slot pending (WP_OTA_PRE_CONFIRM /
 *           WP_OTA_POST_CONFIRM).
 *
 * A power cut during staging costs nothing: no internal flash was
 * touched. A cut during the copy leaves the slot without a valid
 * header, and the bootloader's existing fallback boots the old
 * image. Unverified bytes never reach a boot slot — that is the
 * point of staging, and the reason the SPI flash exists in this
 * design (docs/spikes.md S4, docs/tradeoffs.md).
 *
 * The staging backend is an interface (ota_stage_t): the app binds
 * it to the SPI NOR driver; the host tests bind it to a fake. The
 * internal-flash side stays on flash_if, so the torn-write fault
 * injection keeps working on the copy/commit phase.
 */
#pragma once
#include <stdint.h>
#include "flash_layout.h"

enum {
    OTA_OK = 0,
    OTA_ERR_PARAM = -1,     /* bad length / not begun / wrong state */
    OTA_ERR_FLASH = -2,     /* erase/program failed (incl. injected torn) */
    OTA_ERR_CRC = -3,       /* staged body does not match the declared CRC */
    OTA_ERR_SIZE = -4,      /* finish called before all bytes arrived */
    OTA_ERR_OVERFLOW = -5,  /* write past the declared body length */
    OTA_ERR_SIG = -6,       /* Ed25519 signature did not verify */
    OTA_ERR_DOWNGRADE = -7  /* version below the anti-rollback floor */
};

/* Staging backend: byte-addressed read/program over an erase-before-
 * write device. erase(addr, len) must cover the range with the
 * device's own erase granularity. */
typedef struct {
    void *ctx;
    int (*erase)(void *ctx, uint32_t addr, uint32_t len);
    int (*program)(void *ctx, uint32_t addr, const uint8_t *data, uint32_t len);
    int (*read)(void *ctx, uint32_t addr, uint8_t *buf, uint32_t len);
} ota_stage_t;

void ota_core_bind_stage(const ota_stage_t *stage);

/* Progress checkpoint hook: (name, bytes_done, bytes_total). */
typedef void (*ota_marker_fn)(const char *name, uint32_t done, uint32_t total);
void ota_core_set_marker_hook(ota_marker_fn fn);

typedef struct {
    int target_slot;        /* 0 = A, 1 = B */
    uint32_t body_len;
    uint32_t body_crc32;
    uint32_t version;
    uint32_t build_id;
    uint32_t min_version;   /* anti-rollback floor at begin time */
    uint32_t offset;        /* body bytes staged so far */
    uint8_t quartiles;      /* bitmask of quartile markers emitted */
    int active;             /* between begin and finish/abort */
} ota_core_t;

int ota_core_begin(ota_core_t *o, uint32_t body_len, uint32_t body_crc32,
                   uint32_t version, uint32_t build_id);
int ota_core_write(ota_core_t *o, const uint8_t *data, uint32_t len);
int ota_core_finish(ota_core_t *o);
void ota_core_abort(ota_core_t *o);
