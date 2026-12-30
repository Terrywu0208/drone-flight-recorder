/* flash_log — append-only circular flight log on one flash sector.
 *
 * Layout (flash_layout.h): 8-byte sector header (generation, erase
 * count), then framed records (core/record) back to back. A record is
 * committed in two program steps — body first, CRC16 last — so a power
 * cut anywhere leaves either the whole record or a detectably invalid
 * one, never a valid-looking partial one.
 *
 * Boot scan: sequential decode; after the first invalid position it
 * resynchronises (records written after a torn residue are still
 * recovered) and places the append point after the last non-erased
 * byte. When the sector fills, it is erased and recycled with
 * generation+1 — oldest data is dropped by design (it is a ring), and
 * the recycle is visible in the info counters, never silent.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "record.h"

typedef struct {
    uint32_t generation;      /* from the sector header */
    uint32_t erase_count;     /* from the sector header (persistent) */
    uint32_t valid_records;   /* records the boot scan recovered */
    uint32_t bytes_used;      /* append offset - header size */
    uint32_t recycles;        /* sector recycles since boot */
    bool     recovered_dirty; /* boot found a torn/garbage tail or bad header */
} flash_log_info_t;

/* Scan + recover. Returns 0 on success (including recovery paths). */
int flash_log_init(void);
const flash_log_info_t *flash_log_info(void);

/* Append one record (two-phase commit). Returns 0, or FLASH_ERR_TORN
 * if an injected power cut truncated the write — the partial bytes are
 * skipped by the recovery logic, the record is simply absent. */
int flash_log_append(const record_t *rec);

/* Write-progress markers (contract section 6): the hook receives
 * "WP_LOG_PRE_COMMIT" / "WP_LOG_POST_COMMIT" around the CRC commit,
 * with (bytes_done, bytes_total) = (append offset, sector size). */
void flash_log_set_marker_hook(void (*hook)(const char *name, uint32_t done, uint32_t total));

/* Sequential read-back over the recovered records. */
typedef struct { uint32_t offset; } flash_log_iter_t;
void flash_log_iter_begin(flash_log_iter_t *it);
/* 1 = record returned, 0 = no more records. */
int flash_log_iter_next(flash_log_iter_t *it, record_t *rec);
