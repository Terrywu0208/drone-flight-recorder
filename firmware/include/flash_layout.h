/* flash_layout.h — the single source of truth for on-flash formats.
 * P3 codes against this header (interface contract item 4). The prose
 * version is docs/flash-layout.md; if the two ever disagree, this header
 * wins and the doc is a bug.
 *
 * Target: simulated STM32F746, 1 MB flash (RM0410 sector map).
 * Integrity: CRC32 for images and config pages, CRC16-CCITT for log
 * records. Authenticity (since B3): every image body carries an
 * Ed25519 signature in its first 64 bytes; the bootloader and the
 * OTA installer verify it before an image may boot. See
 * docs/tradeoffs.md for why the bootloader region is 64 KB.
 */
#pragma once
#include <stdint.h>

/* ---- sector map (base 0x08000000) ---- */
#define FLASH_BASE            0x08000000u
#define SECTOR_SIZE(n)        ((n) < 4 ? 0x8000u : (n) == 4 ? 0x20000u : 0x40000u)
#define BOOTLOADER_ADDR       0x08000000u   /* sectors 0-1, 64 KB */
#define BOOTLOADER_SIZE       0x10000u      /* 64 KB: the Ed25519 verifier's
                                             * precomputed tables do not fit
                                             * the original 32 KB (B3) */
#define CONFIG_A_ADDR         0x08010000u   /* sector 2, 32 KB */
#define CONFIG_B_ADDR         0x08018000u   /* sector 3, 32 KB */
#define CONFIG_PAGE_SIZE      0x8000u
#define SLOT_A_ADDR           0x08020000u   /* sectors 4-5, 384 KB physical */
#define SLOT_B_ADDR           0x08080000u   /* sector 6, 256 KB physical */
#define SLOT_A_SIZE           0x60000u      /* sectors 4+5 */
#define SLOT_B_SIZE           0x40000u      /* sector 6 */
#define IMAGE_MAX_SIZE        0x40000u      /* usable image cap = smaller slot */
#define LOG_REGION_ADDR       0x080C0000u   /* sector 7, 256 KB */
#define LOG_REGION_SIZE       0x40000u
#define LOG_SECTOR_SIZE       0x40000u      /* one F746 sector in the log region */

/* ---- image header: first 32 bytes of each slot ----
 * The application vector table starts at slot_base + IMAGE_VECTOR_OFFSET,
 * NOT right after the header: Cortex-M VTOR requires the table base to be
 * aligned to the table size (at least 128 bytes), and the low VTOR bits
 * are reserved — a table at +32 is silently re-based to +0 by hardware
 * (and by the Renode CPU model). Found the hard way in M2: the bare-metal
 * skeleton used no interrupts, so nothing noticed until the FreeRTOS
 * handler-installation assert fired. Bytes 32..127 are zero padding and
 * are part of the CRC-covered body. */
#define IMAGE_MAGIC           0x31465244u   /* "DFR1" little-endian */
#define IMAGE_HEADER_SIZE     32u
#define IMAGE_VECTOR_OFFSET   128u  /* >= VTOR alignment; header + zero padding */
typedef struct {
    uint32_t magic;        /* +0  IMAGE_MAGIC */
    uint32_t version;      /* +4  semantic version packed: major<<16|minor<<8|patch */
    uint32_t image_length; /* +8  bytes of image body after this header */
    uint32_t image_crc32;  /* +12 CRC32 (IEEE, reflected) over the image body */
    uint64_t build_id;     /* +16 build identifier (git short hash / counter) */
    uint8_t  reserved[8];  /* +24 zero */
} image_header_t;          /* = 32 bytes */

/* ---- boot config page: first 20 bytes of each config sector ----
 * Two pages (A/B) ping-pong. The valid page with the higher generation
 * wins. `generation` doubles as the config write counter P3 asked about:
 * it increments on every config update. */
#define CONFIG_MAGIC          0x43524644u   /* "DFRC" little-endian */
typedef struct {
    uint32_t magic;        /* +0  CONFIG_MAGIC */
    uint32_t generation;   /* +4  monotonic; also the config write count */
    uint8_t  active_slot;  /* +8  0 = A, 1 = B */
    uint8_t  pending_slot; /* +9  0 = A, 1 = B, 0xFF = none */
    uint8_t  boot_count;   /* +10 unconfirmed-boot attempts of pending image */
    uint8_t  flags;        /* +11 bit0: pending image confirmed good */
    uint32_t min_version;  /* +12 anti-rollback floor: images with a lower
                            * version are refused (B3; was reserved/zero) */
    uint32_t page_crc32;   /* +16 CRC32 over bytes +0..+15 */
} boot_config_t;           /* = 20 bytes used of the 32 KB sector */
#define CONFIG_PENDING_NONE   0xFFu
#define CONFIG_FLAG_CONFIRMED 0x01u

/* ---- log sector header: first 8 bytes of the log sector ----
 * erase_count is the per-sector write/erase counter for the log region. */
typedef struct {
    uint32_t generation;   /* +0  increments each time the sector is recycled */
    uint32_t erase_count;  /* +4  total erases of this sector */
} log_sector_header_t;     /* records start at +8 */

/* ---- log record framing (see firmware/core/record.h) ----
 * seq(4) | timestamp_ms(4) | type(1) | length(1) | payload[length] | crc16(2)
 * crc16 = CRC16-CCITT (poly 0x1021, init 0xFFFF) over all preceding fields. */
/* ---- image signature (B3) ----
 * The image body (the bytes after the 32-byte header, all covered by
 * image_crc32) is laid out as:
 *   body[0..63]    Ed25519 signature
 *   body[64..95]   zero padding
 *   body[96..]     the application binary (vector table at body+96,
 *                  i.e. slot_base + IMAGE_VECTOR_OFFSET)
 * The signature covers a 44-byte manifest (see image_auth.h):
 *   version u32le | image_length u32le | crc32_auth u32le | sha256(32)
 * where crc32_auth and sha256 are computed over the authenticated
 * region body[64..image_length). The header's build_id is
 * informational and deliberately not authenticated. */
#define IMAGE_SIG_SIZE        64u
#define IMAGE_AUTH_OFFSET     64u   /* authenticated region starts here */
#define IMAGE_MANIFEST_SIZE   44u

/* ---- log record framing (see firmware/core/record.h) ---- */
#define RECORD_HEADER_SIZE    10u
#define RECORD_CRC_SIZE       2u
#define RECORD_MAX_PAYLOAD    64u
